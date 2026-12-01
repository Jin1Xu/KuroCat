#pragma once
#include <cmath>
#include <vector>
#include <unordered_map>
#include <random>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include <sys/stat.h>
#include "KeyMap.hpp"
#include "InputEngine.hpp"
#include "../../shared/Gamepad.hpp"
#include "../../shared/SkinSpec.hpp"
#include "../../shared/SkinSwap.hpp"
#include "../../shared/UiLanguage.hpp"

enum class CatCoatTheme : int {
    ClassicBlack = 0,
    Siamese = 1,
    Shorthair = 2,
    OrangeWhite = 3
};

enum class KeyboardTheme : int {
    ClassicMilk = 0,
    MidnightHacker = 1,
    RetroCream = 2
};

enum class EyeColorTheme : int {
    NeonChartreuse = 0,
    SiameseBlue = 1,
    WarmAmber = 2,
    IceCyan = 3,
    SoftAmber = 4,
    ReferenceHazel = 5
};

struct CatSettings {
    kuropad::Preferences gamepad;
    bool showKeyBadges = true;
    bool showMouseBadges = true;
    bool showKeyLegends = true;
    bool footEasterEgg = true;
    bool tailEasterEgg = true;
    bool keyboardMarquee = true;
    int keySoundProfile = 0; // keysound::Profile: 0 = off, 1 = linear, 2 = tactile, 3 = clicky, 4 = mahjong
    int keySoundVolume = 60; // 0..100
    int purrMode = 1;        // keysound::PurrMode: 0 = off, 1 = pet/sleep (default), 2 = always
    int purrVolume = 55;     // 0..100
    bool skinSwapAnimation = true;
    bool levelKeyboard = true;
    int obsCaptureMode = 0; // 0 = off, 1 = OBS transparent window capture, 2 = OBS green screen (#00FF00)
    bool obsHideDesktop = false;
    bool autoHideFullscreen = false;
    bool autoHeadphonesOnMusic = true;
    bool suppressAutoUpdatePrompt = false;
    std::string lastSeenChangelogVersion;
    int tabletMode = 0; // 0 = auto-detect tablet/stylus, 1 = always tablet, 2 = always mouse
    bool flipHorizontal = false;
    float rotationDeg = 0.0f; // -180..180 degrees
    bool whiteOutline = true;
    bool enableAnger = true;
    bool enableDragAnimation = true;
    int language = kuro_i18n::LANG_ZH; // 0 = 简体中文, 1 = English, 2 = Русский (config "language"; "isEnglish" kept for older builds)
    bool isEditMode = false; // runtime-only interactive resize & rotate box
    bool petInteraction = true;
    bool alwaysHunt = false;

    bool showsKeyboardMarquee() const { return keyboardMarquee && obsCaptureMode != 2; }
    bool fullClickThrough = false;
    bool alwaysOnTop = true;
    // 60fps redraws of a translucent window overload software compositors (统信 UOS / 麒麟 on
    // integrated or 国产 GPUs, VMs) and made the whole desktop lag. Default is adaptive 30/20/10fps.
    bool highFrameRate = false;
    float scale = 1.0f;
    CatCoatTheme coatTheme = CatCoatTheme::ClassicBlack;
    KeyboardTheme keyboardTheme = KeyboardTheme::ClassicMilk;
    EyeColorTheme eyeTheme = EyeColorTheme::NeonChartreuse;
    bool overrideSkinIris = false;
    // Content id of the imported .kurocat skin in use; empty = the built-in coatTheme.
    std::string customSkin;
    // Content id of the imported .kurokb / keyboard.json skin in use; empty = the built-in keyboardTheme.
    std::string customKeyboard;
    std::string customSkinsDir;
    int posX = -99999;
    int posY = -99999;

    static std::string configPath() {
        const char* xdg = std::getenv("XDG_CONFIG_HOME");
        std::string dir;
        if (xdg && xdg[0]) dir = std::string(xdg) + "/kurocat";
        else {
            const char* home = std::getenv("HOME");
            dir = std::string(home ? home : "/tmp") + "/.config/kurocat";
        }
        return dir;
    }

    void load() {
        std::ifstream f(configPath() + "/config.ini");
        if (!f.is_open()) return;
        std::string line;
        bool sawLanguage = false;
        while (std::getline(f, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq);
            std::string v = line.substr(eq + 1);
            try {
                if (k == "gamepadMode") gamepad.mode = std::clamp(std::stoi(v),0,4);
                else if (k == "gamepadDefault") gamepad.fallback = std::clamp(std::stoi(v),0,3);
                else if (k == "gamepadLayouts") gamepad.load(v);
                else if (k == "showKeyBadges") showKeyBadges = (std::stoi(v) != 0);
                else if (k == "showMouseBadges") showMouseBadges = (std::stoi(v) != 0);
                else if (k == "showKeyLegends") showKeyLegends = (std::stoi(v) != 0);
                else if (k == "footEasterEgg") footEasterEgg = (std::stoi(v) != 0);
                else if (k == "tailEasterEgg") tailEasterEgg = (std::stoi(v) != 0);
                else if (k == "keyboardMarquee") keyboardMarquee = (std::stoi(v) != 0);
                else if (k == "keySoundProfile") keySoundProfile = std::clamp(std::stoi(v), 0, 4);
                else if (k == "keySoundVolume") keySoundVolume = std::clamp(std::stoi(v), 0, 100);
                else if (k == "purrMode") purrMode = std::clamp(std::stoi(v), 0, 2);
                else if (k == "purrVolume") purrVolume = std::clamp(std::stoi(v), 0, 100);
                else if (k == "skinSwapAnimation") skinSwapAnimation = (std::stoi(v) != 0);
                else if (k == "levelKeyboard") levelKeyboard = (std::stoi(v) != 0);
                else if (k == "obsCaptureMode") obsCaptureMode = std::clamp(std::stoi(v), 0, 2);
                else if (k == "obsHideDesktop") obsHideDesktop = (std::stoi(v) != 0);
                else if (k == "autoHideFullscreen") autoHideFullscreen = (std::stoi(v) != 0);
                else if (k == "autoHeadphonesOnMusic") autoHeadphonesOnMusic = (std::stoi(v) != 0);
                else if (k == "suppressAutoUpdatePrompt") suppressAutoUpdatePrompt = (std::stoi(v) != 0);
                else if (k == "lastSeenChangelogVersion") {
                    while (!v.empty() && (v.back() == '\r' || v.back() == ' ' || v.back() == '\t')) v.pop_back();
                    lastSeenChangelogVersion = v;
                }
                else if (k == "tabletMode") tabletMode = std::clamp(std::stoi(v), 0, 2);
                else if (k == "flipHorizontal") flipHorizontal = (std::stoi(v) != 0);
                else if (k == "rotationDeg") rotationDeg = std::clamp(std::stof(v), -180.0f, 180.0f);
                else if (k == "whiteOutline") whiteOutline = (std::stoi(v) != 0);
                else if (k == "enableAnger") enableAnger = (std::stoi(v) != 0);
                else if (k == "enableDragAnimation") enableDragAnimation = (std::stoi(v) != 0);
                else if (k == "isEnglish") { if (!sawLanguage) language = (std::stoi(v) != 0) ? kuro_i18n::LANG_EN : kuro_i18n::LANG_ZH; }
                else if (k == "language") { language = kuro_i18n::clampLanguage(std::stoi(v)); sawLanguage = true; }
                else if (k == "petInteraction") petInteraction = (std::stoi(v) != 0);
                else if (k == "alwaysHunt") alwaysHunt = (std::stoi(v) != 0);
                else if (k == "fullClickThrough") fullClickThrough = (std::stoi(v) != 0);
                else if (k == "alwaysOnTop") alwaysOnTop = (std::stoi(v) != 0);
                else if (k == "highFrameRate") highFrameRate = (std::stoi(v) != 0);
                else if (k == "scale") scale = std::clamp(std::stof(v), 0.45f, 2.50f);
                else if (k == "coatTheme") coatTheme = (CatCoatTheme)std::clamp(std::stoi(v), 0, 3);
                else if (k == "keyboardTheme") keyboardTheme = (KeyboardTheme)std::clamp(std::stoi(v), 0, 2);
                else if (k == "eyeTheme") eyeTheme = (EyeColorTheme)std::clamp(std::stoi(v), 0, 5);
                else if (k == "overrideSkinIris") overrideSkinIris = (std::stoi(v) != 0);
                else if (k == "customSkin") customSkin = v.size() == 16 && v.find_first_not_of("0123456789abcdef") == std::string::npos ? v : "";
                else if (k == "customKeyboard") customKeyboard = v.size() == 16 && v.find_first_not_of("0123456789abcdef") == std::string::npos ? v : "";
                else if (k == "customSkinsDir") {
                    while (!v.empty() && (v.back() == '\r' || v.back() == ' ' || v.back() == '\t')) v.pop_back();
                    customSkinsDir = v;
                }
                else if (k == "posX") posX = std::stoi(v);
                else if (k == "posY") posY = std::stoi(v);
            } catch (...) {}
        }
        KeyboardLayout::levelKeyboard() = levelKeyboard;
        kuro_i18n::currentLanguage() = language;
    }

