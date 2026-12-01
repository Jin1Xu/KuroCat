#pragma once
#define NOMINMAX
#include <windows.h>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <deque>
#include <functional>
#include <algorithm>
#include <chrono>
#include <string>
#include <cwctype>
#include <thread>
#include <mutex>
#include <atomic>
#include "KeyMap.hpp"
#include "KeyboardState.hpp"

/// High-precision monotonic clock in seconds.
inline double nowSeconds() {
    static const auto start = std::chrono::steady_clock::now();
    auto cur = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(cur - start).count();
}

/// Hardware-level full-state keyboard & mouse engine via Windows Raw Input API (RIDEV_INPUTSINK).
/// Captures true N-key rollover make/break scancodes across typing (any IME) and games!
class InputEngine {
public:
    std::unordered_set<PhysicalKey> activeKeys;
    std::vector<PhysicalKey> pressedOrder;

    bool leftMouseDown = false;
    bool rightMouseDown = false;
    bool otherMouseDown = false;
    double lastMouseMoveTime = 0.0;
    double lastMouseClickTime = 0.0;
    double lastKeyActivityTime = 0.0;

    POINT lastCursorPos = { 0, 0 };
    Pt mouseVelocity = { 0.0f, 0.0f };
    float rawDeltaAccumX = 0.0f;
    float rawDeltaAccumY = 0.0f;

    int totalKeystrokesToday = 0;
    bool isRawInputRegistered = false;
    static constexpr UINT WM_HOOK_KEY_EVENT = WM_APP + 61;
    static constexpr UINT WM_HOOK_REINSTALL = WM_APP + 62;

    std::function<void(PhysicalKey, UINT)> onKeyDown;
    std::function<void(PhysicalKey)> onKeyUp;
    std::function<void(int, bool)> onMouseClick;

    static inline thread_local InputEngine* s_hookInstance = nullptr;

