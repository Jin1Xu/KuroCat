#include "CodexQuota.h"
#include "SkinSpec.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <ctime>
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
    bool open(const std::string&) {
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
    bool open(const std::string& preferredExecutable) {
        std::string dirs = getenv("PATH") ? getenv("PATH") : "";
        if (const auto* home = getenv("HOME")) dirs = std::string(home) + "/.local/bin:" + dirs;
        dirs += ":/opt/homebrew/bin:/usr/local/bin:/usr/bin";
        std::string exe;
        if (!preferredExecutable.empty() && preferredExecutable.front() == '/' &&
            access(preferredExecutable.c_str(), X_OK) == 0) {
            exe = preferredExecutable;
        }
        for (size_t i = 0; exe.empty() && i < dirs.size();) {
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

unsigned int ringColor(int remaining) {
    constexpr int stops[][3] = {{239, 68, 68}, {59, 130, 246}, {34, 197, 94}};
    const int i = remaining < 50 ? 0 : 1;
    const double t = (remaining - 50 * i) / 50.0;
    auto linear = [](int channel) {
        double v = channel / 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    unsigned rgb = 0;
    for (int c = 0; c < 3; ++c) {
        double v = linear(stops[i][c]) * (1 - t) + linear(stops[i + 1][c]) * t;
        double s = v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
        rgb = (rgb << 8) | (unsigned)std::round(255 * s);
    }
    return rgb;
}

int64_t unixSeconds(const Json* value) {
    return value && value->type == Json::JNumber && value->n >= 1 && value->n < 253402300800.0
        ? static_cast<int64_t>(value->n) : 0;
}

void appendDial(KuroQuotaBadge& badge, const Json* window) {
    const auto* used = window ? window->get("usedPercent") : nullptr;
    if (!used || used->type != Json::JNumber || !(used->n >= 0 && used->n <= 100)) return;
    std::string duration;
    auto& dial = badge.dials[badge.count++];
    const auto* length = window->get("windowDurationMins");
    if (length && length->type == Json::JNumber && length->n >= 1 && length->n <= INT32_MAX) {
        int mins = (int)length->n;
        dial.windowMinutes = mins;
        if (mins % 1440 == 0) duration = std::to_string(mins / 1440) + "d";
        else if (mins % 60 == 0) duration = std::to_string(mins / 60) + "h";
        else duration = std::to_string(mins) + "m";
    }
    dial.resetsAt = unixSeconds(window->get("resetsAt"));
    dial.remaining = (int)std::round(100 - used->n);
    dial.rgb = ringColor(dial.remaining);
    std::snprintf(dial.title, sizeof(dial.title), "%s%s", badge.count == 1 && !duration.empty() ? "Codex · " : "",
                  duration.empty() ? "Codex" : duration.c_str());
    std::snprintf(dial.value, sizeof(dial.value), "%d%%", dial.remaining);
}

KuroQuotaBadge emptyBadge(bool loading = false) {
    KuroQuotaBadge badge{1, {{loading ? -2 : -1, 0x97a3ab, "Codex", ""}}};
    std::snprintf(badge.dials[0].value, sizeof(badge.dials[0].value), "%s", loading ? "…" : "—");
    return badge;
}

KuroQuotaBadge quotaBadge(const Json* bucket) {
    KuroQuotaBadge badge{};
    if (bucket) {
        appendDial(badge, bucket->get("primary"));
        appendDial(badge, bucket->get("secondary"));
    }
    return badge.count ? badge : emptyBadge();
}

std::atomic<bool> stopping{false};
std::mutex mutex;
std::condition_variable wake;
KuroQuotaBadge snapshot = emptyBadge();
struct ResetCards {
    int count = -1;
    std::vector<int64_t> expiries;
};
ResetCards cards;
std::thread worker;

ResetCards readCards(const Json* data) {
    ResetCards result;
    if (!data) return result;
    const auto* entries = data->get("credits");
    if (entries && entries->type == Json::JArray) {
        for (const auto& entry : entries->items) {
            const auto* status = entry.get("status");
            const auto* type = entry.get("resetType");
            if (status && status->s == "available" && type && type->s == "codexRateLimits")
                result.expiries.push_back(unixSeconds(entry.get("expiresAt")));
        }
        std::sort(result.expiries.begin(), result.expiries.end(), [](int64_t a, int64_t b) {
            return b == 0 ? a != 0 : a != 0 && a < b;
        });
        result.count = static_cast<int>(result.expiries.size());
    }
    const auto* count = data->get("availableCount");
    if (count && count->type == Json::JNumber && count->n >= 0 && count->n <= INT32_MAX)
        result.count = static_cast<int>(count->n);
    return result;
}

void publish(KuroQuotaBadge value, ResetCards credits = {}) {
    std::lock_guard<std::mutex> lock(mutex);
    snapshot = value;
    cards = std::move(credits);
}

void monitor(Channel& channel) {
    if (!channel.send("{\"id\":1,\"method\":\"initialize\",\"params\":{\"clientInfo\":{\"name\":\"kurocat\",\"version\":\"1\"}}}\n")) return;
    bool ready = false, awaiting = true;
    auto deadline = Clock::now() + 15s;
    auto nextRead = Clock::now();
    std::string pending;
    std::string accountId;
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
            } else {
                const bool full = id && id->type == Json::JNumber && id->n == 2;
                const auto* method = message.get("method");
                if (!full && (!method || method->s != "account/rateLimits/updated")) continue;
                const auto* data = full ? result : message.get("params");
                if (full) awaiting = false;
                const auto* account = data ? data->get("accountId") : nullptr;
                bool replace = full || (account && account->s != accountId);
                if (full || account) accountId = account ? account->s : "";
                const auto* buckets = data ? data->get("rateLimitsByLimitId") : nullptr;
                const auto* bucket = buckets ? buckets->get("codex") : nullptr;
                if (!bucket && data) bucket = data->get("rateLimits");
                const auto* key = bucket ? bucket->get("limitId") : nullptr;
                const auto* credits = data ? data->get("rateLimitResetCredits") : nullptr;
                std::lock_guard<std::mutex> lock(mutex);
                if (bucket && (!key || key->type == Json::JNull || key->s == "codex")) snapshot = quotaBadge(bucket);
                else if (replace) snapshot = emptyBadge();
                if (replace || credits) cards = readCards(credits);
            }
        }
    }
}
} // namespace