    void save() const {
        std::string dir = configPath();
        std::string parent = dir.substr(0, dir.find_last_of('/'));
        mkdir(parent.c_str(), 0755);
        mkdir(dir.c_str(), 0755);
        std::ofstream f(dir + "/config.ini");
        if (!f.is_open()) return;
        f << "gamepadMode=" << gamepad.mode << "\n"
          << "gamepadDefault=" << gamepad.fallback << "\n"
          << "gamepadLayouts=" << gamepad.serialized() << "\n"
          << "showKeyBadges=" << (showKeyBadges ? 1 : 0) << "\n"
          << "showMouseBadges=" << (showMouseBadges ? 1 : 0) << "\n"
          << "showKeyLegends=" << (showKeyLegends ? 1 : 0) << "\n"
          << "footEasterEgg=" << (footEasterEgg ? 1 : 0) << "\n"
          << "tailEasterEgg=" << (tailEasterEgg ? 1 : 0) << "\n"
          << "keyboardMarquee=" << (keyboardMarquee ? 1 : 0) << "\n"
          << "keySoundProfile=" << keySoundProfile << "\n"
          << "keySoundVolume=" << keySoundVolume << "\n"
          << "purrMode=" << purrMode << "\n"
          << "purrVolume=" << purrVolume << "\n"
          << "skinSwapAnimation=" << (skinSwapAnimation ? 1 : 0) << "\n"
          << "levelKeyboard=" << (levelKeyboard ? 1 : 0) << "\n"
          << "obsCaptureMode=" << obsCaptureMode << "\n"
          << "obsHideDesktop=" << (obsHideDesktop ? 1 : 0) << "\n"
          << "autoHideFullscreen=" << (autoHideFullscreen ? 1 : 0) << "\n"
          << "autoHeadphonesOnMusic=" << (autoHeadphonesOnMusic ? 1 : 0) << "\n"
          << "suppressAutoUpdatePrompt=" << (suppressAutoUpdatePrompt ? 1 : 0) << "\n"
          << "lastSeenChangelogVersion=" << lastSeenChangelogVersion << "\n"
          << "tabletMode=" << tabletMode << "\n"
          << "flipHorizontal=" << (flipHorizontal ? 1 : 0) << "\n"
          << "rotationDeg=" << rotationDeg << "\n"
          << "whiteOutline=" << (whiteOutline ? 1 : 0) << "\n"
          << "enableAnger=" << (enableAnger ? 1 : 0) << "\n"
          << "enableDragAnimation=" << (enableDragAnimation ? 1 : 0) << "\n"
          << "isEnglish=" << (language == kuro_i18n::LANG_EN ? 1 : 0) << "\n"
          << "language=" << kuro_i18n::clampLanguage(language) << "\n"
          << "petInteraction=" << (petInteraction ? 1 : 0) << "\n"
          << "alwaysHunt=" << (alwaysHunt ? 1 : 0) << "\n"
          << "fullClickThrough=" << (fullClickThrough ? 1 : 0) << "\n"
          << "alwaysOnTop=" << (alwaysOnTop ? 1 : 0) << "\n"
          << "highFrameRate=" << (highFrameRate ? 1 : 0) << "\n"
          << "scale=" << scale << "\n"
          << "coatTheme=" << (int)coatTheme << "\n"
          << "keyboardTheme=" << (int)keyboardTheme << "\n"
          << "eyeTheme=" << (int)eyeTheme << "\n"
          << "overrideSkinIris=" << (overrideSkinIris ? 1 : 0) << "\n"
          << "customSkin=" << customSkin << "\n"
          << "customKeyboard=" << customKeyboard << "\n"
          << "customSkinsDir=" << customSkinsDir << "\n";
        if (posX != -99999 && posY != -99999) {
            f << "posX=" << posX << "\nposY=" << posY << "\n";
        }
    }

    static std::string todayDateString() {
        std::time_t t = std::time(nullptr);
        std::tm lt = {};
        localtime_r(&t, &lt);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
        return buf;
    }

    static void loadStats(std::string& day, int& todayKeys, int& petCount) {
        day = todayDateString();
        todayKeys = 0;
        petCount = 0;
        std::ifstream f(configPath() + "/stats.ini");
        if (!f.is_open()) return;
        std::string savedDay;
        int savedKeys = 0;
        std::string line;
        while (std::getline(f, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq);
            std::string v = line.substr(eq + 1);
            try {
                if (k == "statsDay") savedDay = v;
                else if (k == "todayKeys") savedKeys = std::max(0, std::stoi(v));
                else if (k == "petCount") petCount = std::max(0, std::stoi(v));
            } catch (...) {}
        }
        if (savedDay == day) todayKeys = savedKeys;
    }

    static void saveStats(const std::string& day, int todayKeys, int petCount) {
        std::string dir = configPath();
        std::string parent = dir.substr(0, dir.find_last_of('/'));
        mkdir(parent.c_str(), 0755);
        mkdir(dir.c_str(), 0755);
        std::ofstream f(dir + "/stats.ini");
        if (!f.is_open()) return;
        f << "statsDay=" << day << "\n"
          << "todayKeys=" << std::max(0, todayKeys) << "\n"
          << "petCount=" << std::max(0, petCount) << "\n";
    }
};

struct Spring1D {
    float value = 0.0f;
    float velocity = 0.0f;
    float target = 0.0f;
    explicit Spring1D(float v = 0.0f) : value(v), velocity(0.0f), target(v) {}
    void step(float dt, float stiffness = 260.0f, float damping = 22.0f) {
        velocity += ((target - value) * stiffness - velocity * damping) * dt;
        value += velocity * dt;
    }
};

struct Spring2D {
    Spring1D x;
    Spring1D y;
    explicit Spring2D(Pt p = {0.0f, 0.0f}) : x(p.x), y(p.y) {}
    Pt point() const { return { x.value, y.value }; }
    void setTarget(Pt p) { x.target = p.x; y.target = p.y; }
    void step(float dt, float stiffness = 340.0f, float damping = 25.0f) {
        x.step(dt, stiffness, damping);
        y.step(dt, stiffness, damping);
    }
};

struct FloatingKeycap {
    std::string label;
    Pt position;
    Pt velocity;
    float age = 0.0f;
    float lifetime = 1.25f;
    float rotation = 0.0f;
};

struct PurrSparkle {
    Pt position;
    Pt velocity;
    float age = 0.0f;
    float lifetime = 0.9f;
    bool isSleepZ = false;
};

class CatPhysics {
public:
    static constexpr float CanvasWidth  = 360.0f;
    static constexpr float CanvasHeight = 320.0f;
    static constexpr Pt SeatAnchor      = { 184.0f, 226.0f };
    static constexpr Pt LeftPawRest     = { 164.0f, 235.0f };
    static constexpr Pt RightPawRest    = { 204.0f, 235.0f };
    static constexpr Pt HindFootRest    = { 214.0f, 234.0f };
    static constexpr Pt MouseBaseCenter = { 78.0f, 258.0f };

    Spring2D leftPaw{LeftPawRest};
    Spring2D rightPaw{RightPawRest};
    Spring2D hindFoot{HindFootRest};
    Spring1D hindFootActive{0.0f};
    Spring2D tailTip{{275.0f, 196.0f}};
    Spring1D tailTyping{0.0f};
    Spring2D tailFlick{{0.0f, 0.0f}};
    Spring1D tailCurl{0.0f};
    Spring1D tailAgility{0.0f};
    float tailFlickHold = 0.0f;
    float tailFlickCooldown = 0.0f;
    // Keyboard marquee: normalized position (0..1) of the light head, plus its speed boost.
    float marqueePhase = 0.0f;
    // Skin-swap transition: new cat slides in, bumps heads, old cat slides out (shared/SkinSwap.hpp).
    skinswap::Tracker skinSwap;
    bool isSkinSwapping() const { return skinSwap.active(); }
    Spring1D marqueeBoost{0.0f};

    Spring1D bodyShiftX{0.0f};
    Spring1D bodyTilt{0.0f};
    Spring1D bodySquash{1.0f};
    Spring1D headTilt{0.0f};
    Spring1D headYaw{0.0f};
    Spring1D headPitch{0.0f};
    Spring1D headOffsetY{0.0f};
    Spring1D earFold{0.0f};
    Spring1D earTwitch{0.0f};

    Spring2D eyeGaze{{0.0f, 0.0f}};
    Spring1D pupilScale{1.0f};
    Spring1D huntIntensity{0.0f};
    Spring1D scruffDrag{0.0f};
    Spring1D scruffSwing{0.0f};
    Spring1D scruffSwingY{0.0f};
    Spring1D scruffTailSwing{0.0f};
    Spring1D lieIntensity{0.0f};
    Spring1D angerIntensity{0.0f};
    Spring1D dizzyIntensity{0.0f};
    float dizzyPhase = 0.0f;
    Spring1D scruffDizzyIntensity{0.0f};
    bool isScruffDragging_ = false;
    float scruffDragDx_ = 0.0f;
    float scruffDragDy_ = 0.0f;
    float scruffDragAccumX_ = 0.0f;
    float scruffDragAccumY_ = 0.0f;
    float scruffShakeDuration = 0.0f;
    Pt scruffShakeDir_{0.0f, 0.0f};
    float scruffShakeLastReversal_ = -100.0f;
    float scruffDizzyTimer_ = 0.0f;
    bool scruffStartedHoldingPen = false;
    Pt scruffPenStartNib{60.0f, 261.0f};
    float scruffPenStartAngle = -2.45f;
    float fastMouseDuration_ = 0.0f;
    float dizzyTimer_ = 0.0f;
    float fastTypeAccum_ = 0.0f;
    float angerBurstTimer_ = 0.0f;
    float angerCooldown_ = 0.0f;
    Spring2D mouseOffset{{0.0f, 0.0f}};
    Spring1D mousePressLeft{0.0f};
    Spring1D mousePressRight{0.0f};
    Spring1D mousePressMiddle{0.0f};

    static constexpr float StylusBarrelGripDistance = 18.15f;
    static constexpr float StylusBaseAngle = -2.45f;

    float stylusAngle() const {
        return StylusBaseAngle + tabletPenTilt.value;
    }

