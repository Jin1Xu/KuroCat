#include "CodexQuota.h"
#include "SkinSpec.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#else
extern char** environ;
#endif
#endif

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Json = skinjson::Value;

// A dedicated stdio connection allows Codex to manage its own credentials.
// No session logs or account tokens are read by KuroCat.
class Channel {
public:
#ifdef _WIN32
    HANDLE input = nullptr, output = nullptr, process = nullptr;
    static void closeHandle(HANDLE h) { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    ~Channel() {
        closeHandle(input);
        closeHandle(output);
        if (process && WaitForSingleObject(process, 500) == WAIT_TIMEOUT)
            TerminateProcess(process, 0);
        closeHandle(process);
    }
    bool open() {
        // Resolve only in absolute PATH directories or the standalone install location.
        std::wstring dirs = _wgetenv(L"PATH") ? _wgetenv(L"PATH") : L"";
        if (const auto* home = _wgetenv(L"USERPROFILE"))
            dirs = std::wstring(home) + L"\\.local\\bin;" + dirs;
        std::wstring exe;
        for (size_t i = 0; i < dirs.size();) {
            auto end = dirs.find(L';', i);
            auto dir = dirs.substr(i, end - i);
            if (dir.size() > 1 && dir.front() == L'"' && dir.back() == L'"')
                dir = dir.substr(1, dir.size()-2);
            if (dir.size() >= 3 && dir[1] == L':' && (dir[2] == L'\\' || dir[2] == L'/')) {
#if defined(_M_ARM64) || defined(__aarch64__)
                const wchar_t* arch = L"aarch64-pc-windows-msvc";
                const wchar_t* pkg = L"codex-win32-arm64";
#else
                const wchar_t* arch = L"x86_64-pc-windows-msvc";
                const wchar_t* pkg = L"codex-win32-x64";
#endif
                const auto npm = dir + L"\\node_modules\\@openai\\codex\\";
                const auto vendor = std::wstring(L"vendor\\") + arch + L"\\codex\\codex.exe";
                for (const auto& path : {dir + L"\\codex.exe", npm + L"node_modules\\@openai\\" + pkg + L"\\" + vendor, npm + vendor}) {
                    const DWORD attrs = GetFileAttributesW(path.c_str());
                    if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) { exe = path; break; }
                }
            }
            if (!exe.empty() || end == std::wstring::npos) break;
            i = end + 1;
        }
        if (exe.empty()) return false;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE childIn = nullptr, childOut = nullptr;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdError = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   &sa, OPEN_EXISTING, 0, nullptr);
        PROCESS_INFORMATION pi{};
        std::wstring args = L"\"" + exe + L"\" app-server";
        bool ok = si.hStdError != INVALID_HANDLE_VALUE &&
                  CreatePipe(&childIn, &input, &sa, 0) && SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0) &&
                  CreatePipe(&output, &childOut, &sa, 0) && SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0);
        if (ok) {
            si.hStdInput = childIn;
            si.hStdOutput = childOut;
            ok = CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                nullptr, nullptr, &si, &pi) != FALSE;
        }
        closeHandle(childIn); closeHandle(childOut); closeHandle(si.hStdError); closeHandle(pi.hThread);
        process = pi.hProcess;
        return ok;
    }
    bool send(const std::string& line) {
        DWORD count = 0;
        return WriteFile(input, line.data(), (DWORD)line.size(), &count, nullptr) && count == line.size();
    }
    int receive(char* buf, size_t size) {
        DWORD available = 0, count = 0;
        if (!PeekNamedPipe(output, nullptr, 0, nullptr, &available, nullptr)) return -1;
        if (!available) return WaitForSingleObject(process, 250) == WAIT_TIMEOUT ? 0 : -1;
        return ReadFile(output, buf, std::min(available, (DWORD)size), &count, nullptr) ? (int)count : -1;
    }
#else
    int socket = -1;
    pid_t pid = -1;
    ~Channel() {
        if (socket >= 0) close(socket);
        if (pid <= 0) return;
        for (int i = 0; i < 10; ++i) {
            auto ended = waitpid(pid, nullptr, WNOHANG);
            if (ended == pid || (ended < 0 && errno == ECHILD)) return;
            std::this_thread::sleep_for(50ms);
        }
        kill(pid, SIGKILL);
        while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
    }
    bool open() {
        std::string dirs = getenv("PATH") ? getenv("PATH") : "";
        if (const auto* home = getenv("HOME")) dirs = std::string(home) + "/.local/bin:" + dirs;
        dirs += ":/opt/homebrew/bin:/usr/local/bin:/usr/bin";
        std::string exe;
        for (size_t i = 0; i < dirs.size();) {
            auto end = dirs.find(':', i);
            auto dir = dirs.substr(i, end-i);
            if (!dir.empty() && dir[0] == '/' && access((dir + "/codex").c_str(), X_OK) == 0) {
                exe = dir + "/codex"; break;
            }
            if (end == std::string::npos) break;
            i = end + 1;
        }
        if (exe.empty()) return false;
        int pair[2];
        if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) return false;
        socket = pair[0];
        fcntl(socket, F_SETFD, FD_CLOEXEC);
#ifdef __APPLE__
        int yes = 1;
        setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
#endif
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions, pair[1], STDIN_FILENO);
        posix_spawn_file_actions_adddup2(&actions, pair[1], STDOUT_FILENO);
        posix_spawn_file_actions_addclose(&actions, pair[1]);
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
        char* args[] = {exe.data(), const_cast<char*>("app-server"), nullptr};