    static LRESULT CALLBACK lowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
        if (nCode == HC_ACTION && s_hookInstance && lParam) {
            const KBDLLHOOKSTRUCT* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
            bool isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            bool isUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
            if (isDown || isUp) {
                USHORT flags = (kb->flags & LLKHF_EXTENDED) ? RI_KEY_E0 : 0;
                PhysicalKey key = mapRawInputKey((USHORT)kb->scanCode, flags, (USHORT)kb->vkCode);
                if (key != PhysicalKey::None) {
                    s_hookInstance->enqueueHookKeyEvent(key, isDown, wininput::normalizeScan(kb->scanCode, (kb->flags & LLKHF_EXTENDED) != 0, kb->vkCode == VK_PAUSE), static_cast<UINT>(physicalKeyToVk(key)), kb->time);
                }
            }
        }
        return CallNextHookEx(nullptr, nCode, wParam, lParam);
    }

    ~InputEngine() {
        uninstallKeyboardHook();
    }

    void installKeyboardHook(HWND notifyHwnd, bool reinstall = false) {
        if (notifyHwnd) hookNotifyHwnd_.store(notifyHwnd, std::memory_order_relaxed);
        if (hookThread_.joinable()) {
            DWORD tid = hookThreadId_.load(std::memory_order_acquire);
            if (tid != 0 && (reinstall || !kbHookActive_.load(std::memory_order_acquire))) {
                PostThreadMessageW(tid, WM_HOOK_REINSTALL, reinstall, 0);
            }
            return;
        }
        hookThreadId_.store(0, std::memory_order_relaxed);
        hookThread_ = std::thread([this]() {
            s_hookInstance = this;
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
            MSG msg = {};
            PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
            hookThreadId_.store(GetCurrentThreadId(), std::memory_order_release);

            HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, lowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
            kbHookActive_.store(hook != nullptr, std::memory_order_release);

            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                if (msg.message == WM_HOOK_REINSTALL && (!hook || msg.wParam)) {
                    if (hook) UnhookWindowsHookEx(hook);
                    hook = SetWindowsHookExW(WH_KEYBOARD_LL, lowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
                    kbHookActive_.store(hook != nullptr, std::memory_order_release);
                }
            }
            if (hook) {
                UnhookWindowsHookEx(hook);
                hook = nullptr;
            }
            s_hookInstance = nullptr;
            kbHookActive_.store(false, std::memory_order_release);
            hookThreadId_.store(0, std::memory_order_release);
        });
    }

    void uninstallKeyboardHook() {
        if (hookThread_.joinable()) {
            DWORD tid = hookThreadId_.load(std::memory_order_acquire);
            if (tid != 0) {
                PostThreadMessageW(tid, WM_QUIT, 0, 0);
            } else {
                for (int i = 0; i < 50; ++i) {
                    tid = hookThreadId_.load(std::memory_order_acquire);
                    if (tid != 0) {
                        PostThreadMessageW(tid, WM_QUIT, 0, 0);
                        break;
                    }
                    Sleep(1);
                }
            }
            hookThread_.join();
        }
    }

    void drainHookEvents() {
        std::vector<HookKeyEvent> local;
        {
            std::lock_guard<std::mutex> lk(hookQueueMu_);
            // Give Raw Input a short opportunity to claim the gesture first.
            auto end = std::find_if(hookQueue_.begin(), hookQueue_.end(), [](const HookKeyEvent& e) {
                return nowSeconds() - e.received < .04;
            });
            local.assign(hookQueue_.begin(), end);
            hookQueue_.erase(hookQueue_.begin(), end);
        }
        for (const HookKeyEvent& ev : local) {
            if (isTypingKey(ev.key)) lastHookTypingTime_ = nowSeconds();
            keyboard_.event(ev.key, false, 0, ev.isDown, ev.scanCode, ev.vk, ev.tick, ev.received);
            recomputeUnifiedKeys(ev.key, ev.scanCode);
        }
    }

    bool registerRawInput(HWND hwnd) {
        RAWINPUTDEVICE rid[3] = {};
        // Keyboard (Generic Desktop 0x01, Usage 0x06)
        rid[0].usUsagePage = 0x01;
        rid[0].usUsage = 0x06;
        rid[0].dwFlags = RIDEV_INPUTSINK | RIDEV_DEVNOTIFY;
        rid[0].hwndTarget = hwnd;
        // Mouse (Generic Desktop 0x01, Usage 0x02)
        rid[1].usUsagePage = 0x01;
        rid[1].usUsage = 0x02;
        rid[1].dwFlags = RIDEV_INPUTSINK;
        rid[1].hwndTarget = hwnd;
        // Graphics Tablet / Pen Digitizer (Digitizer 0x0D, Usage 0x02 Pen)
        rid[2].usUsagePage = 0x0D;
        rid[2].usUsage = 0x02;
        rid[2].dwFlags = RIDEV_INPUTSINK;
        rid[2].hwndTarget = hwnd;

        isRawInputRegistered = (RegisterRawInputDevices(rid, 3, sizeof(RAWINPUTDEVICE)) != FALSE);
        if (!isRawInputRegistered) {
            isRawInputRegistered = (RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE)) != FALSE);
        }
        refreshTabletPresence(nowSeconds());
        GetCursorPos(&lastCursorPos);
        return isRawInputRegistered;
    }

    bool isTabletConnected() const {
        if (tabletHardwareFound_) return true;
        if (lastTabletEventTime_ <= 0.0) return false;
        double now = nowSeconds();
        if (now - lastTabletEventTime_ >= 20.0) return false;
        // If no external physical tablet is connected and regular mouse input resumed, return cleanly to mouse
        if (lastRegularMouseEventTime_ > lastTabletEventTime_ + 1.2) return false;
        return true;
    }

    static bool isKnownTabletVid(DWORD vid) {
        switch (vid) {
            case 0x056A: // Wacom
            case 0x256C: // Huion / Gaomon
            case 0x28BD: // XP-Pen / UGEE
            case 0x5543: // UC-Logic / UGEE
            case 0x2FEB: // Veikk
            case 0x2179: // Hanvon
            case 0x33F8: // Xencelabs
            case 0x2FBB: // Parblo
                return true;
            default: return false;
        }
    }

    static bool isExcludedNonTabletVid(DWORD vid) {
        switch (vid) {
            case 0x05AC: // Apple USB
            case 0x004C: // Apple Bluetooth (Magic Trackpad)
            case 0x1B96: // N-Trig built-in laptop touchscreen
            case 0x045E: // Microsoft Surface built-in digitizer
            case 0x06CB: // Synaptics Precision Touchpad
            case 0x04F3: // ELAN laptop touchpad/touchscreen
            case 0x0488: // Cirque touchpad
            case 0x27C6: // Goodix touchscreen
            case 0x222A: // ILI Technology touchscreen
                return true;
            default: return false;
        }
    }

    static bool isExternalPhysicalDevicePath(HANDLE hDevice) {
        UINT nameLen = 0;
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, nullptr, &nameLen) != 0 || nameLen == 0) {
            return false;
        }
        std::wstring path(nameLen, L'\0');
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, path.data(), &nameLen) == (UINT)-1) {
            return false;
        }
        for (wchar_t& ch : path) ch = (wchar_t)towupper(ch);
        // Reject virtual / root-enumerated / ACPI / I2C built-in laptop digitizers & remote-desktop virtual HIDs
        if (path.find(L"ROOT#") != std::wstring::npos ||
            path.find(L"ACPI#") != std::wstring::npos ||
            path.find(L"SWD#") != std::wstring::npos ||
            path.find(L"VIRTUAL") != std::wstring::npos ||
            path.find(L"VHID") != std::wstring::npos ||
            path.find(L"RDP_") != std::wstring::npos ||
            path.find(L"I2C") != std::wstring::npos) {
            return false;
        }
        if (path.find(L"VEN_") != std::wstring::npos && path.find(L"USB#") == std::wstring::npos) {
            return false;
        }
        return (path.find(L"USB#") != std::wstring::npos ||
                path.find(L"VID_") != std::wstring::npos ||
                path.find(L"BTH") != std::wstring::npos);
    }

    static bool isExternalTabletDevice(HANDLE hDevice) {
        RID_DEVICE_INFO info = {};
        info.cbSize = sizeof(info);
        UINT cb = sizeof(info);
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICEINFO, &info, &cb) == (UINT)-1) return false;
        if (info.dwType != RIM_TYPEHID) return false;
        if (isExcludedNonTabletVid(info.hid.dwVendorId)) return false;
        if (!isExternalPhysicalDevicePath(hDevice)) return false;
        // Known dedicated graphics tablet vendor: require Digitizer (0x0D) or vendor-specific (>= 0xFF00) interface
        if (isKnownTabletVid(info.hid.dwVendorId)) {
            return info.hid.usUsagePage == 0x0D || info.hid.usUsagePage >= 0xFF00;
        }
        // Unknown external USB/BT vendor: require EXPLICIT Pen usage (0x02) — NEVER generic Digitizer (0x01) / TouchScreen (0x04) / TouchPad (0x05)
        return info.hid.usUsagePage == 0x0D && info.hid.usUsage == 0x02;
    }

    static bool isVerifiedPenEventDevice(HANDLE hDevice) {
        RID_DEVICE_INFO info = {};
        info.cbSize = sizeof(info);
        UINT cb = sizeof(info);
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICEINFO, &info, &cb) == (UINT)-1) return false;
        if (info.dwType != RIM_TYPEHID) return false;
        if (info.hid.usUsagePage != 0x0D || info.hid.usUsage != 0x02) return false;
        UINT nameLen = 0;
        if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, nullptr, &nameLen) == 0 && nameLen > 0) {
            std::wstring path(nameLen, L'\0');
            if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, path.data(), &nameLen) != (UINT)-1) {
                for (wchar_t& ch : path) ch = (wchar_t)towupper(ch);
                if (path.find(L"ROOT#") != std::wstring::npos ||
                    path.find(L"VIRTUAL") != std::wstring::npos ||
                    path.find(L"VHID") != std::wstring::npos ||
                    path.find(L"RDP_") != std::wstring::npos) {
                    return false;
                }
            }
        }
        return true;
    }

    void refreshTabletPresence(double now) {
        lastTabletScanTime_ = now;
        UINT numDevices = 0;
        if (GetRawInputDeviceList(nullptr, &numDevices, sizeof(RAWINPUTDEVICELIST)) != 0 || numDevices == 0) {
            tabletHardwareFound_ = false;
            return;
        }
        std::vector<RAWINPUTDEVICELIST> list(numDevices);
        if (GetRawInputDeviceList(list.data(), &numDevices, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1) {
            tabletHardwareFound_ = false;
            return;
        }
        bool found = false;
        for (UINT i = 0; i < numDevices; ++i) {
            if (list[i].dwType != RIM_TYPEHID) continue;
            if (isExternalTabletDevice(list[i].hDevice)) {
                found = true;
                break;
            }
        }
        tabletHardwareFound_ = found;
    }

    /// Drops every held key / mouse button and re-syncs the cursor. Called after Win+L unlock,
    /// sleep/resume and display changes: the key-up events for Win+L (and anything held while the
    /// secure desktop was up) never reach us, so stale state would otherwise pin the cat's paws.
    void resetAllState() {
        std::vector<PhysicalKey> held(activeKeys.begin(), activeKeys.end());
        keyboard_.reset();
        { std::lock_guard<std::mutex> lk(hookQueueMu_); hookQueue_.clear(); }
        for (PhysicalKey k : held) recomputeUnifiedKeys(k);
        activeKeys.clear();
        pressedOrder.clear();
        if (leftMouseDown) updateMouseButton(0, false);
        if (rightMouseDown) updateMouseButton(1, false);
        if (otherMouseDown) updateMouseButton(2, false);
        rawDeltaAccumX = 0.0f;
        rawDeltaAccumY = 0.0f;
        mouseVelocity = { 0.0f, 0.0f };
        GetCursorPos(&lastCursorPos);
        lastRawKbTime_ = 0.0;
        lastRawTypingTime_ = lastHookTypingTime_ = lastFallbackTypingTime_ = -10.0;
        nextKeyboardRecoveryTime_ = 0.0;
        lastRawMouseTime_ = 0.0;
        lastRawLeftBtnTime_ = 0.0;
        lastRawRightBtnTime_ = 0.0;
        lastRawOtherBtnTime_ = 0.0;
    }

    void recoverKeyboardDelivery(HWND hwnd, double now, bool fullscreen) {
        if (now < nextKeyboardRecoveryTime_) return;
        const bool rawStalled = fullscreen && now - lastRawKbTime_ > 3.0;
        // A modifier can still arrive through Raw Input when ordinary cloud-desktop keys are missing.
        const bool typingUsesFallback = now - lastFallbackTypingTime_ < 1.0
            && lastFallbackTypingTime_ - std::max(lastRawTypingTime_, lastHookTypingTime_) > 0.25;
        if (!rawStalled && !typingUsesFallback) return;
        nextKeyboardRecoveryTime_ = now + 5.0;
        registerRawInput(hwnd);
        installKeyboardHook(hwnd, typingUsesFallback);
    }

    static bool isMouseButtonsSwapped() {
        return GetSystemMetrics(SM_SWAPBUTTON) != 0;
    }

    void handleRawInput(LPARAM lParam) {
        UINT size = 0;
        if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 || size == 0) {
            return;
        }
        // Gaming mice can post 1000–8000 WM_INPUT/s: avoid a heap allocation per message.
        alignas(8) BYTE stackBuf[256];
        std::vector<BYTE> heapBuf;
        BYTE* data = stackBuf;
        if (size > sizeof(stackBuf)) {
            heapBuf.resize(size);
            data = heapBuf.data();
        }
        if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, data, &size, sizeof(RAWINPUTHEADER)) != size) {
            return;
        }

        const RAWINPUT* raw = reinterpret_cast<const RAWINPUT*>(data);
        if (raw->header.dwType == RIM_TYPEKEYBOARD) {
            const RAWKEYBOARD& kb = raw->data.keyboard;
            // Ignore synthetic overrun / pause prefix
            if (!wininput::validPacket(kb.MakeCode, kb.VKey)) return;
            PhysicalKey key = mapRawInputKey(kb.MakeCode, kb.Flags, kb.VKey);
            if (key == PhysicalKey::None) return;

            bool isBreak = (kb.Flags & RI_KEY_BREAK) != 0;
            lastRawKbTime_ = nowSeconds();
            if (isTypingKey(key)) lastRawTypingTime_ = lastRawKbTime_;
            UINT scan = wininput::normalizeScan(kb.MakeCode, (kb.Flags & RI_KEY_E0) != 0, (kb.Flags & RI_KEY_E1) != 0);
            keyboard_.event(key, true, reinterpret_cast<uintptr_t>(raw->header.hDevice), !isBreak,
                            scan, static_cast<UINT>(physicalKeyToVk(key)), static_cast<DWORD>(GetMessageTime()), lastRawKbTime_);
            recomputeUnifiedKeys(key, scan);
        } else if (raw->header.dwType == RIM_TYPEMOUSE) {
            const RAWMOUSE& m = raw->data.mouse;
            double now = nowSeconds();
            lastRawMouseTime_ = now;
            if ((m.usFlags & MOUSE_MOVE_ABSOLUTE) == 0 && (m.lLastX != 0 || m.lLastY != 0)) {
                rawDeltaAccumX += (float)m.lLastX;
                rawDeltaAccumY += (float)m.lLastY;
                lastMouseMoveTime = now;
                lastRegularMouseEventTime_ = now;
            }
            if (m.usButtonFlags != 0) lastRegularMouseEventTime_ = now;
            bool swapped = isMouseButtonsSwapped();
            int primaryBtn = swapped ? 1 : 0;
            int secondaryBtn = swapped ? 0 : 1;
            auto recordBtnTime = [&](int btn) {
                if (btn == 0) lastRawLeftBtnTime_ = now;
                else lastRawRightBtnTime_ = now;
            };
            if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)   { recordBtnTime(primaryBtn);   updateMouseButton(primaryBtn, true); }
            if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)     { recordBtnTime(primaryBtn);   updateMouseButton(primaryBtn, false); }
            if (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)  { recordBtnTime(secondaryBtn); updateMouseButton(secondaryBtn, true); }
            if (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)    { recordBtnTime(secondaryBtn); updateMouseButton(secondaryBtn, false); }
            if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN) { lastRawOtherBtnTime_ = now;  updateMouseButton(2, true); }
            if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)   { lastRawOtherBtnTime_ = now;  updateMouseButton(2, false); }
            if (m.usButtonFlags & RI_MOUSE_WHEEL)              lastMouseMoveTime = now;
        } else if (raw->header.dwType == RIM_TYPEHID) {
            if (raw->data.hid.dwSizeHid > 0 && raw->data.hid.dwCount > 0) {
                HANDLE hDev = raw->header.hDevice;
                auto it = verifiedPenDeviceCache_.find(hDev);
                bool isPen = false;
                if (it != verifiedPenDeviceCache_.end()) {
                    isPen = it->second;
                } else {
                    if (verifiedPenDeviceCache_.size() > 64) verifiedPenDeviceCache_.clear();
                    isPen = isVerifiedPenEventDevice(hDev);
                    verifiedPenDeviceCache_[hDev] = isPen;
                }
                if (isPen) {
                    double now = nowSeconds();
                    lastTabletEventTime_ = now;
                    lastMouseMoveTime = now;
                }
            }
        }
    }

    /// Called at 60Hz from main loop to compute smooth cursor velocity (works in desktop & locked-cursor games!).
    void pollMouse(float dt) {
        drainHookEvents();
        double now = nowSeconds();
        if (now - lastTabletScanTime_ > 2.5) {
            refreshTabletPresence(now);
        }
        POINT cur = lastCursorPos;
        GetCursorPos(&cur);
        float dx = (float)(cur.x - lastCursorPos.x);
        float dy = (float)(cur.y - lastCursorPos.y);
        lastCursorPos = cur;

        // If cursor is locked by a game (dx==0, dy==0), fall back to raw mouse hardware deltas!
        if (std::fabs(dx) < 0.5f && std::fabs(dy) < 0.5f && (std::fabs(rawDeltaAccumX) > 0.5f || std::fabs(rawDeltaAccumY) > 0.5f)) {
            dx = rawDeltaAccumX;
            dy = rawDeltaAccumY;
        }
        rawDeltaAccumX = 0.0f;
        rawDeltaAccumY = 0.0f;

        float dist = std::hypot(dx, dy);
        if (dist > 0.4f && dt > 0.001f) {
            lastMouseMoveTime = nowSeconds();
            mouseVelocity.x = dx / dt;
            mouseVelocity.y = dy / dt;
        } else {
            mouseVelocity.x *= 0.82f;
            mouseVelocity.y *= 0.82f;
        }

        now = nowSeconds();
        pollAsyncFallback(now);
        while (!recentKeyTimes_.empty() && now - recentKeyTimes_.front() > 10.0) {
            recentKeyTimes_.pop_front();
        }
    }

    int currentKPM() const {
        return (int)recentKeyTimes_.size() * 6;
    }

    void removeKeyboardDevice(HANDLE device) {
        for (auto key : keyboard_.removeDevice(reinterpret_cast<uintptr_t>(device), nowSeconds()))
            recomputeUnifiedKeys(key);
    }

    void invalidateDeviceCache() {
        verifiedPenDeviceCache_.clear();
    }