    Pt stylusPawGrip() const {
        Pt nib = tabletNib.point();
        float ang = stylusAngle();
        return {
            nib.x + std::cos(ang) * StylusBarrelGripDistance,
            nib.y + std::sin(ang) * StylusBarrelGripDistance
        };
    }

    static Pt tabletQuadPoint(float u, float v) {
        constexpr Pt tl = { 18.0f, 235.0f }, tr = { 94.0f, 240.0f };
        constexpr Pt bl = { 13.0f, 284.0f }, br = { 91.0f, 289.0f };
        float topX = tl.x + (tr.x - tl.x) * u, topY = tl.y + (tr.y - tl.y) * u;
        float botX = bl.x + (br.x - bl.x) * u, botY = bl.y + (br.y - bl.y) * u;
        return { topX + (botX - topX) * v, topY + (botY - topY) * v };
    }

    struct TabletStrokePoint { Pt point; float age = 0.0f; };
    bool isTabletActive = false;
    Spring2D tabletNib{{60.0f, 261.0f}};
    Spring1D tabletPenPress{0.0f};
    Spring1D tabletPenTilt{0.0f};
    std::vector<TabletStrokePoint> tabletTrail;

    bool leftPawOnMouse = false;
    bool leftPawTyping = false;
    bool rightPawTyping = false;

    std::unordered_map<PhysicalKey, float> keyGlow;
    std::vector<FloatingKeycap> floatingKeycaps;
    std::vector<PurrSparkle> sparkles;

    float time = 0.0f;
    float tailPhase = 0.0f;
    float petHeadIntensity = 0.0f;
    float petBodyIntensity = 0.0f;
    int totalPetSessions = 0;
    float sleepiness = 0.0f;
    bool isMusicPlaying = false;
    kuropad::Pose gamepad;
    double lastGamepadActivity = 0;
    bool hadGamepad = false;
    bool gamepadConnected() const { return gamepad.layout > 0; }
    bool holdsGamepad() const {
        return gamepadConnected() && scruffDrag.value <= 0.005f &&
               lieIntensity.value <= 0.22f && sleepiness < 0.45f && dizzyIntensity.value <= 0.10f;
    }
    float musicIntensity = 0.0f;
    float musicPhase = 0.0f;
    float yawnAmount = 0.0f;
    float yawnTimer_ = 0.0f;
    bool isYawning_ = false;
    bool hasYawnedThisIdle_ = false;

    // Video-2 Xiao Douni independent signed slap arm springs (-1 = slammed on key, 0 = ready, +1 = high windup)
    int douniSlapSide = 0;
    float douniSlapTimer = 0.0f;
    double douniLastLeftKeyTime = -10.0;
    double douniLastRightKeyTime = -10.0;
    Spring1D douniLeftRaise{0.0f};
    Spring1D douniRightRaise{0.0f};
    Spring2D douniLeftKeyTarget{{318.0f, 422.0f}};
    Spring2D douniRightKeyTarget{{512.0f, 462.0f}};
    Spring1D douniMouseBlend{0.0f};
    Spring1D douniLoafBlend{0.0f};
    float scruffHoldTime = 0.0f;
    float scruffDropTimer = 0.0f;
    // Disney 12-principles tactile keyboard impact recoil, tilt shudder & keycap spark burst
    Spring1D kbImpactY{0.0f};
    Spring1D kbImpactTilt{0.0f};
    float kbSparkTimer = 0.0f;
    PhysicalKey kbSparkKey = PhysicalKey::None;

    float blinkProgress() const { return blinkProgress_; }
    bool isScruffDragging() const { return isScruffDragging_; }
    float breathingOffset() const { return std::sin(time * 2.1f) * 1.6f; }

    float effectiveEyeClosure() const {
        float petClose = std::max(petHeadIntensity, petBodyIntensity * 0.62f);
        float sleepClose = std::max(sleepiness * 0.92f, yawnAmount * 0.96f);
        return std::min(1.0f, std::max(blinkProgress_, std::max(petClose, sleepClose)));
    }

    bool isHappyClosedEyes() const { return petHeadIntensity > 0.45f; }
    bool isBlissfulSquint() const { return petBodyIntensity > 0.35f && !isHappyClosedEyes(); }

    void triggerKeyDown(PhysicalKey key, const CatSettings& settings,
                        SkinTypingStyle typingStyle = SkinTypingStyle::Standard,
                        const InputEngine* engine = nullptr, const std::string& badgeLabel = {}) {
        (void)engine;
        double now = nowSeconds();
        PhysicalKey vk = visualKeyOf(key);
        keyGlow[vk] = 1.0f;

        Pt pt = KeyboardLayout::canvasPointForKey(vk);
        hasLastTypedPoint_ = true;
        lastTypedPoint_ = pt;

        if (prefersViewerLeftPaw(key)) {
            recentLeftKey_ = vk;
            recentLeftTime_ = now;
            leftPaw.y.velocity -= 180.0f;
        } else {
            recentRightKey_ = vk;
            recentRightTime_ = now;
            rightPaw.y.velocity -= 180.0f;
        }

        if (typingStyle == SkinTypingStyle::Douni) {
            Pt keyPt = KeyboardLayout::v2KeyCellCenter(vk);
            bool useLeft = prefersViewerLeftPaw(vk);
            douniSlapSide = useLeft ? 0 : 1;
            douniSlapTimer = 0.28f;
            douniMouseBlend.target = 0.0f;
            if (douniMouseBlend.value > 0.05f) {
                douniMouseBlend.velocity = std::min(douniMouseBlend.velocity, -14.0f);
            }
            douniLoafBlend.target = 0.0f;
            float angerBoost = 1.0f + std::clamp(angerIntensity.value, 0.0f, 1.0f) * 0.35f;
            if (useLeft) {
                bool chordOther = (now - douniLastRightKeyTime) < 0.035;
                douniLastLeftKeyTime = now;
                douniLeftKeyTarget.setTarget(keyPt);
                // Independent signed spring (-1 = slam on keycap, +1 = flung high):
                // On rapid same-side repeat, visibly pop up (+0.50) then whip down so EVERY keystroke re-slaps cleanly!
                if (douniLeftRaise.value < -0.15f) {
                    douniLeftRaise.value = 0.50f;
                    douniLeftRaise.velocity = -15.5f * angerBoost;
                } else {
                    douniLeftRaise.velocity = -22.0f * angerBoost;
                }
                douniLeftRaise.target = -1.0f;
                if (!chordOther) {
                    douniRightRaise.target = 1.02f;
                    douniRightRaise.velocity = std::max(douniRightRaise.velocity + 6.0f, 17.0f * angerBoost);
                }
                leftPaw.y.velocity += 220.0f;
            } else {
                bool chordOther = (now - douniLastLeftKeyTime) < 0.035;
                douniLastRightKeyTime = now;
                douniRightKeyTarget.setTarget(keyPt);
                if (douniRightRaise.value < -0.15f) {
                    douniRightRaise.value = 0.50f;
                    douniRightRaise.velocity = -15.5f * angerBoost;
                } else {
                    douniRightRaise.velocity = -22.0f * angerBoost;
                }
                douniRightRaise.target = -1.0f;
                if (!chordOther) {
                    douniLeftRaise.target = 1.02f;
                    douniLeftRaise.velocity = std::max(douniLeftRaise.velocity + 6.0f, 17.0f * angerBoost);
                }
                rightPaw.y.velocity += 220.0f;
            }
            // Disney Squash & Stretch + Impact Recoil + Secondary Action on keyboard, cord & ears!
            kbImpactY.velocity += 24.0f * angerBoost;
            kbImpactTilt.velocity += (useLeft ? -10.5f : 10.5f) * angerBoost;
            kbSparkTimer = 0.14f;
            kbSparkKey = vk;
            bodySquash.velocity -= 2.2f;
            headOffsetY.velocity += 44.0f;
            earTwitch.velocity += (useLeft ? -6.5f : 6.5f);
            headTilt.velocity += (useLeft ? -2.8f : 2.8f);
            pupilScale.target = 1.24f;
        } else {
            bodySquash.velocity -= 1.3f;
            earTwitch.velocity += (prefersViewerLeftPaw(key) ? -3.8f : 3.8f);
            headTilt.velocity += (prefersViewerLeftPaw(key) ? -1.4f : 1.4f);
            pupilScale.target = 1.16f;
        }
        sleepiness = 0.0f;

        if (settings.showKeyBadges) {
            spawnFloatingKeycap(badgeLabel.empty() ? keyBadgeLabel(key) : badgeLabel, pt, now);
        }
    }