#ifdef __APPLE__
        auto env = *_NSGetEnviron();
#else
        auto env = environ;
#endif
        pid_t child;
        int rc = posix_spawn(&child, exe.c_str(), &actions, nullptr, args, env);
        posix_spawn_file_actions_destroy(&actions);
        close(pair[1]);
        if (rc == 0) pid = child;
        return rc == 0;
    }
    bool send(const std::string& line) {
#ifdef __APPLE__
        constexpr int flags = 0;
#else
        constexpr int flags = MSG_NOSIGNAL;
#endif
        return ::send(socket, line.data(), line.size(), flags) == (ssize_t)line.size();
    }
    int receive(char* buf, size_t size) {
        pollfd fd{socket, POLLIN, 0};
        int rc = poll(&fd, 1, 500);
        if (rc < 0 && errno == EINTR) return 0;
        if (rc <= 0) return rc;
        auto n = recv(socket, buf, size, 0);
        return n > 0 ? (int)n : -1;
    }
#endif
};

std::string windowText(const Json* window) {
    if (!window) return {};
    const auto* used = window->get("usedPercent");
    if (!used || used->type != Json::JNumber || !(used->n >= 0 && used->n <= 100)) return {};
    std::string duration;
    const auto* length = window->get("windowDurationMins");
    if (length && length->type == Json::JNumber && length->n >= 1 && length->n <= INT32_MAX) {
        int mins = (int)length->n;
        if (mins % 1440 == 0) duration = std::to_string(mins / 1440) + "d ";
        else if (mins % 60 == 0) duration = std::to_string(mins / 60) + "h ";
        else duration = std::to_string(mins) + "m ";
    }
    return duration + std::to_string((int)std::round(100 - used->n)) + "%";
}

std::string windowsText(const Json* bucket) {
    if (!bucket) return "--";
    auto a = windowText(bucket->get("primary"));
    auto b = windowText(bucket->get("secondary"));
    if (a.empty()) return b.empty() ? "--" : b;
    return b.empty() ? a : a + " / " + b;
}

std::atomic<bool> stopping{false};
std::mutex mutex;
std::condition_variable wake;
std::string snapshot = "...";
std::thread worker;

void publish(std::string value) {
    std::lock_guard<std::mutex> lock(mutex);
    snapshot = std::move(value);
}

void monitor(Channel& channel) {
    if (!channel.send("{\"id\":1,\"method\":\"initialize\",\"params\":{\"clientInfo\":{\"name\":\"kurocat\",\"version\":\"1\"}}}\n")) return;
    bool ready = false, awaiting = true;
    auto deadline = Clock::now() + 15s;
    auto nextRead = Clock::now();
    std::string pending;
    while (!stopping) {
        if (awaiting && Clock::now() >= deadline) return;
        if (ready && !awaiting && Clock::now() >= nextRead) {
            if (!channel.send("{\"id\":2,\"method\":\"account/rateLimits/read\"}\n")) return;
            awaiting = true;
            deadline = Clock::now() + 15s;
            nextRead = Clock::now() + 60s;
        }
        char buf[8192];
        int n = channel.receive(buf, sizeof(buf));
        if (n < 0) return;
        pending.append(buf, (size_t)n);
        if (pending.size() > 1024 * 1024) return;
        size_t end;
        while ((end = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, end);
            pending.erase(0, end + 1);
            Json message;
            std::string error;
            if (!skinjson::Parser(line).parseDocument(message, error)) continue;
            const auto* id = message.get("id");
            const auto* result = message.get("result");
            if (id && id->type == Json::JNumber && id->n == 1 && !ready) {
                if (!result || !channel.send("{\"method\":\"initialized\"}\n")) return;
                ready = true;
                awaiting = false;
            } else if (id && id->type == Json::JNumber && id->n == 2) {
                awaiting = false;
                const auto* buckets = result ? result->get("rateLimitsByLimitId") : nullptr;
                const auto* codex = buckets ? buckets->get("codex") : nullptr;
                publish(windowsText(codex ? codex : result ? result->get("rateLimits") : nullptr));
            } else if (const auto* method = message.get("method"); method && method->s == "account/rateLimits/updated") {
                const auto* params = message.get("params");
                const auto* bucket = params ? params->get("rateLimits") : nullptr;
                const auto* key = bucket ? bucket->get("limitId") : nullptr;
                if (bucket && (!key || key->type == Json::JNull || key->s == "codex")) publish(windowsText(bucket));
            }
        }
    }
}
} // namespace

void kurocat_quota_start() {
    if (worker.joinable()) return;
    stopping = false;
    static const int registered = std::atexit(kurocat_quota_stop);
    (void)registered;
    worker = std::thread([] {
        while (!stopping) {
            {
                Channel channel;
                if (channel.open()) monitor(channel);
            }
            publish("--");
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait_for(lock, 60s, [] { return stopping.load(); });
        }
    });
}

void kurocat_quota_stop() {
    { std::lock_guard<std::mutex> lock(mutex); stopping = true; }
    wake.notify_all();
    if (worker.joinable()) worker.join();
}

const char* kurocat_quota_windows() {
    thread_local std::string copy;
    std::lock_guard<std::mutex> lock(mutex);
    copy = snapshot;
    return copy.c_str();
}