private:
    struct HookKeyEvent {
        PhysicalKey key;
        bool isDown;
        UINT scanCode;
        UINT vk;
        DWORD tick;
        double received;
    };

    void enqueueHookKeyEvent(PhysicalKey key, bool isDown, UINT scanCode, UINT vk, DWORD tick) {
        {
            std::lock_guard<std::mutex> lk(hookQueueMu_);
            if (hookQueue_.size() < 256) {
                hookQueue_.push_back({key, isDown, scanCode, vk, tick, nowSeconds()});
            }
        }
        HWND h = hookNotifyHwnd_.load(std::memory_order_relaxed);
        if (h) PostMessageW(h, WM_HOOK_KEY_EVENT, 0, 0);
    }

    std::thread hookThread_;
    std::atomic<DWORD> hookThreadId_{0};
    std::atomic<bool> kbHookActive_{false};
    std::atomic<HWND> hookNotifyHwnd_{nullptr};
    std::mutex hookQueueMu_;
    std::vector<HookKeyEvent> hookQueue_;

    std::deque<double> recentKeyTimes_;
    wininput::KeyboardState<PhysicalKey> keyboard_;
    std::unordered_map<HANDLE, bool> verifiedPenDeviceCache_;
    double lastRawKbTime_ = 0.0;
    double lastRawTypingTime_ = -10.0;
    double lastHookTypingTime_ = -10.0;
    double lastFallbackTypingTime_ = -10.0;
    double nextKeyboardRecoveryTime_ = 0.0;
    double lastRawMouseTime_ = 0.0;
    double lastRawLeftBtnTime_ = 0.0;
    double lastRawRightBtnTime_ = 0.0;
    double lastRawOtherBtnTime_ = 0.0;
    bool tabletHardwareFound_ = false;
    double lastTabletEventTime_ = 0.0;
    double lastRegularMouseEventTime_ = 0.0;
    double lastTabletScanTime_ = 0.0;

    static bool isTypingKey(PhysicalKey key) {
        int vk = physicalKeyToVk(key);
        return (vk >= 'A' && vk <= 'Z') || vk == VK_BACK || vk == VK_DELETE;
    }

    static int physicalKeyToVk(PhysicalKey k) {
        switch (k) {
            case PhysicalKey::A: return 'A'; case PhysicalKey::B: return 'B'; case PhysicalKey::C: return 'C';
            case PhysicalKey::D: return 'D'; case PhysicalKey::E: return 'E'; case PhysicalKey::F: return 'F';
            case PhysicalKey::G: return 'G'; case PhysicalKey::H: return 'H'; case PhysicalKey::I: return 'I';
            case PhysicalKey::J: return 'J'; case PhysicalKey::K: return 'K'; case PhysicalKey::L: return 'L';
            case PhysicalKey::M: return 'M'; case PhysicalKey::N: return 'N'; case PhysicalKey::O: return 'O';
            case PhysicalKey::P: return 'P'; case PhysicalKey::Q: return 'Q'; case PhysicalKey::R: return 'R';
            case PhysicalKey::S: return 'S'; case PhysicalKey::T: return 'T'; case PhysicalKey::U: return 'U';
            case PhysicalKey::V: return 'V'; case PhysicalKey::W: return 'W'; case PhysicalKey::X: return 'X';
            case PhysicalKey::Y: return 'Y'; case PhysicalKey::Z: return 'Z';
            case PhysicalKey::K0: return '0'; case PhysicalKey::K1: return '1'; case PhysicalKey::K2: return '2';
            case PhysicalKey::K3: return '3'; case PhysicalKey::K4: return '4'; case PhysicalKey::K5: return '5';
            case PhysicalKey::K6: return '6'; case PhysicalKey::K7: return '7'; case PhysicalKey::K8: return '8';
            case PhysicalKey::K9: return '9';
            case PhysicalKey::Space: return VK_SPACE; case PhysicalKey::Enter: return VK_RETURN;
            case PhysicalKey::Backspace: return VK_BACK; case PhysicalKey::Tab: return VK_TAB;
            case PhysicalKey::Escape: return VK_ESCAPE; case PhysicalKey::CapsLock: return VK_CAPITAL;
            case PhysicalKey::LeftShift: return VK_LSHIFT; case PhysicalKey::RightShift: return VK_RSHIFT;
            case PhysicalKey::LeftControl: return VK_LCONTROL; case PhysicalKey::RightControl: return VK_RCONTROL;
            case PhysicalKey::LeftOption: return VK_LMENU; case PhysicalKey::RightOption: return VK_RMENU;
            case PhysicalKey::LeftCommand: return VK_LWIN; case PhysicalKey::RightCommand: return VK_RWIN;
            case PhysicalKey::ArrowUp: return VK_UP; case PhysicalKey::ArrowDown: return VK_DOWN;
            case PhysicalKey::ArrowLeft: return VK_LEFT; case PhysicalKey::ArrowRight: return VK_RIGHT;
            case PhysicalKey::F1: return VK_F1; case PhysicalKey::F2: return VK_F2; case PhysicalKey::F3: return VK_F3;
            case PhysicalKey::F4: return VK_F4; case PhysicalKey::F5: return VK_F5; case PhysicalKey::F6: return VK_F6;
            case PhysicalKey::F7: return VK_F7; case PhysicalKey::F8: return VK_F8; case PhysicalKey::F9: return VK_F9;
            case PhysicalKey::F10: return VK_F10; case PhysicalKey::F11: return VK_F11; case PhysicalKey::F12: return VK_F12;
            case PhysicalKey::Minus: return VK_OEM_MINUS; case PhysicalKey::Equal: return VK_OEM_PLUS;
            case PhysicalKey::LeftBracket: return VK_OEM_4; case PhysicalKey::RightBracket: return VK_OEM_6;
            case PhysicalKey::Backslash: return VK_OEM_5; case PhysicalKey::Semicolon: return VK_OEM_1;
            case PhysicalKey::Quote: return VK_OEM_7; case PhysicalKey::Comma: return VK_OEM_COMMA;
            case PhysicalKey::Period: return VK_OEM_PERIOD; case PhysicalKey::Slash: return VK_OEM_2;
            case PhysicalKey::Grave: return VK_OEM_3; case PhysicalKey::ForwardDelete: return VK_DELETE;
            default: return 0;
        }
    }

    void pollAsyncFallback(double now) {
        struct VkEntry { int vk; PhysicalKey key; };
        static constexpr VkEntry kTable[] = {
            {'A', PhysicalKey::A}, {'B', PhysicalKey::B}, {'C', PhysicalKey::C}, {'D', PhysicalKey::D},
            {'E', PhysicalKey::E}, {'F', PhysicalKey::F}, {'G', PhysicalKey::G}, {'H', PhysicalKey::H},
            {'I', PhysicalKey::I}, {'J', PhysicalKey::J}, {'K', PhysicalKey::K}, {'L', PhysicalKey::L},
            {'M', PhysicalKey::M}, {'N', PhysicalKey::N}, {'O', PhysicalKey::O}, {'P', PhysicalKey::P},
            {'Q', PhysicalKey::Q}, {'R', PhysicalKey::R}, {'S', PhysicalKey::S}, {'T', PhysicalKey::T},
            {'U', PhysicalKey::U}, {'V', PhysicalKey::V}, {'W', PhysicalKey::W}, {'X', PhysicalKey::X},
            {'Y', PhysicalKey::Y}, {'Z', PhysicalKey::Z},
            {'0', PhysicalKey::K0}, {'1', PhysicalKey::K1}, {'2', PhysicalKey::K2}, {'3', PhysicalKey::K3},
            {'4', PhysicalKey::K4}, {'5', PhysicalKey::K5}, {'6', PhysicalKey::K6}, {'7', PhysicalKey::K7},
            {'8', PhysicalKey::K8}, {'9', PhysicalKey::K9},
            {VK_SPACE, PhysicalKey::Space}, {VK_RETURN, PhysicalKey::Enter}, {VK_BACK, PhysicalKey::Backspace},
            {VK_TAB, PhysicalKey::Tab}, {VK_ESCAPE, PhysicalKey::Escape}, {VK_CAPITAL, PhysicalKey::CapsLock},
            {VK_LSHIFT, PhysicalKey::LeftShift}, {VK_RSHIFT, PhysicalKey::RightShift},
            {VK_LCONTROL, PhysicalKey::LeftControl}, {VK_RCONTROL, PhysicalKey::RightControl},
            {VK_LMENU, PhysicalKey::LeftOption}, {VK_RMENU, PhysicalKey::RightOption},
            {VK_LWIN, PhysicalKey::LeftCommand}, {VK_RWIN, PhysicalKey::RightCommand},
            {VK_UP, PhysicalKey::ArrowUp}, {VK_DOWN, PhysicalKey::ArrowDown},
            {VK_LEFT, PhysicalKey::ArrowLeft}, {VK_RIGHT, PhysicalKey::ArrowRight},
            {VK_F1, PhysicalKey::F1}, {VK_F2, PhysicalKey::F2}, {VK_F3, PhysicalKey::F3}, {VK_F4, PhysicalKey::F4},
            {VK_F5, PhysicalKey::F5}, {VK_F6, PhysicalKey::F6}, {VK_F7, PhysicalKey::F7}, {VK_F8, PhysicalKey::F8},
            {VK_F9, PhysicalKey::F9}, {VK_F10, PhysicalKey::F10}, {VK_F11, PhysicalKey::F11}, {VK_F12, PhysicalKey::F12},
            {VK_OEM_MINUS, PhysicalKey::Minus}, {VK_OEM_PLUS, PhysicalKey::Equal},
            {VK_OEM_4, PhysicalKey::LeftBracket}, {VK_OEM_6, PhysicalKey::RightBracket},
            {VK_OEM_5, PhysicalKey::Backslash}, {VK_OEM_1, PhysicalKey::Semicolon},
            {VK_OEM_7, PhysicalKey::Quote}, {VK_OEM_COMMA, PhysicalKey::Comma},
            {VK_OEM_PERIOD, PhysicalKey::Period}, {VK_OEM_2, PhysicalKey::Slash},
            {VK_OEM_3, PhysicalKey::Grave}, {VK_DELETE, PhysicalKey::ForwardDelete}
        };

        for (const auto& e : kTable) {
            bool down = (GetAsyncKeyState(e.vk) & 0x8000) != 0;
            bool was = keyboard_.active(e.key);
            keyboard_.poll(e.key, down, now);
            if (!was && keyboard_.active(e.key) && isTypingKey(e.key)) lastFallbackTypingTime_ = now;
            recomputeUnifiedKeys(e.key);
        }

        // Reconcile each mouse button using its own button-event timestamp (not cursor motion!).
        // GetAsyncKeyState always queries physical buttons, so remap when SM_SWAPBUTTON is enabled.
        bool swapped = isMouseButtonsSwapped();
        int primaryVk = swapped ? VK_RBUTTON : VK_LBUTTON;
        int secondaryVk = swapped ? VK_LBUTTON : VK_RBUTTON;
        if (leftMouseDown) {
            bool lDown = (GetAsyncKeyState(primaryVk) & 0x8000) != 0;
            if (!lDown && (now - lastRawLeftBtnTime_) > 0.20) updateMouseButton(0, false);
        } else if ((now - lastRawMouseTime_) > 0.25 && (GetAsyncKeyState(primaryVk) & 0x8000) != 0) {
            updateMouseButton(0, true);
        }
        if (rightMouseDown) {
            bool rDown = (GetAsyncKeyState(secondaryVk) & 0x8000) != 0;
            if (!rDown && (now - lastRawRightBtnTime_) > 0.20) updateMouseButton(1, false);
        } else if ((now - lastRawMouseTime_) > 0.25 && (GetAsyncKeyState(secondaryVk) & 0x8000) != 0) {
            updateMouseButton(1, true);
        }
        if (otherMouseDown) {
            bool mDown = ((GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0)
                      || ((GetAsyncKeyState(VK_XBUTTON1) & 0x8000) != 0)
                      || ((GetAsyncKeyState(VK_XBUTTON2) & 0x8000) != 0);
            if (!mDown && (now - lastRawOtherBtnTime_) > 0.20) updateMouseButton(2, false);
        } else if ((now - lastRawMouseTime_) > 0.25 && (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0) {
            updateMouseButton(2, true);
        }
    }

    void recomputeUnifiedKeys(PhysicalKey key, UINT scanCode = 0) {
        bool wasActive = activeKeys.count(key) > 0;
        bool isNowActive = keyboard_.active(key);
        if (isNowActive && !wasActive) {
            activeKeys.insert(key);
            pressedOrder.erase(std::remove(pressedOrder.begin(), pressedOrder.end(), key), pressedOrder.end());
            pressedOrder.push_back(key);
            double now = nowSeconds();
            lastKeyActivityTime = now;
            recentKeyTimes_.push_back(now);
            totalKeystrokesToday++;
            if (onKeyDown) onKeyDown(key, scanCode);
        } else if (!isNowActive && wasActive) {
            activeKeys.erase(key);
            pressedOrder.erase(std::remove(pressedOrder.begin(), pressedOrder.end(), key), pressedOrder.end());
            if (onKeyUp) onKeyUp(key);
        }
    }

    void updateMouseButton(int button, bool isDown) {
        bool prev = false;
        if (button == 0) { prev = leftMouseDown; leftMouseDown = isDown; }
        else if (button == 1) { prev = rightMouseDown; rightMouseDown = isDown; }
        else { prev = otherMouseDown; otherMouseDown = isDown; }

        if (prev != isDown) {
            double now = nowSeconds();
            lastMouseMoveTime = now;
            if (isDown) lastMouseClickTime = now;
            if (onMouseClick) onMouseClick(button, isDown);
        }
    }
};