    void triggerMouseClick(int button, bool isDown, const CatSettings& settings,
                           SkinRenderStyle renderStyle = SkinRenderStyle::Standard) {
        sleepiness = 0.0f;
        if (isDown) {
            double now = nowSeconds();
            if (renderStyle == SkinRenderStyle::Douni || renderStyle == SkinRenderStyle::Beagle) {
                douniSlapTimer = 0.0f;
                douniLeftRaise.target = 0.0f;
                douniRightRaise.target = 0.0f;
                douniLoafBlend.target = 0.0f;
                douniMouseBlend.target = 1.0f;
            }
            if (button == 0) {
                mousePressLeft.value = std::max(mousePressLeft.value, 0.35f);
                mousePressLeft.target = 1.0f;
                leftPaw.y.velocity += 130.0f;
            } else if (button == 1) {
                mousePressRight.value = std::max(mousePressRight.value, 0.35f);
                mousePressRight.target = 1.0f;
                leftPaw.y.velocity += 110.0f;
            } else {
                mousePressMiddle.value = std::max(mousePressMiddle.value, 0.35f);
                mousePressMiddle.target = 1.0f;
                leftPaw.y.velocity += 115.0f;
            }
            pupilScale.target = 1.12f;
            earTwitch.velocity -= 2.2f;
            if (settings.showMouseBadges) {
                std::string lbl = (button == 0) ? kuro_i18n::pick(settings.language, "左键", "LMB", "ЛКМ")
                                : (button == 1) ? kuro_i18n::pick(settings.language, "右键", "RMB", "ПКМ")
                                                : kuro_i18n::pick(settings.language, "中键", "MMB", "СКМ");
                Pt pt = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y - 6.0f };
                spawnFloatingKeycap(lbl, pt, now);
            }
        } else {
            if (button == 0) mousePressLeft.target = 0.0f;
            else if (button == 1) mousePressRight.target = 0.0f;
            else mousePressMiddle.target = 0.0f;
        }
    }

    void setDragging(bool dragging, float dragDx = 0.0f, float dragDy = 0.0f) {
        bool wasDragging = isScruffDragging_;
        isScruffDragging_ = dragging;
        if (dragging) {
            if (!wasDragging) {
                scruffHoldTime = 0.0f;
                scruffDropTimer = 0.0f;
                scruffDragAccumX_ = 0.0f;
                scruffDragAccumY_ = 0.0f;
                scruffShakeDuration = 0.0f;
                scruffShakeDir_ = { 0.0f, 0.0f };
                scruffShakeLastReversal_ = -100.0f;
                scruffStartedHoldingPen = isTabletActive && leftPawOnMouse;
                scruffPenStartNib = tabletNib.point();
                scruffPenStartAngle = stylusAngle();
            }
            scruffDragAccumX_ += dragDx;
            scruffDragAccumY_ += dragDy;
            sleepiness = 0.0f;
            dizzyTimer_ = 0.0f;
            fastMouseDuration_ = 0.0f;
        } else {
            scruffDragDx_ = 0.0f;
            scruffDragDy_ = 0.0f;
            scruffDragAccumX_ = 0.0f;
            scruffDragAccumY_ = 0.0f;
            if (wasDragging) {
                scruffDropTimer = 0.16f;
                // Cute soft squash bounce when set back down (Video 1 drop settle!)
                bodySquash.velocity -= 2.4f;
                headOffsetY.velocity += 78.0f;
            }
        }
    }

    void updateTailHover(const Pt* cp) {
        if (!cp || tailTyping.value >= 0.25f) return;
        float seatX = SeatAnchor.x + bodyShiftX.value;
        float seatY = SeatAnchor.y;
        float hunt = std::clamp(huntIntensity.value, 0.0f, 1.0f);
        float agility = std::clamp(tailAgility.value, 0.0f, 1.0f);
        float wag1 = std::sin(tailPhase) * (8.0f + hunt * 5.5f + agility * 4.0f);
        float wag2 = std::cos(tailPhase * 1.3f) * (6.0f + hunt * 4.5f + agility * 3.5f);
        float huntDrop = hunt * 14.0f;
        Pt flick = tailFlick.point();
        float curl = tailCurl.value;

        Pt root{seatX + 34.0f, seatY - 6.0f};
        Pt c1{seatX + 64.0f + flick.x * 0.25f, seatY + 2.0f + wag1 * 0.35f + huntDrop * 0.4f + flick.y * 0.22f + curl * 0.35f};
        Pt c2{seatX + 66.0f + wag2 * 0.4f + flick.x * 0.65f - curl * 0.45f, seatY - 26.0f + wag1 * 0.7f + huntDrop + flick.y * 0.60f - curl * 0.55f};
        Pt tip{seatX + 91.0f + wag2 * 0.5f + flick.x, seatY - 30.0f + wag1 * 0.85f + huntDrop + flick.y};

        float bestDist = 1e9f;
        Pt bestPt = tip;
        for (float t : {0.35f, 0.58f, 0.80f, 1.0f}) {
            float u = 1.0f - t;
            Pt pt{
                u*u*u*root.x + 3*u*u*t*c1.x + 3*u*t*t*c2.x + t*t*t*tip.x,
                u*u*u*root.y + 3*u*u*t*c1.y + 3*u*t*t*c2.y + t*t*t*tip.y
            };
            float d = std::hypot(pt.x - cp->x, pt.y - cp->y);
            if (d < bestDist) {
                bestDist = d;
                bestPt = pt;
            }
        }

        if (bestDist < 24.0f) {
            float ax = bestPt.x - cp->x;
            float ay = bestPt.y - cp->y;
            float len = std::hypot(ax, ay);
            if (len < 1.0f) { ax = 0.35f; ay = -0.94f; }
            else { ax /= len; ay /= len; }
            float tx = std::clamp(ax * 32.0f + (ax >= 0.0f ? 6.0f : -4.0f), -24.0f, 36.0f);
            float ty = std::clamp(ay * 40.0f + (ay < 0.0f ? -8.0f : 6.0f), -44.0f, 38.0f);
            tailFlick.setTarget({tx, ty});
            tailCurl.target = (ay >= 0.0f) ? -18.0f : 20.0f;
            if (tailFlickCooldown <= 0.0f) {
                tailFlick.x.velocity += ax * 240.0f;
                tailFlick.y.velocity += ay * 280.0f;
                tailCurl.velocity += (ay >= 0.0f) ? -150.0f : 170.0f;
                earTwitch.velocity += 1.4f;
                tailFlickCooldown = 0.16f;
            }
            tailFlickHold = 0.30f;
            tailAgility.target = 1.0f;
            sleepiness = std::max(0.0f, sleepiness - 0.15f);
        }
    }

    void registerPetStroke(Pt canvasPoint, float delta, bool isHead, const CatSettings& settings) {
        if (!settings.petInteraction) return;
        double now = nowSeconds();
        lastPetTime_ = now;
        sleepiness = 0.0f;

        float energy = std::min(delta / 26.0f, 0.35f);
        if (isHead) {
            petHeadIntensity = std::min(1.0f, petHeadIntensity + energy + 0.08f);
            petBodyIntensity = std::max(petBodyIntensity, petHeadIntensity * 0.6f);
        } else {
            petBodyIntensity = std::min(1.0f, petBodyIntensity + energy + 0.07f);
        }

        petStrokeAccum_ += delta;
        if (!isCurrentlyPetting_ && petStrokeAccum_ > 45.0f) {
            isCurrentlyPetting_ = true;
            totalPetSessions++;
        }

        float dx = (canvasPoint.x - SeatAnchor.x) / 60.0f;
        headTilt.target = std::clamp(dx * 0.16f, -0.18f, 0.18f);
        headOffsetY.velocity += 18.0f;
    }

    void step(float rawDt, float winX, float winY, float winW, const InputEngine& engine, const CatSettings& settings,
              SkinTypingStyle typingStyle = SkinTypingStyle::Standard,
              SkinRenderStyle renderStyle = SkinRenderStyle::Standard,
              bool isClassicBuiltIn = false) {
        float dt = std::min(rawDt, 1.0f / 25.0f);
        time += dt;

        double now = nowSeconds();
        const auto& activeKeys = engine.activeKeys;
        const auto& orderedKeys = engine.pressedOrder;

        if (now - lastPetTime_ > 0.28) {
            petHeadIntensity = std::max(0.0f, petHeadIntensity - dt * 1.4f);
            petBodyIntensity = std::max(0.0f, petBodyIntensity - dt * 1.2f);
            if (petHeadIntensity < 0.05f && petBodyIntensity < 0.05f) {
                isCurrentlyPetting_ = false;
                petStrokeAccum_ = 0.0f;
            }
        } else if (petHeadIntensity > 0.55f || petBodyIntensity > 0.55f) {
            petSparkleCooldown_ -= dt;
            if (petSparkleCooldown_ <= 0.0f) {
                petSparkleCooldown_ = 0.42f;
                sparkles.push_back({
                    { SeatAnchor.x + randRange(-44.0f, 44.0f), 88.0f + randRange(-14.0f, 18.0f) },
                    { randRange(-10.0f, 10.0f), -24.0f },
                    0.0f, 0.9f, false
                });
            }
        }

        if (gamepadConnected() && (!hadGamepad || gamepad.keys || std::abs(gamepad.x)+std::abs(gamepad.y) > 0.04f)) {
            lastGamepadActivity = now;
        }
        hadGamepad = gamepadConnected();
        double lastAny = std::max({engine.lastKeyActivityTime,engine.lastMouseMoveTime,lastPetTime_,lastGamepadActivity});
        double idleSec = !settings.alwaysHunt && lastAny > 0.0 ? (now - lastAny) : 0.0;
        if (activeKeys.empty() && idleSec > 42.0 && !isYawning_ && !hasYawnedThisIdle_) {
            isYawning_ = true;
            hasYawnedThisIdle_ = true;
            yawnTimer_ = 0.0f;
        }
        if (!activeKeys.empty() || idleSec < 5.0) {
            isYawning_ = false;
            hasYawnedThisIdle_ = false;
            yawnAmount = std::max(0.0f, yawnAmount - dt * 6.0f);
        } else if (isYawning_) {
            yawnTimer_ += dt;
            if (yawnTimer_ < 0.65f) {
                float u = yawnTimer_ / 0.65f;
                yawnAmount = u * u * (3.0f - 2.0f * u);
            } else if (yawnTimer_ < 1.55f) {
                yawnAmount = 1.0f;
            } else if (yawnTimer_ < 2.35f) {
                float u = (2.35f - yawnTimer_) / 0.80f;
                yawnAmount = u * u * (3.0f - 2.0f * u);
            } else {
                yawnAmount = 0.0f;
                isYawning_ = false;
            }
        } else {
            yawnAmount = std::max(0.0f, yawnAmount - dt * 4.0f);
        }
        if (activeKeys.empty() && idleSec > 45.0) {
            float targetSleep = std::min(1.0f, (float)((idleSec - 45.0) / 35.0));
            sleepiness += (targetSleep - sleepiness) * dt * 1.5f;
            if (sleepiness > 0.8f) {
                sleepZCooldown_ -= dt;
                if (sleepZCooldown_ <= 0.0f) {
                    sleepZCooldown_ = 2.6f;
                    sparkles.push_back({ { SeatAnchor.x + 42.0f, 100.0f }, { 12.0f, -18.0f }, 0.0f, 1.1f, true });
                }
            }
        } else {
            sleepiness = std::max(0.0f, sleepiness - dt * 5.0f);
        }

        // Fast Mouse Movement -> Hunting Mode (big round boba pupils + low crouch!)
        // Sustained > 10s of rapid mouse shaking -> Dizzy spiral eyes & slump beside keyboard!
        float mouseSpeed = std::hypot(engine.mouseVelocity.x, engine.mouseVelocity.y);
        if (settings.alwaysHunt) {
            huntIntensity.target = 1.0f;
            fastMouseDuration_ = 0.0f;
            dizzyTimer_ = 0.0f;
        } else if (!isScruffDragging_ && dizzyTimer_ <= 0.0f && mouseSpeed > 1500.0f && petHeadIntensity < 0.25f && petBodyIntensity < 0.25f) {
            float boost = std::min(1.0f, (mouseSpeed - 1500.0f) / 1800.0f);
            huntIntensity.target = std::min(1.0f, huntIntensity.target + (0.40f + boost * 1.25f) * dt);
            sleepiness = 0.0f;
        } else {
            huntIntensity.target = std::max(0.0f, huntIntensity.target - dt * 1.15f);
        }
        huntIntensity.step(dt, 85.0f, 16.0f);
        float hunt = std::clamp(huntIntensity.value, 0.0f, 1.0f);

        if (!settings.alwaysHunt && !isScruffDragging_ && dizzyTimer_ <= 0.0f && hunt > 0.42f) {
            fastMouseDuration_ += dt;
            if (fastMouseDuration_ >= 10.0f) {
                dizzyTimer_ = 6.0f;
                fastMouseDuration_ = 0.0f;
                huntIntensity.target = 0.0f;
                sleepiness = 0.0f;
            }
        } else if (dizzyTimer_ <= 0.0f) {
            fastMouseDuration_ = std::max(0.0f, fastMouseDuration_ - dt * 1.5f);
        }
        if (dizzyTimer_ > 0.0f) {
            dizzyTimer_ = std::max(0.0f, dizzyTimer_ - dt);
            dizzyIntensity.target = 1.0f;
            dizzyPhase += dt * 7.5f;
        } else if (fastMouseDuration_ > 6.8f) {
            // Stage 2 (6.8s -> 10.0s): Pre-dizzy warning — stars appear first, then spiral eyes & upright wobble!
            float pre = std::min(1.0f, (fastMouseDuration_ - 6.8f) / 3.2f);
            dizzyIntensity.target = pre * 0.48f;
            dizzyPhase += dt * 7.5f;
        } else {
            dizzyIntensity.target = 0.0f;
        }
        dizzyIntensity.step(dt, 75.0f, 14.0f);
        float dizzy = std::clamp(dizzyIntensity.value, 0.0f, 1.0f);

        if (!settings.enableDragAnimation && isScruffDragging_) {
            isScruffDragging_ = false;
        }
        if (isScruffDragging_) {
            scruffHoldTime += dt;
            scruffDropTimer = 0.0f;
            float frameScale = (1.0f / 60.0f) / std::max(dt, 1.0f / 120.0f);
            float instDx = scruffDragAccumX_ * frameScale;
            float instDy = scruffDragAccumY_ * frameScale;
            scruffDragAccumX_ = 0.0f;
            scruffDragAccumY_ = 0.0f;
            scruffDragDx_ = scruffDragDx_ * 0.52f + instDx * 0.85f;
            scruffDragDy_ = scruffDragDy_ * 0.52f + instDy * 0.85f;

            float shakeSpeed = std::hypot(instDx, instDy);
            if (shakeSpeed > 9.0f) {
                float dirDot = instDx * scruffShakeDir_.x + instDy * scruffShakeDir_.y;
                if ((scruffShakeDir_.x != 0.0f || scruffShakeDir_.y != 0.0f) && dirDot < -16.0f) {
                    scruffShakeLastReversal_ = time;
                    scruffShakeDir_ = { instDx, instDy };
                } else if (scruffShakeDir_.x == 0.0f && scruffShakeDir_.y == 0.0f) {
                    scruffShakeDir_ = { instDx, instDy };
                }
            }
            if (shakeSpeed > 7.5f && (time - scruffShakeLastReversal_) <= 0.48f) {
                scruffShakeDuration += dt;
                if (scruffShakeDuration >= 1.2f) {
                    scruffDizzyTimer_ = 2.5f;
                    scruffShakeDuration = 0.0f;
                }
            } else {
                scruffShakeDuration = std::max(0.0f, scruffShakeDuration - dt * 1.4f);
            }
        } else {
            scruffDropTimer = std::max(0.0f, scruffDropTimer - dt);
            if (scruffDrag.value < 0.02f) scruffHoldTime = 0.0f;
            if (scruffDrag.value < 0.005f) scruffStartedHoldingPen = false;
            scruffDragDx_ *= 0.80f;
            scruffDragDy_ *= 0.80f;
            scruffShakeDuration = 0.0f;
        }
        if (scruffDizzyTimer_ > 0.0f) {
            scruffDizzyTimer_ = std::max(0.0f, scruffDizzyTimer_ - dt);
            scruffDizzyIntensity.target = 1.0f;
            if (dizzyTimer_ <= 0.0f && fastMouseDuration_ <= 6.8f) dizzyPhase += dt * 7.5f;
        } else {
            scruffDizzyIntensity.target = 0.0f;
        }
        scruffDizzyIntensity.step(dt, 90.0f, 15.0f);
        scruffDrag.target = isScruffDragging_ ? 1.0f : 0.0f;
        scruffSwing.target = isScruffDragging_ ? 0.92f * std::tanh(scruffDragDx_ / 18.0f) : 0.0f;
        scruffSwingY.target = isScruffDragging_ ? 0.78f * std::tanh(-scruffDragDy_ / 18.0f) : 0.0f;
        scruffTailSwing.target = isScruffDragging_ ? 1.22f * std::tanh(scruffDragDx_ / 16.0f) : 0.0f;
        scruffDrag.step(dt, 190.0f, 17.0f);
        scruffSwing.step(dt, 92.0f, 7.4f);
        scruffSwingY.step(dt, 108.0f, 8.4f);
        scruffTailSwing.step(dt, 58.0f, 5.2f);
        float scruff = std::clamp(scruffDrag.value, 0.0f, 1.0f);

        lieIntensity.target = (!isScruffDragging_ && dizzyTimer_ <= 0.0f && sleepiness > 0.65f)
            ? std::min(1.0f, (sleepiness - 0.65f) / 0.30f) : 0.0f;
        lieIntensity.step(dt, 55.0f, 14.0f);
        float lie = std::clamp(lieIntensity.value, 0.0f, 1.0f);
        float classicSleepBlend = isClassicBuiltIn ? lie * lie * (3.0f - 2.0f * lie) : 0.0f;

        // Low-frequency episodic anger: ~3.2s of brisk typing (>= 260 KPM) triggers a brief ~4.2s grumpy burst,
        // followed by a ~28s cooldown so fast typists get occasional cute anger without staying angry non-stop!
        float kpmVal = (float)engine.currentKPM();
        if (!settings.enableAnger || isScruffDragging_ || dizzyTimer_ > 0.0f) {
            fastTypeAccum_ = 0.0f;
            angerBurstTimer_ = 0.0f;
            angerCooldown_ = std::max(0.0f, angerCooldown_ - dt);
            angerIntensity.target = 0.0f;
        } else if (angerBurstTimer_ > 0.0f) {
            float sootheMul = (petHeadIntensity > 0.25f || petBodyIntensity > 0.25f || kpmVal < 80.0f) ? 2.6f : 1.0f;
            angerBurstTimer_ = std::max(0.0f, angerBurstTimer_ - dt * sootheMul);
            angerIntensity.target = std::min(1.0f, angerBurstTimer_ / 0.7f);
        } else {
            if (angerCooldown_ > 0.0f) {
                angerCooldown_ = std::max(0.0f, angerCooldown_ - dt);
                fastTypeAccum_ = std::max(0.0f, fastTypeAccum_ - dt * 1.2f);
            } else if (kpmVal >= 260.0f) {
                float speedFactor = std::min(1.8f, 0.75f + (kpmVal - 260.0f) / 220.0f);
                fastTypeAccum_ += dt * speedFactor;
                if (fastTypeAccum_ >= 3.2f) {
                    angerBurstTimer_ = 4.2f;
                    angerCooldown_ = 28.0f + (float)(((int)(time * 13.0f)) % 9) - 4.0f;
                    fastTypeAccum_ = 0.0f;
                }
            } else {
                fastTypeAccum_ = std::max(0.0f, fastTypeAccum_ - dt * 0.9f);
            }
            angerIntensity.target = 0.0f;
        }
        angerIntensity.step(dt, 70.0f, 14.0f);
        float anger = std::clamp(angerIntensity.value, 0.0f, 1.0f);

        constexpr double tapHoldWindow = 0.14;
        bool mouseRecent = (now - engine.lastMouseMoveTime < 2.2) || engine.leftMouseDown || engine.rightMouseDown || engine.otherMouseDown;
        bool mouseActivelyUsed = (now - engine.lastMouseMoveTime < 0.75) || engine.leftMouseDown || engine.rightMouseDown || engine.otherMouseDown;

        std::vector<PhysicalKey> leftCands, rightCands;
        for (PhysicalKey k : orderedKeys) {
            if (prefersViewerLeftPaw(k)) leftCands.push_back(k);
            else rightCands.push_back(k);
        }

        PhysicalKey leftKey = leftCands.empty() ? PhysicalKey::None : leftCands.back();
        PhysicalKey rightKey = rightCands.empty() ? PhysicalKey::None : rightCands.back();
        PhysicalKey footKey = PhysicalKey::None;

        if (leftKey == PhysicalKey::None && rightCands.size() >= 2 && !mouseActivelyUsed) {
            auto sorted = rightCands;
            std::sort(sorted.begin(), sorted.end(), [](PhysicalKey a, PhysicalKey b) {
                return KeyboardLayout::canvasPointForKey(a).x < KeyboardLayout::canvasPointForKey(b).x;
            });
            leftKey = sorted.front();
            rightKey = sorted.back();
        } else if (rightKey == PhysicalKey::None && leftCands.size() >= 2) {
            auto sorted = leftCands;
            std::sort(sorted.begin(), sorted.end(), [](PhysicalKey a, PhysicalKey b) {
                return KeyboardLayout::canvasPointForKey(a).x < KeyboardLayout::canvasPointForKey(b).x;
            });
            leftKey = sorted.front();
            rightKey = sorted.back();
        }

        if (settings.footEasterEgg) {
            if (orderedKeys.size() >= 3) {
                for (PhysicalKey k : orderedKeys) {
                    if (k != leftKey && k != rightKey) { footKey = k; break; }
                }
            } else if (mouseActivelyUsed && leftKey == PhysicalKey::None && rightCands.size() >= 2) {
                for (PhysicalKey k : rightCands) {
                    if (k != rightKey) { footKey = k; break; }
                }
            }
        }

        if (recentLeftKey_ != PhysicalKey::None && now - recentLeftTime_ >= tapHoldWindow) {
            recentLeftKey_ = PhysicalKey::None;
        }
        if (recentRightKey_ != PhysicalKey::None && now - recentRightTime_ >= tapHoldWindow) {
            recentRightKey_ = PhysicalKey::None;
        }
        if (leftKey == PhysicalKey::None && recentLeftKey_ != PhysicalKey::None) {
            leftKey = recentLeftKey_;
        }
        if (rightKey == PhysicalKey::None && recentRightKey_ != PhysicalKey::None) {
            rightKey = recentRightKey_;
        }

        bool hasRot = std::fabs(settings.rotationDeg) > 0.05f;
        float rotRad = hasRot ? (settings.rotationDeg * 3.14159265f / 180.0f) : 0.0f;
        float flipSign = settings.flipHorizontal ? -1.0f : 1.0f;
        float rotVelDx = hasRot ? (engine.mouseVelocity.x * std::cos(-rotRad) - engine.mouseVelocity.y * std::sin(-rotRad)) : engine.mouseVelocity.x;
        float rotVelDy = hasRot ? (engine.mouseVelocity.x * std::sin(-rotRad) + engine.mouseVelocity.y * std::cos(-rotRad)) : engine.mouseVelocity.y;
        mouseOffset.setTarget({
            std::clamp(rotVelDx * 0.0045f * flipSign, -5.5f, 5.5f),
            std::clamp(rotVelDy * 0.0045f, -4.5f, 4.5f)
        });
        mouseOffset.step(dt, 120.0f, 16.0f);
        mousePressLeft.step(dt, 400.0f, 24.0f);
        mousePressRight.step(dt, 400.0f, 24.0f);
        mousePressMiddle.step(dt, 400.0f, 24.0f);

        Pt liveMouse = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y };

        isTabletActive = (settings.tabletMode == 1) || (settings.tabletMode == 0 && engine.isTabletConnected());
        if (isTabletActive) {
            static float scrW = 1920.0f, scrH = 1080.0f;
            static bool scrInit = false;
            if (!scrInit) {
                scrInit = true;
                if (Display* d = XOpenDisplay(nullptr)) {
                    int s = DefaultScreen(d);
                    scrW = std::max(1.0f, (float)DisplayWidth(d, s));
                    scrH = std::max(1.0f, (float)DisplayHeight(d, s));
                    XCloseDisplay(d);
                }
            }
            float nx = std::clamp(engine.lastCursorPos.x / scrW, 0.0f, 1.0f);
            float mappedNx = settings.flipHorizontal ? (1.0f - nx) : nx;
            float ny = std::clamp(engine.lastCursorPos.y / scrH, 0.0f, 1.0f);
            tabletNib.setTarget(tabletQuadPoint(0.25f + mappedNx * 0.64f, 0.16f + ny * 0.68f));
            tabletNib.step(dt, 240.0f, 20.0f);
            tabletPenPress.target = engine.leftMouseDown ? 0.88f : 0.0f;
            tabletPenPress.step(dt, 360.0f, 22.0f);
            tabletPenTilt.target = std::clamp(engine.mouseVelocity.x * 0.00018f * flipSign, -0.22f, 0.22f);
            tabletPenTilt.step(dt, 120.0f, 14.0f);
        } else {
            tabletPenPress.target = 0.0f;
            tabletPenPress.step(dt, 300.0f, 22.0f);
        }
        for (int i = (int)tabletTrail.size() - 1; i >= 0; --i) {
            tabletTrail[i].age += dt;
            if (tabletTrail[i].age >= 0.72f) tabletTrail.erase(tabletTrail.begin() + i);
        }

        bool isDouniTyping = (typingStyle == SkinTypingStyle::Douni);
        bool isDouniSkin = (renderStyle == SkinRenderStyle::Douni);
        bool isBeagleSkin = (renderStyle == SkinRenderStyle::Beagle);
        if (isDouniTyping) {
            douniSlapTimer = std::max(0.0f, douniSlapTimer - dt);
            bool leftHeldNow = false;
            bool rightHeldNow = false;
            for (PhysicalKey k : activeKeys) {
                if (prefersViewerLeftPaw(k)) leftHeldNow = true;
                else rightHeldNow = true;
            }
            if (douniSlapTimer <= 0.08f) {
                if (!leftHeldNow) {
                    douniLeftRaise.target = 0.0f;
                } else if (douniLeftRaise.target > 0.2f) {
                    douniLeftRaise.target = -0.85f;
                }
                if (!rightHeldNow) {
                    douniRightRaise.target = 0.0f;
                } else if (douniRightRaise.target > 0.2f) {
                    douniRightRaise.target = -0.85f;
                }
            }
            douniLeftRaise.step(dt, 680.0f, 25.0f);
            douniRightRaise.step(dt, 680.0f, 25.0f);
            douniLeftKeyTarget.step(dt, 820.0f, 28.0f);
            douniRightKeyTarget.step(dt, 820.0f, 28.0f);
            kbImpactY.target = 0.0f;
            kbImpactTilt.target = 0.0f;
            kbImpactY.step(dt, 560.0f, 16.0f);
            kbImpactTilt.step(dt, 500.0f, 14.0f);
            kbSparkTimer = std::max(0.0f, kbSparkTimer - dt);
        } else {
            douniSlapTimer = 0.0f;
            douniLeftRaise.target = 0.0f;
            douniRightRaise.target = 0.0f;
            kbImpactY.value = 0.0f; kbImpactTilt.value = 0.0f; kbSparkTimer = 0.0f;
        }
        if (isDouniSkin || isBeagleSkin) {
            bool wantsLoaf = isBeagleSkin
                ? (!isScruffDragging_ && scruff < 0.08f && (lie > 0.45f || sleepiness > 0.48f))
                : (!isScruffDragging_ && scruff < 0.08f && dizzy < 0.15f && hunt < 0.22f
                    && (petHeadIntensity > 0.30f || isCurrentlyPetting_ || petBodyIntensity > 0.35f || sleepiness > 0.48f));
            douniLoafBlend.target = (!isBeagleSkin && wantsLoaf) ? 1.0f : 0.0f;
            douniLoafBlend.step(dt, 52.0f, 13.5f);
            bool typingNow = (douniSlapTimer > 0.04f || !activeKeys.empty());
            bool tabletUsed = isTabletActive && (engine.leftMouseDown || mouseActivelyUsed);
            bool wantsMouse = !isScruffDragging_ && !wantsLoaf && !typingNow && (mouseActivelyUsed || tabletUsed);
            douniMouseBlend.target = wantsMouse ? 1.0f : 0.0f;
            douniMouseBlend.step(dt, wantsMouse ? 280.0f : 460.0f, wantsMouse ? 22.0f : 28.0f);
            // Keep tablet ink trail alive for Xiao Douni when drawing on the hand-drawn comic tablet!
            if (isTabletActive && wantsMouse && engine.leftMouseDown) {
                Pt nib = tabletNib.point();
                if (tabletTrail.empty() || std::hypot(nib.x - tabletTrail.back().point.x, nib.y - tabletTrail.back().point.y) >= 1.8f) {
                    tabletTrail.push_back({ nib, 0.0f });
                    if (tabletTrail.size() > 28) tabletTrail.erase(tabletTrail.begin());
                }
            }
        } else {
            douniLoafBlend.value = 0.0f; douniLoafBlend.target = 0.0f;
            douniMouseBlend.value = 0.0f; douniMouseBlend.target = 0.0f;
        }
        bool douniActive = isDouniTyping && (douniSlapTimer > 0.01f || !activeKeys.empty()) && scruff <= 0.25f && dizzy <= 0.35f && lie <= 0.45f;

        if (scruff > 0.24f) {
            float scruffS = scruff * scruff * (3.0f - 2.0f * scruff);
            float liftSeatY = SeatAnchor.y - scruffS * 44.0f;
            float swayL = scruffSwing.value * 24.0f + std::sin(time * 7.6f) * 3.0f;
            float bobL = std::cos(time * 7.6f) * 2.2f;
            float swayR = scruffSwing.value * 24.0f + std::sin(time * 7.6f + 2.1f) * 3.0f;
            float bobR = std::cos(time * 7.6f + 2.1f) * 2.2f;
            leftPaw.setTarget({ SeatAnchor.x + bodyShiftX.value - 20.0f + swayL, liftSeatY + 24.0f + bobL });
            rightPaw.setTarget({ SeatAnchor.x + bodyShiftX.value + 16.0f + swayR, liftSeatY + 24.0f + bobR });
            hindFoot.setTarget(HindFootRest);
            hindFootActive.target = 0.0f;
            leftPawTyping = true;
            rightPawTyping = true;
            leftPawOnMouse = false;
        } else if (dizzy > 0.35f) {
            leftPaw.setTarget(LeftPawRest);
            rightPaw.setTarget(RightPawRest);
            hindFoot.setTarget(HindFootRest);
            hindFootActive.target = 0.0f;
            leftPawTyping = false;
            rightPawTyping = false;
            leftPawOnMouse = false;
        } else if (lie > 0.45f) {
            leftPaw.setTarget(LeftPawRest);
            rightPaw.setTarget(RightPawRest);
            hindFoot.setTarget(HindFootRest);
            hindFootActive.target = 0.0f;
            leftPawTyping = false;
            rightPawTyping = false;
            leftPawOnMouse = false;
        } else if (douniActive) {
            float sx = SeatAnchor.x + bodyShiftX.value;
            float lRaise = std::clamp(douniLeftRaise.value, 0.0f, 1.18f);
            Pt lDown = (leftKey != PhysicalKey::None) ? KeyboardLayout::canvasPointForKey(leftKey) : Pt{ sx - 44.0f, 246.0f };
            Pt lHigh = { sx - 84.0f, 156.0f }; // High windup beside left cheek (Video 2!)
            leftPaw.setTarget({ lDown.x + (lHigh.x - lDown.x) * lRaise, lDown.y + (lHigh.y - lDown.y) * lRaise });
            leftPawTyping = true;
            leftPawOnMouse = false;

            float rRaise = std::clamp(douniRightRaise.value, 0.0f, 1.18f);
            Pt rDown = (rightKey != PhysicalKey::None) ? KeyboardLayout::canvasPointForKey(rightKey) : Pt{ sx + 22.0f, 246.0f };
            Pt rHigh = { sx - 8.0f, 158.0f }; // High windup curled right across the cheek/face (Video 2!)
            rightPaw.setTarget({ rDown.x + (rHigh.x - rDown.x) * rRaise, rDown.y + (rHigh.y - rDown.y) * rRaise });
            rightPawTyping = true;

            if (footKey != PhysicalKey::None) {
                hindFoot.setTarget(KeyboardLayout::canvasPointForKey(footKey));
                hindFootActive.target = 1.0f;
            } else {
                hindFoot.setTarget(HindFootRest);
                hindFootActive.target = 0.0f;
            }
        } else {
            if (leftKey != PhysicalKey::None) {
                leftPaw.setTarget(KeyboardLayout::canvasPointForKey(leftKey));
                leftPawTyping = true;
                leftPawOnMouse = false;
            } else if (mouseRecent && sleepiness < 0.3f) {
                if (isTabletActive) {
                    Pt nib = tabletNib.point();
                    leftPaw.setTarget(stylusPawGrip());
                    if (engine.leftMouseDown) {
                        if (tabletTrail.empty() || std::hypot(nib.x - tabletTrail.back().point.x, nib.y - tabletTrail.back().point.y) >= 1.8f) {
                            tabletTrail.push_back({ nib, 0.0f });
                            if (tabletTrail.size() > 28) tabletTrail.erase(tabletTrail.begin());
                        }
                    }
                } else {
                    leftPaw.setTarget({ liveMouse.x + 2.0f, liveMouse.y - 3.0f });
                }
                leftPawTyping = false;
                leftPawOnMouse = true;
            } else {
                leftPaw.setTarget(LeftPawRest);
                leftPawTyping = false;
                leftPawOnMouse = false;
            }

            if (rightKey != PhysicalKey::None) {
                rightPaw.setTarget(KeyboardLayout::canvasPointForKey(rightKey));
                rightPawTyping = true;
            } else {
                rightPaw.setTarget(RightPawRest);
                rightPawTyping = false;
            }

            if (footKey != PhysicalKey::None) {
                hindFoot.setTarget(KeyboardLayout::canvasPointForKey(footKey));
                hindFootActive.target = 1.0f;
            } else {
                hindFoot.setTarget(HindFootRest);
                hindFootActive.target = 0.0f;
            }
        }

        // Count held physical keys, never key-repeat events or mouse buttons.
        bool tailOnlyTrigger = !settings.footEasterEgg && (orderedKeys.size() >= 3 || (mouseActivelyUsed && leftKey == PhysicalKey::None && orderedKeys.size() >= 2 && rightKey != PhysicalKey::None));
        bool tailActiveNow = settings.tailEasterEgg && (activeKeys.size() >= 4 || tailOnlyTrigger);
        tailTyping.target = tailActiveNow ? 1.0f : 0.0f;
        tailTyping.step(dt, 180.0f, 24.0f);
        // Marquee chase across the keyboard deck: a steady sweep that speeds up while
        // several keys are held, so a chord visibly "fan out" the light.
        if (settings.showsKeyboardMarquee()) {
            marqueeBoost.target = std::clamp(((float)activeKeys.size() - 2.0f) / 5.0f, 0.0f, 1.0f);
            marqueeBoost.step(dt, 90.0f, 20.0f);
            marqueePhase = std::fmod(marqueePhase + dt * (0.42f + 0.40f * marqueeBoost.value), 1.0f);
        }
        PhysicalKey tailKey = PhysicalKey::None;
        if (tailTyping.target > 0.0f) {
            for (PhysicalKey k : orderedKeys) {
                if (k != leftKey && k != rightKey && k != footKey) { tailKey = k; break; }
            }
        }
        Pt tip = tailKey != PhysicalKey::None ? KeyboardLayout::canvasPointForKey(tailKey) : Pt{275.0f, 196.0f};
        tip.y -= tailTyping.target * (1.0f + std::sin(time * 18.0f)) * 3.0f;
        tailTip.setTarget(tip);
        tailTip.step(dt, 280.0f, 26.0f);

        tailFlickHold = std::max(0.0f, tailFlickHold - dt);
        tailFlickCooldown = std::max(0.0f, tailFlickCooldown - dt);
        if (tailFlickHold <= 0.0f) {
            tailFlick.setTarget({0.0f, 0.0f});
            tailCurl.target = 0.0f;
            tailAgility.target = 0.0f;
        }
        tailFlick.step(dt, 150.0f, 12.0f);
        tailCurl.step(dt, 135.0f, 10.5f);
        tailAgility.step(dt, 40.0f, 10.0f);

        leftPaw.step(dt, 360.0f, 24.0f);
        rightPaw.step(dt, 360.0f, 24.0f);
        hindFoot.step(dt, 320.0f, 22.0f);
        hindFootActive.step(dt, 260.0f, 22.0f);

        float targetShiftX = 0.0f, targetBodyTilt = 0.0f;
        if (leftPawOnMouse && !rightPawTyping) {
            targetShiftX = -10.0f;
            targetBodyTilt = -0.075f;
        } else if (leftPawOnMouse && rightPawTyping) {
            targetShiftX = -3.0f;
            targetBodyTilt = (rightPaw.point().x - 196.0f) * 0.0008f;
        } else if (leftPawTyping || rightPawTyping) {
            float avgX = ((leftPawTyping ? leftPaw.point().x : 184.0f) + (rightPawTyping ? rightPaw.point().x : 184.0f)) * 0.5f;
            targetShiftX = (avgX - 184.0f) * 0.14f;
            targetBodyTilt = (avgX - 184.0f) * 0.0011f;
        }
        bodyShiftX.target = std::clamp(targetShiftX, -16.0f, 16.0f);
        bodyTilt.target = std::clamp(targetBodyTilt, -0.12f, 0.12f) + scruffSwing.value * scruff;
        bodySquash.target = 1.0f - hunt * 0.11f + scruff * 0.16f;
        headOffsetY.target = ((leftPawTyping || rightPawTyping) ? 3.5f : (sleepiness * 5.0f * (1.0f - classicSleepBlend) + hunt * 10.5f))
            - scruff * 10.0f;
        earFold.target = std::max(petHeadIntensity * 0.7f, petBodyIntensity * 0.45f) + sleepiness * 0.25f * (1.0f - 0.45f * classicSleepBlend) - hunt * 0.18f
            + scruff * 0.35f + anger * 0.45f + dizzy * 0.35f;
        earTwitch.target = 0.0f;

        bodyShiftX.step(dt, 140.0f, 18.0f);
        bodyTilt.step(dt, 140.0f, 18.0f);
        bodySquash.step(dt, 280.0f, 18.0f);
        headOffsetY.step(dt, 180.0f, 19.0f);
        earFold.step(dt, 120.0f, 16.0f);
        earTwitch.step(dt, 320.0f, 16.0f);

        bool typingRecently = !activeKeys.empty() || (now - engine.lastKeyActivityTime < 0.65);
        bool mouseMovedRecently = (now - engine.lastMouseMoveTime < 1.2);
        Pt eyeOrigin = { SeatAnchor.x + bodyShiftX.value, 124.0f + headOffsetY.value };

        float winScale = std::max(0.2f, winW / CanvasWidth);
        float headCanvasX = settings.flipHorizontal ? (CanvasWidth - eyeOrigin.x) : eyeOrigin.x;
        float headCanvasY = eyeOrigin.y;
        if (hasRot) {
            float fitScale = 1.0f - std::fabs(std::sin(rotRad)) * 0.14f;
            float dx = headCanvasX - CanvasWidth * 0.5f;
            float dy = headCanvasY - CanvasHeight * 0.5f;
            headCanvasX = CanvasWidth * 0.5f + (dx * std::cos(rotRad) - dy * std::sin(rotRad)) * fitScale;
            headCanvasY = CanvasHeight * 0.5f + (dx * std::sin(rotRad) + dy * std::cos(rotRad)) * fitScale;
        }
        float headScreenX = winX + headCanvasX * winScale;
        float headScreenY = winY + headCanvasY * winScale;

        float rawWorldDx = engine.lastCursorPos.x - headScreenX;
        float rawWorldDy = engine.lastCursorPos.y - headScreenY;
        float localWorldDx = hasRot ? (rawWorldDx * std::cos(-rotRad) - rawWorldDy * std::sin(-rotRad)) : rawWorldDx;
        float localWorldDy = hasRot ? (rawWorldDx * std::sin(-rotRad) + rawWorldDy * std::cos(-rotRad)) : rawWorldDy;
        float curDx = (localWorldDx / 290.0f) * flipSign;
        float curDy = localWorldDy / 260.0f;
        float curMag = std::hypot(curDx, curDy);
        float clampedCur = std::min(1.0f, curMag);
        float cursorNX = curMag > 0.001f ? (curDx / curMag) * clampedCur : 0.0f;
        float cursorNY = curMag > 0.001f ? (curDy / curMag) * clampedCur : 0.0f;

        float lookX = cursorNX, lookY = cursorNY;
        if (typingRecently && !mouseMovedRecently && hasLastTypedPoint_) {
            lookX = std::clamp((lastTypedPoint_.x - eyeOrigin.x) / 95.0f, -0.85f, 0.85f);
            lookY = std::clamp((lastTypedPoint_.y - eyeOrigin.y) / 125.0f, -0.3f, 0.92f);
        } else if (typingRecently && mouseMovedRecently && hasLastTypedPoint_) {
            float kdx = std::clamp((lastTypedPoint_.x - eyeOrigin.x) / 95.0f, -0.85f, 0.85f);
            lookX = cursorNX * 0.72f + kdx * 0.28f;
            lookY = cursorNY * 0.72f + 0.25f;
        }

        float wantMusic = (isMusicPlaying && settings.autoHeadphonesOnMusic) ? 1.0f : 0.0f;
        float musicRate = wantMusic > musicIntensity ? 3.2f : 2.0f;
        musicIntensity += (wantMusic - musicIntensity) * std::min(1.0f, dt * musicRate);
        if (musicIntensity < 0.002f && wantMusic == 0.0f) musicIntensity = 0.0f;
        if (musicIntensity > 0.005f) {
            musicPhase += dt * 5.86f;
            if (musicPhase > 6283.18f) musicPhase -= 6283.18f;
        }
        float musicRhythm = musicIntensity * (1.0f - std::min(1.0f, sleepiness * 1.1f)) *
                            (1.0f - std::min(1.0f, scruffDrag.value * 1.2f)) *
                            (1.0f - std::min(1.0f, dizzyIntensity.value * 1.4f)) *
                            (1.0f - std::min(1.0f, angerIntensity.value * 0.8f));
        float musicNod = std::fabs(std::sin(musicPhase)) * 0.14f * musicRhythm;
        float musicSway = std::sin(musicPhase * 0.5f) * 0.068f * musicRhythm;

        if (holdsGamepad()) {
            lookX = gamepad.x*0.34f;
            lookY = 0.23f+gamepad.y*0.21f;
            headYaw.target = lookX;
            headPitch.target = lookY;
        } else if (sleepiness > 0.45f) {
            headYaw.target = 0.0f;
            headPitch.target = 0.45f * sleepiness * (1.0f - 0.35f * classicSleepBlend);
        } else {
            headYaw.target = std::clamp(lookX, -1.0f, 1.0f);
            headPitch.target = std::clamp(lookY + musicNod, -1.0f, 1.0f);
        }
        float headStiff = 88.0f + hunt * 75.0f;
        float headDamp  = 14.5f + hunt * 4.5f;
        headYaw.step(dt, headStiff, headDamp);
        headPitch.step(dt, headStiff, headDamp);

        if (now - lastPetTime_ > 0.28) {
            headTilt.target = bodyTilt.target * 0.45f + headYaw.value * (0.11f + hunt * 0.05f) - headYaw.value * headPitch.value * 0.04f + lie * 0.12f * (1.0f - 0.5f * classicSleepBlend) + musicSway;
        }
        headTilt.step(dt, 130.0f, 16.0f);

        eyeGaze.setTarget({ lookX * 0.88f, lookY * 0.85f });
        eyeGaze.step(dt, 210.0f + hunt * 80.0f, 21.0f);

        if (hindFootActive.value > 0.3f) pupilScale.target = 1.24f;
        else if (now - engine.lastKeyActivityTime > 0.45 && now - engine.lastMouseClickTime > 0.45) pupilScale.target = 1.0f;
        pupilScale.step(dt, 150.0f, 18.0f);

        if (isBlinking_) {
            blinkTimer_ += dt;
            constexpr float blinkDur = 0.14f;
            if (blinkTimer_ >= blinkDur) {
                isBlinking_ = false;
                blinkProgress_ = 0.0f;
                nextBlinkTime_ = time + randRange(2.6f, 5.6f);
            } else {
                blinkProgress_ = std::sin((blinkTimer_ / blinkDur) * 3.14159265f);
            }
        } else if (time >= nextBlinkTime_ && sleepiness < 0.5f && petHeadIntensity < 0.3f && hunt < 0.35f) {
            isBlinking_ = true;
            blinkTimer_ = 0.0f;
        }

        float kpmBoost = std::min(2.4f, (float)engine.currentKPM() / 160.0f);
        float petBoost = std::max(petHeadIntensity, petBodyIntensity) * 1.4f;
        float agilityBoost = std::clamp(tailAgility.value, 0.0f, 1.0f) * 3.2f;
        tailPhase += dt * (1.85f + kpmBoost + petBoost + hunt * 2.8f + anger * 3.5f + agilityBoost - sleepiness * 1.1f);

        std::unordered_set<PhysicalKey> visualActive;
        for (PhysicalKey k : activeKeys) visualActive.insert(visualKeyOf(k));
        for (auto it = keyGlow.begin(); it != keyGlow.end(); ) {
            if (visualActive.count(it->first)) { it->second = 1.0f; ++it; }
            else {
                it->second -= dt * 4.5f;
                if (it->second <= 0.01f) it = keyGlow.erase(it);
                else ++it;
            }
        }
        for (PhysicalKey vk : visualActive) keyGlow[vk] = 1.0f;

        for (int i = (int)floatingKeycaps.size() - 1; i >= 0; --i) {
            auto& b = floatingKeycaps[i];
            b.age += dt;
            b.position.x += b.velocity.x * dt;
            b.position.y += b.velocity.y * dt;
            b.velocity.x *= (1.0f - dt * 2.4f);
            b.velocity.y *= (1.0f - dt * 1.6f);
            if (b.age >= b.lifetime) floatingKeycaps.erase(floatingKeycaps.begin() + i);
        }

        for (int i = (int)sparkles.size() - 1; i >= 0; --i) {
            auto& sp = sparkles[i];
            sp.age += dt;
            sp.position.x += sp.velocity.x * dt;
            sp.position.y += sp.velocity.y * dt;
            if (sp.age >= sp.lifetime) sparkles.erase(sparkles.begin() + i);
        }
    }