void kurocat_quota_start(const char* preferredExecutable) {
    if (worker.joinable()) return;
    publish(emptyBadge(true));
    stopping = false;
    static const int registered = std::atexit(kurocat_quota_stop);
    (void)registered;
    worker = std::thread([executable = std::string(preferredExecutable ? preferredExecutable : "")] {
        while (!stopping) {
            {
                Channel channel;
                if (channel.open(executable)) monitor(channel);
            }
            publish(emptyBadge());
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

KuroQuotaBadge kurocat_quota_badge() {
    std::lock_guard<std::mutex> lock(mutex);
    return snapshot;
}

int kurocat_quota_hover(KuroQuotaHover* hover, KuroQuotaPoint origin, int count,
                        double mouseX, double mouseY, double now) {
    const double x = mouseX - origin.x, y = mouseY - origin.y;
    const int hit = x >= 0 && x < count * KuroQuotaCellWidth && y >= 0 && y < KuroQuotaHeight
                  ? 1 + static_cast<int>(x / KuroQuotaCellWidth) : 0;
    if (hit != hover->candidate) {
        hover->candidate = hit;
        hover->since = now;
    }
    const int visible = now - hover->since >= 0.35 ? hit : 0;
    if (visible == hover->visible && (!visible || now < hover->nextRefresh)) return 0;
    hover->visible = visible;
    hover->page = visible ? static_cast<int>((now - hover->since - 0.35) / 5.0) : 0;
    hover->nextRefresh = now + 1.0;
    return 1;
}

static std::string localDate(int64_t seconds) {
    char date[24]{};
    std::tm local{};
    const auto stamp = static_cast<std::time_t>(seconds);
    if (seconds <= 0 || static_cast<int64_t>(stamp) != seconds) return {};
#ifdef _WIN32
    const bool valid = localtime_s(&local, &stamp) == 0;
#else
    const bool valid = localtime_r(&stamp, &local) != nullptr;
#endif
    if (valid) std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M", &local);
    return date;
}

KuroQuotaTip kurocat_quota_tip(int selected, int language, int64_t now, int page) {
    KuroQuotaTip tip{};
    if (selected <= 0) return tip;
    auto tr = [language](const char* zh, const char* en, const char* ru) {
        return kuro_i18n::pick(language, zh, en, ru);
    };
    KuroQuotaDial dial;
    int count, first = 0, pages = 0;
    int64_t expires[KuroQuotaCardRows]{};
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (selected > snapshot.count) return tip;
        dial = snapshot.dials[selected - 1];
        count = cards.count;
        if (count > 0) {
            pages = 1 + (count - 1) / KuroQuotaCardRows;
            first = (std::max(0, page) % pages) * KuroQuotaCardRows;
            tip.rowCount = std::min<int>(KuroQuotaCardRows, count - first);
            for (int i = 0; i < tip.rowCount && first + i < static_cast<int>(cards.expiries.size()); ++i)
                expires[i] = cards.expiries[first + i];
        }
    }
    const int minutes = dial.windowMinutes;
    if (minutes > 0) {
        int divisor = minutes % 1440 == 0 ? 1440 : minutes % 60 == 0 ? 60 : 1;
        auto unit = divisor == 1440 ? tr("天", "d", "дн.") : divisor == 60 ? tr("小时", "h", "ч.") : tr("分钟", "min", "мин.");
        std::snprintf(tip.heading, sizeof(tip.heading), tr("%d %s额度 · 本地重置时间", "%d %s quota · Local reset", "Лимит %d %s · Местный сброс"), minutes/divisor, unit);
    } else {
        std::snprintf(tip.heading, sizeof(tip.heading), "%s", tr("Codex · 本地重置时间", "Codex · Local reset", "Codex · Местный сброс"));
    }
    tip.height = 91 + 18 * tip.rowCount;
    std::snprintf(tip.cardsLabel, sizeof(tip.cardsLabel), "%s", tr("重置卡 · 到期时间", "Reset cards · Expiry", "Карты сброса · Срок"));
    if (count < 0) std::snprintf(tip.countLabel, sizeof(tip.countLabel), "%s", tr("暂未提供", "Unavailable", "Нет данных"));
    else {
        std::snprintf(tip.countLabel, sizeof(tip.countLabel), tr("%d 张可用", "%d available", "Доступно: %d"), count);
        if (pages > 1) {
            const size_t used = std::strlen(tip.countLabel);
            std::snprintf(tip.countLabel + used, sizeof(tip.countLabel) - used, " · %d/%d", first / KuroQuotaCardRows + 1, pages);
        }
    }
    for (int i = 0; i < tip.rowCount; ++i) {
        auto& row = tip.rows[i];
        std::snprintf(row.number, sizeof(row.number), "%02d", first + i + 1);
        auto expiry = localDate(expires[i]);
        std::snprintf(row.expiry, sizeof(row.expiry), "%s", expiry.empty() ? tr("到期时间未提供", "Expiry unavailable", "Срок неизвестен") : expiry.c_str());
    }
    const auto date = localDate(dial.resetsAt);
    if (date.empty()) {
        const char* message = tr("重置时间暂未提供", "Reset time unavailable", "Время сброса неизвестно");
        if (dial.remaining == -2) message = tr("正在读取额度…", "Reading quota…", "Загрузка лимита…");
        if (dial.remaining == -1) message = tr("额度暂不可用", "Quota unavailable", "Лимит недоступен");
        std::snprintf(tip.reset, sizeof(tip.reset), "%s", message);
        return tip;
    }
    std::snprintf(tip.reset, sizeof(tip.reset), "%s", date.c_str());
    auto left = (std::max<int64_t>(0, dial.resetsAt - now) + 59) / 60;
    if (left >= 1440) {
        std::snprintf(tip.countdown, sizeof(tip.countdown), tr("距重置约 %lld 天 %lld 小时", "About %lld d %lld h to reset", "До сброса ≈ %lld дн. %lld ч."),
                      (long long)(left / 1440), (long long)(left / 60 % 24));
    } else if (left >= 60) {
        std::snprintf(tip.countdown, sizeof(tip.countdown), tr("距重置约 %lld 小时 %lld 分钟", "About %lld h %lld min to reset", "До сброса ≈ %lld ч. %lld мин."),
                      (long long)(left / 60), (long long)(left % 60));
    } else if (left > 0) {
        std::snprintf(tip.countdown, sizeof(tip.countdown), tr("距重置约 %lld 分钟", "About %lld min to reset", "До сброса ≈ %lld мин."), (long long)left);
    } else {
        std::snprintf(tip.countdown, sizeof(tip.countdown), "%s", tr("已到重置时间，等待刷新", "Reset due · awaiting refresh", "Ожидается обновление лимита"));
    }
    return tip;
}

KuroQuotaPoint kurocat_quota_tip_origin(KuroQuotaPoint badge, int selected, int height, double topInset) {
    const double center = badge.x + (selected - 0.5) * KuroQuotaCellWidth;
    const double above = badge.y - 5 - height;
    const double upperEdge = 2 - topInset;
    return {std::clamp(center - KuroQuotaTipWidth / 2.0, 3.0, 357.0 - KuroQuotaTipWidth),
            badge.y - height >= upperEdge ? std::max(above, upperEdge)
                                          : std::min(badge.y + KuroQuotaHeight + 5, 317.0 - height)};
}

KuroQuotaPoint kurocat_quota_origin(double headX, double headY, double headScale, double earSize,
                                    double lie, int flipped, double rotation, double topInset, int count) {
    lie = std::clamp(lie, 0.0, 1.0);
    const double recline = lie * lie * (3 - 2 * lie);
    const double x = headX - 4 * recline;
    const double dx = (flipped ? 360 - x : x) - 180;
    const double dy = headY + 60 * recline - 160;
    const double radians = rotation * 0.017453292519943295;
    const double fit = 1 - 0.14 * std::abs(std::sin(radians));
    const double center = 180 + fit * (dx * std::cos(radians) - dy * std::sin(radians));
    const double top = 160 + fit * (dx * std::sin(radians) + dy * std::cos(radians)
                                    - (22 + 30 * earSize) * headScale);
    const double width = KuroQuotaCellWidth * count;
    return {std::clamp(center - width / 2, 2.0, 358.0 - width),
            std::clamp(top - 12 - KuroQuotaHeight, 2 - topInset, 318.0 - KuroQuotaHeight)};
}