private:
    float nextBlinkTime_ = 3.2f;
    float blinkProgress_ = 0.0f;
    bool isBlinking_ = false;
    float blinkTimer_ = 0.0f;
    float petStrokeAccum_ = 0.0f;
    double lastPetTime_ = 0.0;
    bool isCurrentlyPetting_ = false;
    float petSparkleCooldown_ = 0.0f;
    float sleepZCooldown_ = 0.0f;
    PhysicalKey recentLeftKey_ = PhysicalKey::None;
    double recentLeftTime_ = 0.0;
    PhysicalKey recentRightKey_ = PhysicalKey::None;
    double recentRightTime_ = 0.0;
    bool hasLastTypedPoint_ = false;
    Pt lastTypedPoint_ = { 184.0f, 260.0f };
    int badgeCascade_ = 0;
    double lastBadgeTime_ = 0.0;

    static float randRange(float a, float b) {
        static thread_local std::mt19937 rng{ std::random_device{}() };
        std::uniform_real_distribution<float> dist(a, b);
        return dist(rng);
    }

    void spawnFloatingKeycap(const std::string& label, Pt pt, double now) {
        if (label.empty()) return;
        if (now - lastBadgeTime_ < 0.38) badgeCascade_ = (badgeCascade_ + 1) % 6;
        else badgeCascade_ = 0;
        lastBadgeTime_ = now;

        static const float spread[6] = { -10.0f, 14.0f, -22.0f, 26.0f, 2.0f, 36.0f };
        float dx = spread[badgeCascade_] + randRange(-3.0f, 3.0f);
        float startX = std::clamp(pt.x + dx * 0.45f, 55.0f, 315.0f);
        float startY = pt.y - 26.0f - (float)(badgeCascade_ % 2) * 8.0f;

        floatingKeycaps.push_back({
            label,
            { startX, startY },
            { dx * 0.65f, -36.0f - randRange(0.0f, 14.0f) },
            0.0f, 1.25f, randRange(-0.07f, 0.07f)
        });
        if (floatingKeycaps.size() > 16) {
            floatingKeycaps.erase(floatingKeycaps.begin(), floatingKeycaps.begin() + (floatingKeycaps.size() - 16));
        }
    }
};
