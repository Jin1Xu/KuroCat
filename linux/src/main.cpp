#include <gtk/gtk.h>
#include <gdk/gdk.h>
#include <gdk/gdkx.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#ifdef None
#undef None
#endif
#include <cairo.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits.h>
#include <string>
#include <thread>
#include <atomic>
#include <vector>
#include <initializer_list>
#include <algorithm>
#include <unistd.h>
#include "KeyMap.hpp"
#include "../../shared/UpdateVerify.hpp"
#include "../../shared/CodexQuota.h"
#include <ctime>
#include "../../shared/UiLanguage.hpp"
#include "InputEngine.hpp"
#include "CatPhysics.hpp"
#include "GamepadInput.hpp"
#include "CatRenderer.hpp"
#include "SkinLibrary.hpp"
#include "KeySoundPlayer.hpp"
#include "../../shared/MusicPlayers.hpp"

#include <sys/stat.h>
#include <sys/file.h>
#include <sys/types.h>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <csignal>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <glib-unix.h>

#define KUROCAT_VERSION_STR "1.7.1"
static constexpr const char* APP_VERSION = KUROCAT_VERSION_STR;
// Other KuroCat builds scan installed binaries for this marker (see readBinaryVersion) to find the
// newest copy WITHOUT executing it. Always derived from KUROCAT_VERSION_STR.
__attribute__((used)) static const char kVersionMarker[] = "KUROCAT_VERSION=" KUROCAT_VERSION_STR;
// Release page shown when an update cannot be installed automatically. The in-app updater only
// installs a tarball whose SHA-256 matches the digest GitHub publishes for the release asset
// (see shared/UpdateVerify.hpp); the WorkBuddy mirror is just a faster place to fetch the same bytes.
static constexpr const char* UPDATE_PAGE_URL = "https://github.com/chanke17/KuroCat/releases/latest";
static constexpr const char* UPDATE_MIRROR_PAGE_URL = "https://kurocat-download.app.workbuddy.host/?sharecode=JVAABIVZ7L";
#if defined(__aarch64__) || defined(_M_ARM64)
static constexpr const char* UPDATE_ASSET_NAME = "KuroCat-Linux-arm64.tar.gz";
#else
static constexpr const char* UPDATE_ASSET_NAME = "KuroCat-Linux-x86_64.tar.gz";
#endif

// UI strings for the current language (settings.language, mirrored into kuro_i18n::currentLanguage()).
static inline const char* T(const char* zh, const char* en, const char* ru) { return kuro_i18n::tr(zh, en, ru); }
static inline std::string TS(const std::string& zh, const std::string& en, const std::string& ru) {
    switch (kuro_i18n::currentLanguage()) {
        case kuro_i18n::LANG_EN: return en;
        case kuro_i18n::LANG_RU: return ru;
        default: return zh;
    }
}

struct LinuxApp {
    KuroQuotaBadge quota{};
    KuroQuotaHover quotaHover{};
    KuroQuotaPoint drawnQuotaOrigin{-1000, -1000};
    GtkWidget* window = nullptr;
    GtkWidget* drawArea = nullptr;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GtkStatusIcon* trayIcon = nullptr;
    G_GNUC_END_IGNORE_DEPRECATIONS

    CatSettings settings;
    InputEngine input;
    KeySoundPlayer keySound;
    CatPhysics physics;
    LinuxGamepadInput gamepadInput;
    GtkWidget* gamepadPrompt = nullptr;
    std::string gamepadID;
    bool gamepadDeferred = false;
    SkinLibrary skins;
    KeyboardSkinLibrary kbLibrary;
    GtkWidget* dressingRoom = nullptr;   // 「换装间」 import window (nullptr when closed)
    GtkWidget* dressingStatus = nullptr;
    GtkWidget* dressingSubtitle = nullptr;
    GtkWidget* dressingPreview = nullptr;
    GtkWidget* dressingDrop = nullptr;
    GtkWidget* dressingFooter = nullptr;
    bool dropHover = false;

    GtkWidget* settingsWindow = nullptr;
    GtkWidget* setCoatCombo = nullptr;
    GtkWidget* setDeleteSkinBtn = nullptr;
    GtkWidget* setBatchDeleteSkinBtn = nullptr;
    GtkWidget* setSkinsDirLabel = nullptr;
    GtkWidget* setResetSkinsDirBtn = nullptr;
    GtkWidget* setEyeCombo = nullptr;
    GtkWidget* setKbCombo = nullptr;
    GtkWidget* setDeleteKbBtn = nullptr;
    GtkWidget* setScaleSlider = nullptr;
    GtkWidget* setScaleLabel = nullptr;
    GtkWidget* setRotSlider = nullptr;
    GtkWidget* setRotLabel = nullptr;
    GtkWidget* setFlipChk = nullptr;
    GtkWidget* setOutlineChk = nullptr;
    GtkWidget* setDragAnimChk = nullptr;
    GtkWidget* setAngerChk = nullptr;
    GtkWidget* setPetChk = nullptr;
    GtkWidget* setAlwaysHuntChk = nullptr;
    GtkWidget* setBadgesChk = nullptr;
    GtkWidget* setMouseBadgesChk = nullptr;
    GtkWidget* setLegendsChk = nullptr;
    GtkWidget* setMarqueeChk = nullptr;
    GtkWidget* setKeySoundCombo = nullptr;
    GtkWidget* setKeySoundVolume = nullptr;
    GtkWidget* setPurrCombo = nullptr;
    GtkWidget* setPurrVolume = nullptr;
    GtkWidget* setSkinSwapChk = nullptr;
    GtkWidget* setGamepadCombo = nullptr;
    GtkWidget* setLevelKeyboardChk = nullptr;
    GtkWidget* setTypingLimbCombo = nullptr;
    GtkWidget* setTabletCombo = nullptr;
    GtkWidget* setTopmostChk = nullptr;
    GtkWidget* setAutohideChk = nullptr;
    GtkWidget* setAutoHeadphonesChk = nullptr;
    GtkWidget* setClickThroughChk = nullptr;
    GtkWidget* setAutostartChk = nullptr;
    GtkWidget* setHighFpsChk = nullptr;
    GtkWidget* setObsCombo = nullptr;
    GtkWidget* setObsHideChk = nullptr;
    GtkWidget* setLangCombo = nullptr;
    bool settingsUpdating = false;

    bool isVisible = true;
    bool hiddenByFullscreen = false;
    double lastFullscreenCheck = 0.0;
    bool isDragging = false;
    int activeResizeCorner = -1;
    double resizeAnchorX = 0.0, resizeAnchorY = 0.0;
    bool isRotating = false;
    bool rotateMoved = false;
    double rotateStartAngle = 0.0;
    float rotateStartDeg = 0.0f;
    bool clickThroughTemporarilyUnlocked = false;
    double dragStartRootX = 0.0, dragStartRootY = 0.0;
    double lastDragRootX = 0.0;
    double lastDragRootY = 0.0;
    int dragStartWinX = 0, dragStartWinY = 0;
    bool hasSavedObsPos = false;
    int savedObsPosX = 0, savedObsPosY = 0;

    bool hasLastHover = false;
    Pt lastHoverCanvas = { 0.0f, 0.0f };
    std::string statsDay;
    int lastSavedPetSessions = 0;
    float pinchStartScale = 1.0f;
    GtkGesture* zoomGesture = nullptr;
    double lastTickTime = 0.0;

    bool demoActive = false;
    double demoStartTime = 0.0;
    int demoStepIdx = 0;

    std::string availableUpdateVersion;
    std::string availableUpdateUrl;
    std::string availableUpdateSha256; // GitHub-published SHA-256 of UPDATE_ASSET_NAME; empty = notify only
    std::string availableUpdateGithubPath;
    std::string availableUpdateMirrorPath;
    bool isUpdating = false;
    bool isCheckingUpdates = false;
    bool pendingManualUpdateCheck = false;

    // Cached window geometry (updated from configure-event). Querying it from the X server every
    // frame cost several synchronous round-trips per frame.
    int winX = 0, winY = 0, winW = 360, winH = 320;
    double lastGeometryRefresh = 0.0;
};

static LinuxApp* g_app = nullptr;
static int g_lockFd = -1;
static guint g_frameIntervalMs = 0;

// MARK: - Versions of installed copies / single instance

static int versionToNumber(const std::string& v) {
    int parts[3] = { 0, 0, 0 };
    int idx = 0;
    for (char c : v) {
        if (c >= '0' && c <= '9') parts[idx] = parts[idx] * 10 + (c - '0');
        else if (c == '.') { if (++idx >= 3) break; }
        else if (c != 'v' && c != 'V') break;
    }
    return parts[0] * 10000 + parts[1] * 100 + parts[2];
}

/// Reads the version baked into a kurocat binary without running it (0 = unknown / not kurocat).
/// New builds carry "KUROCAT_VERSION=x.y.z"; builds up to 1.3.2 only contain "KuroCat/x.y.z"
/// (their HTTP User-Agent).
static int readBinaryVersion(const std::string& path) {
    struct stat st{};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > 64 * 1024 * 1024) return 0;
    std::ifstream f(path, std::ios::binary);
    if (!f) return 0;
    std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto scan = [&](const std::string& needle) -> int {
        size_t pos = 0;
        while ((pos = data.find(needle, pos)) != std::string::npos) {
            size_t p = pos + needle.size();
            if (p < data.size() && std::isdigit((unsigned char)data[p])) {
                size_t e = p;
                while (e < data.size() && (std::isdigit((unsigned char)data[e]) || data[e] == '.')) e++;
                return versionToNumber(data.substr(p, e - p));
            }
            pos = p;
        }
        return 0;
    };
    int v = scan(std::string("KUROCAT_") + "VERSION=");
    if (v == 0) v = scan(std::string("KuroCat") + "/");
    return v;
}

static std::string homeDir() {
    const char* home = std::getenv("HOME");
    return std::string(home && home[0] ? home : "/tmp");
}

static std::string userLocalBinPath() {
    return homeDir() + "/.local/bin/kurocat";
}

static std::string resolvedPath(const std::string& p) {
    char buf[PATH_MAX] = {0};
    if (realpath(p.c_str(), buf)) return std::string(buf);
    return p;
}

/// Password-free updates install into ~/.local/bin while a .deb copy may still sit in /usr/bin
/// (and vice-versa after a later .deb upgrade). Whatever launcher was used — menu entry,
/// autostart, terminal — always run the NEWEST installed copy, so an old copy can't keep
/// popping up "new version available" after the user already updated.
static void redirectToNewestInstalledCopy(char** argv) {
    char selfBuf[PATH_MAX] = {0};
    ssize_t n = readlink("/proc/self/exe", selfBuf, sizeof(selfBuf) - 1);
    std::string self = n > 0 ? std::string(selfBuf, (size_t)n) : std::string();
    int best = versionToNumber(APP_VERSION);
    std::string bestPath;
    const std::string candidates[] = { userLocalBinPath(), "/usr/bin/kurocat", "/usr/local/bin/kurocat" };
    for (const auto& c : candidates) {
        if (access(c.c_str(), X_OK) != 0) continue;
        std::string real = resolvedPath(c);
        if (real == self) continue;
        int v = readBinaryVersion(real);
        if (v > best) { best = v; bestPath = real; }
    }
    if (bestPath.empty()) return;
    setenv("KUROCAT_NO_REDIRECT", "1", 1);
    execv(bestPath.c_str(), argv);
    // exec failed: keep running this copy
}

static std::string lockFilePath() {
    const char* rt = std::getenv("XDG_RUNTIME_DIR");
    std::string dir = (rt && rt[0] && access(rt, W_OK) == 0) ? std::string(rt) : std::string("/tmp");
    return dir + "/kurocat-" + std::to_string((long)getuid()) + ".lock";
}

static bool waitForPidExit(pid_t pid, int timeoutMs) {
    for (int waited = 0; waited <= timeoutMs; waited += 100) {
        if (kill(pid, 0) != 0 && errno == ESRCH) return true;
        usleep(100 * 1000);
    }
    return false;
}

/// Builds <= 1.3.2 had no single-instance lock at all, so a freshly installed version would run
/// NEXT to the old one (two cats, and the old one still nagging about updates). Find them via
/// /proc (same user, process name "kurocat") and stop them.
static void terminateLegacyInstances() {
    pid_t self = getpid();
    uid_t uid = getuid();
    std::vector<pid_t> victims;
    if (DIR* d = opendir("/proc")) {
        while (struct dirent* ent = readdir(d)) {
            if (!std::isdigit((unsigned char)ent->d_name[0])) continue;
            pid_t pid = (pid_t)std::atol(ent->d_name);
            if (pid <= 1 || pid == self) continue;
            std::string base = std::string("/proc/") + ent->d_name;
            struct stat st{};
            if (stat(base.c_str(), &st) != 0 || st.st_uid != uid) continue;
            std::ifstream comm(base + "/comm");
            std::string name;
            std::getline(comm, name);
            if (name == "kurocat") victims.push_back(pid);
        }
        closedir(d);
    }
    for (pid_t v : victims) kill(v, SIGTERM);
    for (pid_t v : victims) {
        if (!waitForPidExit(v, 3000)) kill(v, SIGKILL);
    }
}

static bool claimLock(int fd) {
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) return false;
    std::string content = std::to_string((long)getpid()) + " " + std::to_string(versionToNumber(APP_VERSION)) + "\n";
    if (ftruncate(fd, 0) == 0) {
        ssize_t w = pwrite(fd, content.data(), content.size(), 0);
        (void)w;
    }
    g_lockFd = fd;
    return true;
}

/// Returns false when this process should exit because an equal/newer KuroCat is already running
/// (that one is woken up instead: shown again, click-through cancelled, menu opened).
static bool acquireSingleInstance() {
    int fd = open(lockFilePath().c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) return true; // can't lock (odd /tmp setup): never block startup over it
    if (claimLock(fd)) {
        terminateLegacyInstances();
        return true;
    }
    char buf[64] = {0};
    ssize_t r = pread(fd, buf, sizeof(buf) - 1, 0);
    (void)r;
    long otherPid = 0;
    int otherVer = 0;
    std::sscanf(buf, "%ld %d", &otherPid, &otherVer);
    if (otherPid <= 0 || otherVer >= versionToNumber(APP_VERSION)) {
        if (otherPid > 0) kill((pid_t)otherPid, SIGUSR1);
        close(fd);
        return false;
    }
    kill((pid_t)otherPid, SIGTERM); // older KuroCat: replace it
    for (int i = 0; i < 50; ++i) {
        usleep(100 * 1000);
        if (claimLock(fd)) {
            terminateLegacyInstances();
            return true;
        }
    }
    kill((pid_t)otherPid, SIGUSR1);
    close(fd);
    return false;
}

static void releaseSingleInstance() {
    if (g_lockFd >= 0) {
        close(g_lockFd);
        g_lockFd = -1;
    }
}

// MARK: - Launch at Login (Freedesktop XDG Autostart: Ubuntu/Debian/Deepin/统信 UOS/KDE/GNOME)

static std::string getAutostartDir() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0] != '\0') return std::string(xdg) + "/autostart";
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "/tmp") + "/.config/autostart";
}

static std::string getAutostartFilePath() {
    return getAutostartDir() + "/kurocat.desktop";
}

static std::string getSelfExePath() {
    char buf[PATH_MAX] = {0};
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) {
        buf[len] = '\0';
        return std::string(buf);
    }
    return "kurocat";
}

static bool isAutoStartEnabled() {
    return access(getAutostartFilePath().c_str(), F_OK) == 0;
}

static bool setAutoStartEnabled(bool enable) {
    std::string path = getAutostartFilePath();
    if (!enable) {
        std::remove(path.c_str());
        return true;
    }
    std::string dir = getAutostartDir();
    g_mkdir_with_parents(dir.c_str(), 0755);
    std::string exe = getSelfExePath();
    std::ofstream f(path);
    if (!f.is_open()) return false;
    f << "[Desktop Entry]\n"
      << "Type=Application\n"
      << "Name=KuroCat\n"
      << "Name[zh_CN]=KuroCat 黑猫桌宠\n"
      << "Name[ru]=KuroCat — питомец-котик\n"
      << "Comment=Native desktop keyboard & mouse cat pet\n"
      << "Comment[ru]=Котик на рабочем столе, который реагирует на клавиатуру и мышь\n"
      << "Exec=\"" << exe << "\"\n"
      << "Icon=kurocat\n"
      << "Terminal=false\n"
      << "X-GNOME-Autostart-enabled=true\n";
    return f.good();
}

static const SkinSpec& activeSkin(const LinuxApp& app);

static void updateInputShape(LinuxApp& app) {
    if (!app.window || !gtk_widget_get_realized(app.window)) return;
    if (app.settings.isEditMode) {
        gtk_widget_input_shape_combine_region(app.window, nullptr);
        return;
    }
    if ((app.settings.fullClickThrough && !app.clickThroughTemporarilyUnlocked)
        || (app.settings.obsCaptureMode > 0 && app.settings.obsHideDesktop)) {
        cairo_region_t* empty = cairo_region_create();
        gtk_widget_input_shape_combine_region(app.window, empty);
        cairo_region_destroy(empty);
        return;
    }

    // Smart per-area input mask: transparent corners pass clicks straight through,
    // while the cat head/body & mini keyboard remain interactive for petting, dragging & right-click!
    float s = app.settings.scale;
    cairo_region_t* reg = cairo_region_create();
    if (std::fabs(app.settings.rotationDeg) > 1.0f) {
        cairo_rectangle_int_t rotBox = { (int)(28 * s), (int)(24 * s), (int)(304 * s), (int)(272 * s) };
        cairo_region_union_rectangle(reg, &rotBox);
    } else if (activeSkin(app).renderStyle == SkinRenderStyle::Douni || activeSkin(app).renderStyle == SkinRenderStyle::Beagle) {
        int headX = app.settings.flipHorizontal ? (int)(32 * s) : (int)(168 * s);
        cairo_rectangle_int_t headBox = { headX, (int)(64 * s), (int)(160 * s), (int)(120 * s) };
        cairo_rectangle_int_t bodyBox = { (int)(20 * s), (int)(116 * s), (int)(320 * s), (int)(168 * s) };
        cairo_region_union_rectangle(reg, &headBox);
        cairo_region_union_rectangle(reg, &bodyBox);
    } else {
        cairo_rectangle_int_t catBox = {
            (int)(128 * s), (int)(72 * s), (int)(116 * s), (int)(172 * s)
        };
        cairo_rectangle_int_t kbBox = {
            (int)(56 * s), (int)(230 * s), (int)(242 * s), (int)(72 * s)
        };
        cairo_region_union_rectangle(reg, &catBox);
        if (app.physics.holdsGamepad() && activeSkin(app).supportsGamepad()) {
            float x = app.settings.flipHorizontal ? CatPhysics::CanvasWidth - kurorig::SeatX : kurorig::SeatX;
            constexpr float padding = 10.0f; // breathing and body shift
            cairo_rectangle_int_t gamepadBox = {
                (int)((x - kurorig::GamepadHitHalfWidth - padding) * s),
                (int)((kurorig::GamepadCenterY + kurorig::GamepadHitTop - padding) * s),
                (int)((2 * (kurorig::GamepadHitHalfWidth + padding)) * s),
                (int)((kurorig::GamepadHitBottom - kurorig::GamepadHitTop + 2 * padding) * s)
            };
            cairo_region_union_rectangle(reg, &gamepadBox);
        } else {
            cairo_region_union_rectangle(reg, &kbBox);
        }
    }
    gtk_widget_input_shape_combine_region(app.window, reg);
    cairo_region_destroy(reg);
}

static void applyOBSMode(LinuxApp& app) {
    if (!app.window) return;
    bool obsOn = (app.settings.obsCaptureMode > 0);
    bool hideDesk = (obsOn && app.settings.obsHideDesktop);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(app.window), !obsOn);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(app.window), !obsOn);
    if (hideDesk) {
        if (!app.hasSavedObsPos) {
            gtk_window_get_position(GTK_WINDOW(app.window), &app.savedObsPosX, &app.savedObsPosY);
            app.hasSavedObsPos = true;
        }
        gtk_window_set_keep_above(GTK_WINDOW(app.window), FALSE);
        gtk_window_set_keep_below(GTK_WINDOW(app.window), TRUE);
        if (GdkWindow* gw = gtk_widget_get_window(app.window)) gdk_window_lower(gw);
        gtk_window_move(GTK_WINDOW(app.window), -10000, -10000);
        if (app.isVisible) gtk_widget_show(app.window);
    } else {
        gtk_window_set_keep_below(GTK_WINDOW(app.window), FALSE);
        gtk_window_set_keep_above(GTK_WINDOW(app.window), app.settings.alwaysOnTop ? TRUE : FALSE);
        if (app.hasSavedObsPos) {
            gtk_window_move(GTK_WINDOW(app.window), app.savedObsPosX, app.savedObsPosY);
            app.hasSavedObsPos = false;
        }
    }
    updateInputShape(app);
    gtk_widget_queue_draw(app.drawArea);
}

static bool isOtherWindowFullscreen(LinuxApp& app) {
    GdkDisplay* gdkDpy = gdk_display_get_default();
    if (!gdkDpy || !GDK_IS_X11_DISPLAY(gdkDpy)) return false;
    Display* dpy = gdk_x11_display_get_xdisplay(gdkDpy);
    if (!dpy) return false;
    static Atom netActive = 0;
    static Atom netWmState = 0;
    static Atom netWmFs = 0;
    if (!netActive) netActive = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", True);
    if (!netWmState) netWmState = XInternAtom(dpy, "_NET_WM_STATE", True);
    if (!netWmFs) netWmFs = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", True);
    if (!netActive || !netWmState || !netWmFs) return false;

    Atom actualType = 0;
    int actualFmt = 0;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char* prop = nullptr;
    if (XGetWindowProperty(dpy, DefaultRootWindow(dpy), netActive, 0, 1, False, XA_WINDOW,
                           &actualType, &actualFmt, &nitems, &bytesAfter, &prop) != Success || !prop || nitems == 0) {
        if (prop) XFree(prop);
        return false;
    }
    Window activeWin = *(Window*)prop;
    XFree(prop);
    if (!activeWin) return false;
    if (app.window) {
        if (GdkWindow* gw = gtk_widget_get_window(app.window)) {
            if (GDK_IS_X11_WINDOW(gw) && activeWin == gdk_x11_window_get_xid(gw)) return false;
        }
    }

    Atom stType = 0;
    int stFmt = 0;
    unsigned long stItems = 0, stAfter = 0;
    unsigned char* stProp = nullptr;
    if (XGetWindowProperty(dpy, activeWin, netWmState, 0, 32, False, XA_ATOM,
                           &stType, &stFmt, &stItems, &stAfter, &stProp) != Success || !stProp) {
        return false;
    }
    bool isFs = false;
    Atom* atoms = (Atom*)stProp;
    for (unsigned long i = 0; i < stItems; ++i) {
        if (atoms[i] == netWmFs) { isFs = true; break; }
    }
    XFree(stProp);
    return isFs;
}

static void getDefaultOrigin(int w, int h, int& outX, int& outY) {
    GdkDisplay* dpy = gdk_display_get_default();
    GdkMonitor* mon = dpy ? gdk_display_get_primary_monitor(dpy) : nullptr;
    if (!mon && dpy) mon = gdk_display_get_monitor(dpy, 0);
    GdkRectangle geo = { 0, 0, 1440, 900 };
    if (mon) gdk_monitor_get_workarea(mon, &geo);
    outX = geo.x + geo.width - w - 24;
    outY = geo.y + geo.height - h - 16;
}

static void applyWindowScaleAndPos(LinuxApp& app, bool anchorBottomCenter) {
    int newW = (int)std::round(CatPhysics::CanvasWidth * app.settings.scale);
    int newH = (int)std::round(CatPhysics::CanvasHeight * app.settings.scale);

    int x = app.settings.posX;
    int y = app.settings.posY;
    if (anchorBottomCenter && app.window) {
        int oldX = 0, oldY = 0, oldW = 0, oldH = 0;
        gtk_window_get_position(GTK_WINDOW(app.window), &oldX, &oldY);
        gtk_window_get_size(GTK_WINDOW(app.window), &oldW, &oldH);
        x = oldX + oldW / 2 - newW / 2;
        y = oldY + oldH - newH;
    } else if (x == -99999 || y == -99999) {
        getDefaultOrigin(newW, newH, x, y);
    }

    app.settings.posX = x;
    app.settings.posY = y;
    gtk_window_resize(GTK_WINDOW(app.window), newW, newH);
    gtk_window_move(GTK_WINDOW(app.window), x, y);
    gtk_window_set_keep_above(GTK_WINDOW(app.window), app.settings.alwaysOnTop ? TRUE : FALSE);
    updateInputShape(app);
    app.settings.save();
}

static void openUrlInBrowser(const std::string& url) {
    pid_t pid = fork();
    if (pid == 0) {
        execlp("xdg-open", "xdg-open", url.c_str(), nullptr);
        _exit(127);
    }
}

struct LinuxUpdateResult {
    bool ok = false;
    bool manual = false;
    bool hasUpdate = false;
    std::string latestTag;
    std::string releaseUrl;
    std::string notesZh;
    std::string notesEn;
    std::string notes;
    std::string sha256;
    std::string githubPath;
    std::string mirrorPath;
};

static void appendUtf8CodePoint(std::string& out, unsigned int cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

static bool parseHex4(const std::string& s, size_t pos, unsigned int& val) {
    if (pos + 4 > s.size()) return false;
    unsigned int acc = 0;
    for (size_t i = 0; i < 4; ++i) {
        char c = s[pos + i];
        acc <<= 4;
        if (c >= '0' && c <= '9') acc |= static_cast<unsigned int>(c - '0');
        else if (c >= 'a' && c <= 'f') acc |= static_cast<unsigned int>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') acc |= static_cast<unsigned int>(c - 'A' + 10);
        else return false;
    }
    val = acc;
    return true;
}

static std::string extractJsonField(const std::string& json, const char* fieldName) {
    std::string key = std::string("\"") + fieldName + "\"";
    auto isWs = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r';
    };
    size_t searchPos = 0;
    while (true) {
        size_t pos = json.find(key, searchPos);
        if (pos == std::string::npos) return "";
        searchPos = pos + key.size();
        size_t i = searchPos;
        while (i < json.size() && isWs(json[i])) ++i;
        if (i >= json.size() || json[i] != ':') continue;
        ++i;
        while (i < json.size() && isWs(json[i])) ++i;
        if (i >= json.size() || json[i] != '"') return "";
        ++i;

        std::string out;
        while (i < json.size()) {
            char c = json[i++];
            if (c == '"') return out;
            if (c == '\\') {
                if (i >= json.size()) break;
                char esc = json[i++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned int u1 = 0;
                        if (parseHex4(json, i, u1)) {
                            i += 4;
                            if (u1 >= 0xD800u && u1 <= 0xDBFFu &&
                                i + 6 <= json.size() && json[i] == '\\' && json[i + 1] == 'u') {
                                unsigned int u2 = 0;
                                if (parseHex4(json, i + 2, u2) && u2 >= 0xDC00u && u2 <= 0xDFFFu) {
                                    i += 6;
                                    unsigned int cp = 0x10000u + (((u1 - 0xD800u) << 10) | (u2 - 0xDC00u));
                                    appendUtf8CodePoint(out, cp);
                                    break;
                                }
                            }
                            appendUtf8CodePoint(out, u1);
                        }
                        break;
                    }
                    default:
                        out.push_back(esc);
                        break;
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }
}

static std::string extractFirstJsonField(const std::string& json, std::initializer_list<const char*> keys) {
    for (const char* k : keys) {
        std::string v = extractJsonField(json, k);
        if (!v.empty()) return v;
    }
    return "";
}

static std::string formatReleaseNotes(const std::string& raw) {
    if (raw.empty()) return "";
    std::string norm;
    norm.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (c == '\r') {
            norm.push_back('\n');
            if (i + 1 < raw.size() && raw[i + 1] == '\n') ++i;
        } else {
            norm.push_back(c);
        }
    }
    auto isSpace = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r';
    };
    size_t start = 0;
    while (start < norm.size() && isSpace(norm[start])) ++start;
    size_t end = norm.size();
    while (end > start && isSpace(norm[end - 1])) --end;
    if (start >= end) return "";
    norm = norm.substr(start, end - start);

    const int maxLines = 16;
    const size_t maxBytes = 1200;
    int lineCount = 1;
    bool truncated = false;
    size_t cutPos = norm.size();
    for (size_t i = 0; i < norm.size(); ++i) {
        if (i >= maxBytes) {
            cutPos = i;
            // Back up to avoid splitting a multi-byte UTF-8 sequence.
            while (cutPos > 0 && (static_cast<unsigned char>(norm[cutPos]) & 0xC0u) == 0x80u) {
                --cutPos;
            }
            truncated = true;
            break;
        }
        if (norm[i] == '\n') {
            if (lineCount >= maxLines) {
                cutPos = i;
                truncated = true;
                break;
            }
            ++lineCount;
        }
    }
    std::string clamped = norm.substr(0, cutPos);
    while (!clamped.empty() && isSpace(clamped.back())) clamped.pop_back();
    if (truncated) clamped += "…";
    return clamped;
}

static bool isSemVerNewer(const std::string& lhs, const std::string& rhs) {
    auto parse = [](const std::string& v) {
        std::vector<int> parts;
        size_t i = 0;
        while (i < v.size() && (v[i] == 'v' || v[i] == 'V' || v[i] == ' ')) i++;
        int cur = 0; bool inNum = false;
        for (; i < v.size(); ++i) {
            if (v[i] >= '0' && v[i] <= '9') { cur = cur * 10 + (v[i] - '0'); inNum = true; }
            else if (v[i] == '.') { parts.push_back(inNum ? cur : 0); cur = 0; inNum = false; }
            else break;
        }
        if (inNum) parts.push_back(cur);
        return parts;
    };
    auto a = parse(lhs), b = parse(rhs);
    size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        int va = i < a.size() ? a[i] : 0;
        int vb = i < b.size() ? b[i] : 0;
        if (va != vb) return va > vb;
    }
    return false;
}

static std::string extractVersionFromHtml(const std::string& html) {
    auto parseVerAt = [&](size_t pos) -> std::string {
        if (pos >= html.size() || (html[pos] != 'v' && html[pos] != 'V')) return "";
        size_t i = pos + 1;
        int dots = 0;
        std::string ver = "v";
        while (i < html.size()) {
            char c = html[i];
            if (c >= '0' && c <= '9') { ver.push_back(c); }
            else if (c == '.') { dots++; ver.push_back(c); }
            else break;
            i++;
        }
        return (dots >= 2 && ver.size() > 5) ? ver : "";
    };

    size_t mPos = html.find("已发布");
    if (mPos != std::string::npos) {
        size_t searchStart = (mPos > 32) ? (mPos - 32) : 0;
        for (size_t i = mPos; i > searchStart; --i) {
            if (html[i - 1] == 'v' || html[i - 1] == 'V') {
                std::string v = parseVerAt(i - 1);
                if (!v.empty()) return v;
            }
        }
    }
    size_t vPos = html.find("版本 ");
    if (vPos != std::string::npos) {
        std::string v = parseVerAt(vPos + 7);
        if (!v.empty()) return v;
    }
    return "";
}

static std::string fetchUrlBody(const char* url) {
    // Constant URLs only (no user/remote input), so plain single quotes are safe here.
    std::string cmd = std::string("curl -fsSL --max-time 8 -A KuroCat/") + APP_VERSION +
        " -H 'Accept: application/vnd.github+json' '" + url +
        "' 2>/dev/null || wget -qO- --timeout=8 --header='Accept: application/vnd.github+json' '" + url + "' 2>/dev/null";
    std::string body;
    if (FILE* fp = popen(cmd.c_str(), "r")) {
        char buf[1024];
        while (size_t n = std::fread(buf, 1, sizeof(buf), fp)) body.append(buf, n);
        pclose(fp);
    }
    return body;
}

static void startInAppUpdate();

static void startAsyncUpdateCheck(bool manual, int delayMs = 0) {
    if (g_app) {
        if (g_app->isCheckingUpdates) {
            if (manual) g_app->pendingManualUpdateCheck = true;
            return;
        }
        g_app->isCheckingUpdates = true;
        g_app->pendingManualUpdateCheck = manual;
    }
    std::thread([manual, delayMs]() {
        if (delayMs > 0) usleep((useconds_t)delayMs * 1000);
        auto* res = new LinuxUpdateResult();
        res->manual = manual;

        // Release notes are display-only text from the mirror's version.json (they never decide what
        // gets installed), so they are shown whichever source supplied the version below.
        std::string mirrorBody = fetchUrlBody("https://kurocat-download.app.workbuddy.host/version.json?sharecode=JVAABIVZ7L");
        res->notesZh = extractFirstJsonField(mirrorBody, { "changelog_zh", "notes_zh" });
        res->notesEn = extractFirstJsonField(mirrorBody, { "changelog_en", "notes_en" });
        res->notes = extractFirstJsonField(mirrorBody, { "changelog", "notes", "release_notes", "body" });

        // 1) GitHub Releases: version + the SHA-256 digest GitHub computed for our asset.
        std::string apiUrl = std::string("https://") + kuro_update::GITHUB_API_HOST + kuro_update::GITHUB_API_LATEST_PATH;
        kuro_update::ReleaseAsset rel = kuro_update::parseGitHubRelease(fetchUrlBody(apiUrl.c_str()), UPDATE_ASSET_NAME);
        if (rel.ok) {
            res->ok = true;
            res->latestTag = rel.tag;
            res->releaseUrl = rel.pageUrl;
            res->hasUpdate = isSemVerNewer(rel.tag, APP_VERSION);
            if (rel.verifiable) {
                res->sha256 = rel.sha256;
                res->githubPath = rel.githubPath;
                res->mirrorPath = rel.mirrorPath;
            }
            // Notes in the mirror's version.json may describe a different release than GitHub's latest.
            if (extractJsonField(mirrorBody, "tag_name") != rel.tag) {
                res->notesZh.clear();
                res->notesEn.clear();
                res->notes.clear();
            }
        } else {
            // 2) GitHub unreachable (common in mainland China): the mirror may still tell us a newer
            //    version exists, but without a GitHub digest we only offer the download page.
            std::string tag = extractJsonField(mirrorBody, "tag_name");
            if (tag.empty()) {
                tag = extractVersionFromHtml(fetchUrlBody(UPDATE_MIRROR_PAGE_URL));
                res->notesZh.clear();
                res->notesEn.clear();
                res->notes.clear();
            }
            if (kuro_update::isSafeVersionTag(tag)) {
                res->ok = true;
                res->latestTag = tag;
                res->releaseUrl = UPDATE_MIRROR_PAGE_URL;
                res->hasUpdate = isSemVerNewer(tag, APP_VERSION);
            }
        }

        g_idle_add(+[](gpointer data) -> gboolean {
            auto* r = static_cast<LinuxUpdateResult*>(data);
            bool isManual = r->manual;
            if (g_app) {
                isManual = isManual || g_app->pendingManualUpdateCheck;
                g_app->isCheckingUpdates = false;
                g_app->pendingManualUpdateCheck = false;
            }
            if (g_app && r->ok && r->hasUpdate) {
                g_app->availableUpdateVersion = r->latestTag;
                g_app->availableUpdateUrl = r->releaseUrl;
                g_app->availableUpdateSha256 = r->sha256;
                g_app->availableUpdateGithubPath = r->githubPath;
                g_app->availableUpdateMirrorPath = r->mirrorPath;
                if (!isManual && g_app->settings.suppressAutoUpdatePrompt) {
                    delete r;
                    return G_SOURCE_REMOVE;
                }
                // No Russian notes are published; Russian falls back to the English notes.
                const std::string& rawNotes = (kuro_i18n::currentLanguage() != kuro_i18n::LANG_ZH)
                    ? (!r->notesEn.empty() ? r->notesEn : (!r->notes.empty() ? r->notes : r->notesZh))
                    : (!r->notesZh.empty() ? r->notesZh : (!r->notes.empty() ? r->notes : r->notesEn));
                std::string releaseNotes = formatReleaseNotes(rawNotes);
                std::string notesBlock = releaseNotes.empty()
                    ? std::string("")
                    : (T("\n\n更新内容：\n", "\n\nWhat's New:\n", "\n\nЧто нового:\n") + releaseNotes);
                const std::string cur = std::string("v") + APP_VERSION;
                std::string secondary = TS(
                    "当前版本：" + cur + "\n最新版本：" + r->latestTag + notesBlock
                        + "\n\n点击「立即更新」将在后台自动下载并重启。\n点击「暂不更新」后续将不再自动弹窗提醒（随时可在右键菜单点击「检查更新」）。",
                    "Current version: " + cur + "\nLatest version: " + r->latestTag + notesBlock
                        + "\n\nClick \"Update Now\" to download and restart automatically.\nClick \"Later\" to stop automatic prompts (you can still check manually from the menu).",
                    "Текущая версия: " + cur + "\nНовая версия: " + r->latestTag + notesBlock
                        + "\n\nНажмите «Обновить сейчас», чтобы скачать обновление и автоматически перезапустить программу.\nНажмите «Не сейчас», чтобы больше не показывать автоматические напоминания (проверить вручную можно через меню).");
                if (!kuro_update::isLowerHex64(r->sha256)) {
                    // GitHub (the source of the checksum) was unreachable: "Update Now" only opens the download page.
                    secondary += T("\n\n暂时无法连接 GitHub 校验更新包，不能自动安装；点击「立即更新」将打开下载页。",
                                   "\n\nAutomatic install is unavailable right now because the update could not be verified against GitHub. \"Update Now\" will open the download page instead.",
                                   "\n\nСейчас не удаётся проверить обновление через GitHub, поэтому автоматическая установка недоступна. «Обновить сейчас» откроет страницу загрузки.");
                }
                GtkWidget* dlg = gtk_message_dialog_new(
                    nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_NONE,
                    T("发现 KuroCat 新版本 %s", "New KuroCat %s Available", "Доступна новая версия KuroCat %s"), r->latestTag.c_str());
                gtk_message_dialog_format_secondary_text(
                    GTK_MESSAGE_DIALOG(dlg), "%s", secondary.c_str());
                gtk_dialog_add_button(GTK_DIALOG(dlg), T("立即更新", "Update Now", "Обновить сейчас"), GTK_RESPONSE_YES);
                gtk_dialog_add_button(GTK_DIALOG(dlg), T("暂不更新", "Later", "Не сейчас"), GTK_RESPONSE_NO);
                int resp = gtk_dialog_run(GTK_DIALOG(dlg));
                gtk_widget_destroy(dlg);
                if (resp == GTK_RESPONSE_YES) {
                    g_app->settings.suppressAutoUpdatePrompt = false;
                    g_app->settings.save();
                    startInAppUpdate();
                } else if (resp == GTK_RESPONSE_NO) {
                    g_app->settings.suppressAutoUpdatePrompt = true;
                    g_app->settings.save();
                }
            } else if (isManual) {
                GtkWidget* dlg = gtk_message_dialog_new(
                    nullptr, GTK_DIALOG_MODAL,
                    r->ok ? GTK_MESSAGE_INFO : GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
                    "%s",
                    r->ok
                        ? T("已是最新版本", "You Are Up to Date", "У вас последняя версия")
                        : T("检查更新失败", "Unable to Check for Updates", "Не удалось проверить обновления"));
                gtk_message_dialog_format_secondary_text(
                    GTK_MESSAGE_DIALOG(dlg),
                    "%s",
                    r->ok
                        ? T("当前版本已是最新版本。", "Current version is already the latest version.", "Это последняя версия.")
                        : T("无法连接到更新服务器，请稍后重试或检查网络连接。", "Could not reach the update server. Please check your network connection and try again later.", "Не удалось связаться с сервером обновлений. Проверьте подключение к сети и попробуйте позже."));
                gtk_dialog_run(GTK_DIALOG(dlg));
                gtk_widget_destroy(dlg);
            }
            delete r;
            return G_SOURCE_REMOVE;
        }, res);
    }).detach();
}

static std::string shQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

/// Writes a per-user launcher (~/.local/share/applications overrides /usr/share/applications for
/// the same file name) so the app menu starts the per-user copy after a password-free update.
static void writeUserDesktopEntry(const std::string& exePath) {
    std::string dir = homeDir() + "/.local/share/applications";
    g_mkdir_with_parents(dir.c_str(), 0755);
    std::ofstream f(dir + "/kurocat.desktop");
    if (!f.is_open()) return;
    f << "[Desktop Entry]\n"
      << "Name=KuroCat\n"
      << "Name[zh_CN]=KuroCat 黑猫键盘桌宠\n"
      << "Comment=Full-state keyboard & mouse desktop cat pet\n"
      << "Comment[zh_CN]=打字/游戏全状态监听键盘小黑猫桌宠\n"
      << "Name[ru]=KuroCat — питомец-котик\n"
      << "Comment[ru]=Котик на рабочем столе, который реагирует на клавиатуру и мышь в работе и играх\n"
      << "Exec=\"" << exePath << "\"\n"
      << "Icon=kurocat\n"
      << "Terminal=false\n"
      << "Type=Application\n"
      << "Categories=Utility;Amusement;\n"
      << "StartupNotify=false\n";
}

static void startInAppUpdate() {
    if (!g_app || g_app->isUpdating) return;
    if (!kuro_update::isLowerHex64(g_app->availableUpdateSha256) || g_app->availableUpdateGithubPath.empty()) {
        // No GitHub-published checksum for this release: never install unverified bytes.
        openUrlInBrowser(g_app->availableUpdateUrl.empty() ? UPDATE_PAGE_URL : g_app->availableUpdateUrl);
        return;
    }
    g_app->isUpdating = true;
    const std::string expectedSha = g_app->availableUpdateSha256;
    const std::string githubUrl = std::string("https://") + kuro_update::GITHUB_HOST + g_app->availableUpdateGithubPath;
    const std::string mirrorUrl = std::string("https://") + kuro_update::MIRROR_HOST + g_app->availableUpdateMirrorPath;

    std::thread([expectedSha, githubUrl, mirrorUrl]() {
        bool ok = false;
        char exeBuf[PATH_MAX] = {};
        ssize_t exeLen = readlink("/proc/self/exe", exeBuf, sizeof(exeBuf) - 1);
        std::string exePath = (exeLen > 0) ? std::string(exeBuf, exeLen) : "";
        const std::string deletedSuffix = " (deleted)"; // binary replaced on disk while running (e.g. .deb upgrade)
        if (exePath.size() > deletedSuffix.size() &&
            exePath.compare(exePath.size() - deletedSuffix.size(), deletedSuffix.size(), deletedSuffix) == 0) {
            exePath.erase(exePath.size() - deletedSuffix.size());
        }
        std::string targetPath = exePath;

        std::string workDir = "/tmp/kurocat_upd_" + std::to_string((long)getpid());
        std::string tarPath = workDir + "/update.tar.gz";
        std::string newBin = workDir + "/kurocat";

        if (!exePath.empty()) {
            // Try GitHub first, then the mirror; accept whichever download matches GitHub's SHA-256.
            bool verified = false;
            std::string mk = "rm -rf " + shQuote(workDir) + " && mkdir -p " + shQuote(workDir);
            if (std::system(mk.c_str()) == 0) {
                for (const std::string& src : { githubUrl, mirrorUrl }) {
                    std::string dl = "rm -f " + shQuote(tarPath) + " && (curl -fsSL --proto '=https' --max-time 120 -o " + shQuote(tarPath) +
                        " " + shQuote(src) + " 2>/dev/null || wget -qO " + shQuote(tarPath) + " --https-only --timeout=120 " + shQuote(src) + " 2>/dev/null)";
                    if (std::system(dl.c_str()) != 0) continue;
                    if (kuro_update::digestsMatch(kuro_update::sha256FileHex(tarPath.c_str()), expectedSha)) {
                        verified = true;
                        break;
                    }
                    std::fprintf(stderr, "[KuroCat] Update from %s rejected: SHA-256 mismatch\n", src.c_str());
                }
            }
            std::string untar = "tar -xzf " + shQuote(tarPath) + " -C " + shQuote(workDir) + " --no-same-owner";
            if (verified && std::system(untar.c_str()) == 0) {
                struct stat st{};
                if (stat(newBin.c_str(), &st) == 0 && st.st_size > 10000) {
                    size_t slash = exePath.rfind('/');
                    std::string exeDir = (slash != std::string::npos) ? exePath.substr(0, slash) : ".";
                    bool perUser = (access(exeDir.c_str(), W_OK) != 0);
                    if (perUser) {
                        // System-wide install (.deb in /usr/bin): previously this asked for the login
                        // password via pkexec. Install for this user instead — no password needed —
                        // and redirectToNewestInstalledCopy() makes every launcher pick it up.
                        targetPath = userLocalBinPath();
                    }
                    std::string targetDir = targetPath.substr(0, targetPath.rfind('/'));
                    std::string tmpTarget = targetPath + ".new";
                    std::string installCmd = "mkdir -p " + shQuote(targetDir) +
                        " && cp -f " + shQuote(newBin) + " " + shQuote(tmpTarget) +
                        " && chmod 755 " + shQuote(tmpTarget) +
                        " && mv -f " + shQuote(tmpTarget) + " " + shQuote(targetPath);
                    if (std::system(installCmd.c_str()) == 0) {
                        ok = true;
                        if (perUser) {
                            writeUserDesktopEntry(targetPath);
                            std::string iconDir = homeDir() + "/.local/share/icons/hicolor/scalable/apps";
                            std::string iconCmd = "[ -f " + shQuote(workDir + "/kurocat.svg") + " ] && mkdir -p " + shQuote(iconDir) +
                                " && cp -f " + shQuote(workDir + "/kurocat.svg") + " " + shQuote(iconDir + "/kurocat.svg");
                            (void)std::system(iconCmd.c_str());
                        }
                    }
                }
            }
        }
        std::string cleanupCmd = "rm -rf " + shQuote(workDir);
        (void)std::system(cleanupCmd.c_str());

        auto* res = new std::pair<bool, std::string>(ok, targetPath);
        g_idle_add(+[](gpointer data) -> gboolean {
            auto* p = static_cast<std::pair<bool, std::string>*>(data);
            if (g_app) g_app->isUpdating = false;
            if (p->first && !p->second.empty()) {
                // Hand the single-instance lock to the new binary before it starts.
                releaseSingleInstance();
                pid_t pid = fork();
                if (pid == 0) {
                    execl(p->second.c_str(), p->second.c_str(), nullptr);
                    _exit(127);
                }
                if (pid > 0) {
                    gtk_main_quit();
                } else {
                    acquireSingleInstance();
                    GtkWidget* dlg = gtk_message_dialog_new(
                        nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
                        "%s", T("重启失败", "Restart failed", "Не удалось перезапустить"));
                    gtk_message_dialog_format_secondary_text(
                        GTK_MESSAGE_DIALOG(dlg),
                        T("新版本已安装到 %s，请手动重启 KuroCat。", "The new version was installed to %s. Please restart KuroCat manually.", "Новая версия установлена в %s. Перезапустите KuroCat вручную."), p->second.c_str());
                    gtk_dialog_run(GTK_DIALOG(dlg));
                    gtk_widget_destroy(dlg);
                }
            } else {
                GtkWidget* dlg = gtk_message_dialog_new(
                    nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO,
                    "%s", T("自动更新失败", "Automatic update failed", "Не удалось обновить автоматически"));
                gtk_message_dialog_format_secondary_text(
                    GTK_MESSAGE_DIALOG(dlg), "%s",
                    T("自动下载、校验或替换安装包失败，是否打开下载页手动下载？",
                      "Something went wrong while downloading, verifying or replacing the app. Open the download page to update manually?",
                      "Не удалось скачать, проверить или заменить программу. Открыть страницу загрузки, чтобы обновить вручную?"));
                int resp = gtk_dialog_run(GTK_DIALOG(dlg));
                gtk_widget_destroy(dlg);
                if (resp == GTK_RESPONSE_YES) {
                    std::string url = (g_app && !g_app->availableUpdateUrl.empty())
                        ? g_app->availableUpdateUrl : UPDATE_PAGE_URL;
                    openUrlInBrowser(url);
                }
            }
            delete p;
            return G_SOURCE_REMOVE;
        }, res);
    }).detach();
}

static GdkPixbuf* createCatTrayPixbuf() {
    constexpr int sz = 32;
    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sz, sz);
    cairo_t* cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    // Matte black cat head silhouette
    cairo_set_source_rgba(cr, 0.085, 0.085, 0.10, 1.0);
    cairo_move_to(cr, 4, 15); cairo_line_to(cr, 6, 3); cairo_line_to(cr, 14, 11); cairo_close_path(cr); cairo_fill(cr);
    cairo_move_to(cr, 28, 15); cairo_line_to(cr, 26, 3); cairo_line_to(cr, 18, 11); cairo_close_path(cr); cairo_fill(cr);
    cairo_save(cr); cairo_translate(cr, 16, 18.5); cairo_scale(cr, 12.0, 10.5); cairo_arc(cr, 0, 0, 1.0, 0, 6.2832); cairo_restore(cr); cairo_fill(cr);

    // Chartreuse glowing eyes
    cairo_set_source_rgba(cr, 0.79, 0.95, 0.25, 1.0);
    cairo_save(cr); cairo_translate(cr, 11.5, 17.2); cairo_scale(cr, 3.0, 2.6); cairo_arc(cr, 0, 0, 1.0, 0, 6.2832); cairo_restore(cr); cairo_fill(cr);
    cairo_save(cr); cairo_translate(cr, 20.5, 17.2); cairo_scale(cr, 3.0, 2.6); cairo_arc(cr, 0, 0, 1.0, 0, 6.2832); cairo_restore(cr); cairo_fill(cr);

    cairo_set_source_rgba(cr, 0.08, 0.08, 0.10, 1.0);
    cairo_save(cr); cairo_translate(cr, 11.5, 17.2); cairo_scale(cr, 0.9, 1.9); cairo_arc(cr, 0, 0, 1.0, 0, 6.2832); cairo_restore(cr); cairo_fill(cr);
    cairo_save(cr); cairo_translate(cr, 20.5, 17.2); cairo_scale(cr, 0.9, 1.9); cairo_arc(cr, 0, 0, 1.0, 0, 6.2832); cairo_restore(cr); cairo_fill(cr);

    GdkPixbuf* pb = gdk_pixbuf_get_from_surface(surf, 0, 0, sz, sz);
    cairo_destroy(cr);
    cairo_surface_destroy(surf);
    return pb;
}

// MARK: - Skins (built-in coats + imported .kurocat files)

static const SkinSpec& activeSkin(const LinuxApp& app) {
    if (!app.settings.customSkin.empty())
        if (const SkinSpec* s = app.skins.find(app.settings.customSkin)) return *s;
    return builtInSkin(app.settings.coatTheme);
}

static KeyboardSkinSpec activeKeyboardSkin(const LinuxApp& app) {
    if (!app.settings.customKeyboard.empty())
        if (const KeyboardSkinSpec* s = app.kbLibrary.find(app.settings.customKeyboard)) return *s;
    return KeyboardSkinSpec::builtInTheme((int)app.settings.keyboardTheme);
}

static bool hasSuffixCI(const std::string& s, const char* suffix) {
    size_t slen = std::strlen(suffix);
    if (s.size() < slen) return false;
    for (size_t i = 0; i < slen; ++i) {
        if (std::tolower((unsigned char)s[s.size() - slen + i]) != std::tolower((unsigned char)suffix[i])) return false;
    }
    return true;
}

static void showMessage(GtkMessageType type, const char* title, const std::string& detail) {
    GtkWindow* parent = g_app && g_app->dressingRoom ? GTK_WINDOW(g_app->dressingRoom) : nullptr;
    GtkWidget* dlg = gtk_message_dialog_new(parent, GTK_DIALOG_MODAL, type, GTK_BUTTONS_NONE, "%s", title);
    if (!detail.empty()) gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", detail.c_str());
    gtk_dialog_add_button(GTK_DIALOG(dlg), T("知道了", "OK", "Понятно"), GTK_RESPONSE_OK);
    gtk_window_set_title(GTK_WINDOW(dlg), T("KuroCat 换装间", "KuroCat Dressing Room", "Гардероб KuroCat"));
    gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

/// Name shown in the UI. Built-in coats are translated; imported skins keep their author-given name.
static std::string localizedSkinName(const SkinSpec& skin) {
    if (skin.builtIn) {
        if (skin.id == "builtin:0") return T("经典小黑猫", "Classic Black Cat", "Классический чёрный кот");
        if (skin.id == "builtin:1") return T("挖煤暹罗猫", "Siamese Cat", "Сиамский кот");
        if (skin.id == "builtin:2") return T("美短（银虎斑加白）", "Silver Tabby Shorthair", "Серебристый табби с белым");
        if (skin.id == "builtin:3") return T("橘白猫", "Orange & White Cat", "Рыже-белый кот");
        if (skin.id == "builtin:4") return T("呆猫", "Dazed Cat", "Растерянный кот");
        if (skin.id == "builtin:5") return T("狸花猫", "Tabby Cat", "Полосатый кот");
    }
    return skin.name;
}

static void refreshDressingRoom(LinuxApp& app);
static void selectCustomSkin(LinuxApp& app, const std::string& id) {
    app.settings.overrideSkinIris = false;
    app.settings.customSkin = id;
    app.settings.save();
    updateInputShape(app);
    if (app.window) gtk_widget_queue_draw(app.drawArea);
    refreshDressingRoom(app);
}

static void selectCustomKeyboard(LinuxApp& app, const std::string& id) {
    app.settings.customKeyboard = id;
    app.settings.save();
    if (app.window) gtk_widget_queue_draw(app.drawArea);
    refreshDressingRoom(app);
}

// 「换装间」 status line: kind 0 = neutral, 1 = success, 2 = error (colours come from the window CSS).
static void setDressingStatus(LinuxApp& app, const std::string& text, int kind) {
    if (!app.dressingStatus) return;
    gtk_label_set_text(GTK_LABEL(app.dressingStatus), text.c_str());
    GtkStyleContext* sc = gtk_widget_get_style_context(app.dressingStatus);
    gtk_style_context_remove_class(sc, "ok");
    gtk_style_context_remove_class(sc, "err");
    if (kind == 1) gtk_style_context_add_class(sc, "ok");
    if (kind == 2) gtk_style_context_add_class(sc, "err");
}

static void refreshSettingsWindow(LinuxApp& app);

static std::string abbreviatedSkinsDirText() {
    std::string where = SkinLibrary::dir();
    if (const char* home = std::getenv("HOME"); home && home[0] && where.rfind(home, 0) == 0) {
        where = "~" + where.substr(std::strlen(home));
    }
    return where;
}

static void refreshDressingRoom(LinuxApp& app) {
    if (app.dressingSubtitle) {
        const SkinSpec& skin = activeSkin(app);
        gchar* name = g_markup_escape_text(localizedSkinName(skin).c_str(), -1);
        std::string markup = std::string("<span size='small' foreground='#A8998D'>") + T("正在穿", "Now wearing", "Сейчас надет") + "</span>\n"
                             "<span size='large' weight='bold' foreground='#5A4A40'>" + name + "</span>";
        g_free(name);
        if (!skin.author.empty()) {
            gchar* author = g_markup_escape_text(skin.author.c_str(), -1);
            markup += std::string("\n<span size='small' foreground='#A8998D'>") + TS(std::string("作者 ") + author, std::string("by ") + author, std::string("автор: ") + author) + "</span>";
            g_free(author);
        }
        gtk_label_set_markup(GTK_LABEL(app.dressingSubtitle), markup.c_str());
    }
    if (app.dressingFooter) {
        std::string footerText = TS("皮肤独立保存在 " + abbreviatedSkinsDirText() + "（软件更新会自动保留）  ·  右键小猫 → 猫咪皮肤 可切换或备份",
           "Skins are stored separately in " + abbreviatedSkinsDirText() + " (kept across app updates)  ·  Right-click the cat → Cat Skin to switch or back up",
           "Скины хранятся отдельно в " + abbreviatedSkinsDirText() + " (сохраняются при обновлении)  ·  ПКМ по коту → «Скин кота», чтобы сменить или сделать копию");
        gtk_label_set_text(GTK_LABEL(app.dressingFooter), footerText.c_str());
    }
    if (app.dressingPreview) gtk_widget_queue_draw(app.dressingPreview);
    refreshSettingsWindow(app);
}

// Imports one file; returns true on success (and switches to it). Errors are shown in Chinese.
static bool importSkinFile(LinuxApp& app, const std::string& path) {
    std::string id, error;
    if (!app.skins.importFile(path, id, error)) {
        std::string base = path.substr(path.find_last_of('/') + 1);
        // With 换装间 open the red status line explains it in place; a dialog is only for drops onto the cat.
        if (app.dressingRoom) setDressingStatus(app, TS("没能导入「" + base + "」：" + error, "Couldn't import \"" + base + "\": " + error, "Не удалось импортировать «" + base + "»: " + error), 2);
        else showMessage(GTK_MESSAGE_ERROR, T("无法导入这个皮肤", "Couldn't import this skin", "Не удалось импортировать скин"), TS("「" + base + "」：" + error, "\"" + base + "\": " + error, "«" + base + "»: " + error));
        return false;
    }
    selectCustomSkin(app, id);
    const SkinSpec* s = app.skins.find(id);
    const std::string skinName = s ? s->name : std::string(T("新皮肤", "new skin", "новый скин"));
    std::string msg = TS("✓ 已换上「" + skinName + "」", "✓ Now wearing \"" + skinName + "\"", "✓ Надет скин «" + skinName + "»");
    if (s && !s->author.empty()) msg += TS("（作者：" + s->author + "）", " (by " + s->author + ")", " (автор: " + s->author + ")");
    setDressingStatus(app, msg, 1);
    refreshDressingRoom(app);
    return true;
}

// Imports one keyboard skin file (.kurokb / keyboard.json); returns true on success.
static bool importKeyboardSkinFile(LinuxApp& app, const std::string& path) {
    std::string id, error;
    if (!app.kbLibrary.importFile(path, id, error)) {
        std::string base = path.substr(path.find_last_of('/') + 1);
        if (app.dressingRoom) setDressingStatus(app, TS("没能导入键盘皮肤「" + base + "」：" + error, "Couldn't import keyboard skin \"" + base + "\": " + error, "Не удалось импортировать скин клавиатуры «" + base + "»: " + error), 2);
        else showMessage(GTK_MESSAGE_ERROR, T("无法导入这个键盘皮肤", "Failed to import keyboard skin", "Не удалось импортировать скин клавиатуры"), TS("「" + base + "」：" + error, "\"" + base + "\": " + error, "«" + base + "»: " + error));
        return false;
    }
    selectCustomKeyboard(app, id);
    const KeyboardSkinSpec* kb = app.kbLibrary.find(id);
    const std::string kbName = kb ? kb->name : std::string(T("新键盘", "new keyboard", "новая клавиатура"));
    std::string msg = TS("✓ 已换上键盘皮肤「" + kbName + "」", "✓ Now using keyboard skin \"" + kbName + "\"", "✓ Установлен скин клавиатуры «" + kbName + "»");
    if (kb && !kb->author.empty()) msg += TS("（作者：" + kb->author + "）", " (by " + kb->author + ")", " (автор: " + kb->author + ")");
    setDressingStatus(app, msg, 1);
    refreshDressingRoom(app);
    return true;
}

static bool importDroppedFile(LinuxApp& app, const std::string& path, bool strictExt = false) {
    if (KeyboardSkinLibrary::looksLikeKeyboardFile(path)) {
        return importKeyboardSkinFile(app, path);
    }
    if (hasSuffixCI(path, ".kurocat") || !strictExt) {
        return importSkinFile(app, path);
    }
    return false;
}

struct DropBatch {
    gchar** uris = nullptr;
    bool strictExt = false;
};

static void onDragDataReceived(GtkWidget*, GdkDragContext*, gint, gint,
                               GtkSelectionData* data, guint, guint, gpointer userData) {
    gchar** uris = gtk_selection_data_get_uris(data);
    if (!uris) return;
    auto* batch = new DropBatch{ uris, userData != nullptr };
    g_idle_add(+[](gpointer p) -> gboolean {
        auto* b = static_cast<DropBatch*>(p);
        for (int i = 0; b->uris[i] && g_app; ++i) {
            gchar* file = g_filename_from_uri(b->uris[i], nullptr, nullptr);
            if (file) {
                importDroppedFile(*g_app, file, b->strictExt);
                g_free(file);
            }
        }
        g_strfreev(b->uris);
        delete b;
        return G_SOURCE_REMOVE;
    }, batch);
}

// GTK finishes the drop itself (GTK_DEST_DEFAULT_ALL); the import (which may show a modal error
// dialog) runs from an idle callback so the drag source is never left waiting.
static void enableSkinDrop(GtkWidget* widget, bool gtkHighlight = true, bool strictExt = false) {
    gtk_drag_dest_set(widget, gtkHighlight ? GTK_DEST_DEFAULT_ALL : (GtkDestDefaults)(GTK_DEST_DEFAULT_MOTION | GTK_DEST_DEFAULT_DROP),
                      nullptr, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(widget);
    g_signal_connect(widget, "drag-data-received", G_CALLBACK(onDragDataReceived),
                     (gpointer)(intptr_t)(strictExt ? 1 : 0));
}

static void chooseKeyboardSkinFile() {
    GtkWidget* chooser = gtk_file_chooser_dialog_new(
        T("选择键盘皮肤文件 (.kurokb / .json)", "Choose Keyboard Skin (.kurokb / .json)", "Выберите скин клавиатуры (.kurokb / .json)"),
        g_app && g_app->dressingRoom ? GTK_WINDOW(g_app->dressingRoom) : nullptr,
        GTK_FILE_CHOOSER_ACTION_OPEN,
        T("取消", "Cancel", "Отмена"), GTK_RESPONSE_CANCEL,
        T("导入", "Import", "Импорт"), GTK_RESPONSE_ACCEPT, nullptr);
    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, T("KuroCat 键盘皮肤 (*.kurokb, *.json)", "KuroCat Keyboard Skin (*.kurokb, *.json)", "Скин клавиатуры KuroCat (*.kurokb, *.json)"));
    gtk_file_filter_add_pattern(filter, "*.kurokb");
    gtk_file_filter_add_pattern(filter, "*.json");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), filter);
    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        gchar* file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
        gtk_widget_destroy(chooser);
        if (file) { importKeyboardSkinFile(*g_app, file); g_free(file); }
        return;
    }
    gtk_widget_destroy(chooser);
}

static void chooseSkinFile() {
    GtkWidget* chooser = gtk_file_chooser_dialog_new(T("选择 .kurocat 皮肤文件", "Choose a .kurocat Skin File", "Выберите файл скина .kurocat"),
        g_app->dressingRoom ? GTK_WINDOW(g_app->dressingRoom) : nullptr, GTK_FILE_CHOOSER_ACTION_OPEN,
        T("取消", "Cancel", "Отмена"), GTK_RESPONSE_CANCEL, T("导入", "Import", "Импорт"), GTK_RESPONSE_ACCEPT, nullptr);
    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, T("KuroCat 皮肤 (*.kurocat)", "KuroCat Skin (*.kurocat)", "Скин KuroCat (*.kurocat)"));
    gtk_file_filter_add_pattern(filter, "*.kurocat");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), filter);
    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        gchar* file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
        gtk_widget_destroy(chooser);
        if (file) { importSkinFile(*g_app, file); g_free(file); }
        return;
    }
    gtk_widget_destroy(chooser);
}

// MARK: 「换装间」 window (warm cream card UI: live preview of the worn skin, dashed drop zone, pill button)

static void roundedRectPath(cairo_t* cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 1.5 * M_PI);
    cairo_close_path(cr);
}

static void drawPaw(cairo_t* cr, double cx, double cy, double k) {
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, k, k);
    cairo_new_path(cr);
    cairo_save(cr); cairo_translate(cr, 0, 6); cairo_scale(cr, 9.5, 7.8); cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI); cairo_restore(cr);
    cairo_fill(cr);
    const double toes[4][2] = {{-10.5, -5.5}, {-3.8, -11.5}, {3.8, -11.5}, {10.5, -5.5}};
    for (const auto& t : toes) {
        cairo_save(cr); cairo_translate(cr, t[0], t[1]); cairo_scale(cr, 3.7, 4.4); cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI); cairo_restore(cr);
        cairo_fill(cr);
    }
    cairo_restore(cr);
}

static void drawCenteredText(cairo_t* cr, GtkWidget* w, const char* text, const char* font, double cx, double y, double r, double g, double b) {
    PangoLayout* layout = gtk_widget_create_pango_layout(w, text);
    PangoFontDescription* fd = pango_font_description_from_string(font);
    pango_layout_set_font_description(layout, fd);
    int tw = 0, th = 0;
    pango_layout_get_pixel_size(layout, &tw, &th);
    cairo_move_to(cr, cx - tw / 2.0, y);
    cairo_set_source_rgb(cr, r, g, b);
    pango_cairo_show_layout(cr, layout);
    pango_font_description_free(fd);
    g_object_unref(layout);
}

static void showDressingRoom() {
    if (g_app->dressingRoom) { refreshDressingRoom(*g_app); gtk_window_present(GTK_WINDOW(g_app->dressingRoom)); return; }

    static GtkCssProvider* css = nullptr;
    if (!css) {
        css = gtk_css_provider_new();
        gtk_css_provider_load_from_data(css,
            "window.kc-dressing { background-color: #FBF7F0; }"
            ".kc-title { font-size: 21px; font-weight: 800; color: #3B2F2A; }"
            ".kc-subtitle { font-size: 13px; color: #7E6E62; }"
            ".kc-hint { font-size: 11.5px; color: #A8998D; }"
            "button.kc-primary { background-image: none; background-color: #E8964E; border: none; border-radius: 20px;"
            "  padding: 9px 30px; box-shadow: 0 2px 8px rgba(232,150,78,0.35); }"
            "button.kc-primary:hover { background-color: #F0A562; }"
            "button.kc-primary:active { background-color: #D7843E; box-shadow: none; }"
            "button.kc-primary label { color: #FFFFFF; font-weight: 700; font-size: 14px; }"
            ".kc-status { font-size: 12.5px; color: #8A7B70; }"
            ".kc-status.ok { color: #3E8E5A; font-weight: 600; }"
            ".kc-status.err { color: #C2493B; font-weight: 600; }"
            ".kc-footer { font-size: 10.5px; color: #B3A69B; }",
            -1, nullptr);
        // Screen-wide so child labels (e.g. the button's) are styled too; every rule is scoped to kc-* classes.
        gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                                  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }

    GtkWidget* win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    g_app->dressingRoom = win;
    gtk_window_set_title(GTK_WINDOW(win), T("换装间", "Dressing Room", "Гардероб"));
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_CENTER);
    gtk_container_set_border_width(GTK_CONTAINER(win), 22);
    auto style = [](GtkWidget* w, const char* cls) { gtk_style_context_add_class(gtk_widget_get_style_context(w), cls); };
    style(win, "kc-dressing");

    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_container_add(GTK_CONTAINER(win), box);

    // Header: live preview of the worn skin + title
    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    gtk_box_pack_start(GTK_BOX(box), header, FALSE, FALSE, 0);
    GtkWidget* preview = gtk_drawing_area_new();
    gtk_widget_set_size_request(preview, 150, 134);
    g_app->dressingPreview = preview;
    g_signal_connect(preview, "draw", G_CALLBACK((+[](GtkWidget* w, cairo_t* cr, gpointer) -> gboolean {
        double W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
        roundedRectPath(cr, 0.5, 0.5, W - 1, H - 1, 18);
        cairo_set_source_rgb(cr, 0.953, 0.914, 0.863);
        cairo_fill_preserve(cr);
        cairo_clip(cr);
        static CatPhysics pose;   // a calm sitting pose
        pose.time = 0.7f;
        CatSettings settings = g_app->settings;
        settings.showKeyLegends = false;
        settings.isEditMode = false;
        settings.flipHorizontal = false;
        settings.rotationDeg = 0.0f;
        settings.obsCaptureMode = 0;
        cairo_save(cr);
        cairo_scale(cr, W / 290.0, H / 260.0);
        cairo_translate(cr, -40, -36);
        CatRenderer::draw(cr, pose, settings, activeSkin(*g_app), activeKeyboardSkin(*g_app));
        cairo_restore(cr);
        return FALSE;
    })), nullptr);
    gtk_box_pack_start(GTK_BOX(header), preview, FALSE, FALSE, 0);

    GtkWidget* titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_valign(titles, GTK_ALIGN_CENTER);
    GtkWidget* title = gtk_label_new(T("换装间", "Dressing Room", "Гардероб"));
    style(title, "kc-title");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    GtkWidget* subtitle = gtk_label_new("");
    style(subtitle, "kc-subtitle");
    gtk_widget_set_halign(subtitle, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(subtitle), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(subtitle), 20);
    g_app->dressingSubtitle = subtitle;
    GtkWidget* hint = gtk_label_new(T("导入皮肤工坊做好的 .kurocat 文件，\n小猫会立刻换上新毛色。",
                                      "Import a .kurocat file made in the Skin Workshop\nand the cat will wear its new coat right away.",
                                      "Импортируйте файл .kurocat из мастерской скинов —\nкот сразу сменит окрас."));
    style(hint, "kc-hint");
    gtk_widget_set_halign(hint, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(titles), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(titles), subtitle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(titles), hint, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(header), titles, TRUE, TRUE, 0);

    // Drop zone: dashed rounded card with a paw; highlights while a file hovers; click = pick a file
    GtkWidget* drop = gtk_drawing_area_new();
    gtk_widget_set_size_request(drop, 400, 150);
    gtk_widget_add_events(drop, GDK_BUTTON_PRESS_MASK);
    g_app->dressingDrop = drop;
    g_signal_connect(drop, "draw", G_CALLBACK((+[](GtkWidget* w, cairo_t* cr, gpointer) -> gboolean {
        double W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
        bool hover = g_app->dropHover;
        roundedRectPath(cr, 1.5, 1.5, W - 3, H - 3, 16);
        if (hover) cairo_set_source_rgb(cr, 1.0, 0.945, 0.886); else cairo_set_source_rgb(cr, 1.0, 0.992, 0.976);
        cairo_fill_preserve(cr);
        double dash[2] = {7, 5};
        cairo_set_dash(cr, dash, hover ? 0 : 2, 0);
        cairo_set_line_width(cr, hover ? 2.4 : 2.0);
        if (hover) cairo_set_source_rgb(cr, 0.910, 0.588, 0.306); else cairo_set_source_rgb(cr, 0.890, 0.765, 0.627);
        cairo_stroke(cr);
        cairo_set_dash(cr, nullptr, 0, 0);
        cairo_set_source_rgba(cr, 0.910, 0.588, 0.306, hover ? 1.0 : 0.85);
        drawPaw(cr, W / 2, H / 2 - 26, hover ? 1.15 : 1.0);
        drawCenteredText(cr, w, hover ? T("松手就换上啦", "Let go to put it on", "Отпустите, чтобы надеть") : T("把 .kurocat 皮肤拖到这里", "Drop a .kurocat skin here", "Перетащите сюда скин .kurocat"), "Sans Bold 12", W / 2, H / 2 + 2, 0.353, 0.290, 0.251);
        drawCenteredText(cr, w, T("也可以直接拖到桌面上的小猫身上 · 点这里选择文件", "You can also drop it right on the cat · Click here to choose a file", "Можно бросить прямо на кота · Нажмите, чтобы выбрать файл"), "Sans 9", W / 2, H / 2 + 26, 0.627, 0.561, 0.510);
        return FALSE;
    })), nullptr);
    g_signal_connect(drop, "button-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventButton* e, gpointer) -> gboolean {
        if (e->button == 1) g_idle_add(+[](gpointer) -> gboolean { chooseSkinFile(); return G_SOURCE_REMOVE; }, nullptr);
        return TRUE;
    }), nullptr);
    enableSkinDrop(drop, false);
    g_signal_connect(drop, "drag-motion", G_CALLBACK(+[](GtkWidget* w, GdkDragContext*, gint, gint, guint, gpointer) -> gboolean {
        if (!g_app->dropHover) { g_app->dropHover = true; gtk_widget_queue_draw(w); }
        return FALSE;
    }), nullptr);
    g_signal_connect(drop, "drag-leave", G_CALLBACK(+[](GtkWidget* w, GdkDragContext*, guint, gpointer) {
        g_app->dropHover = false;
        gtk_widget_queue_draw(w);
    }), nullptr);
    gtk_box_pack_start(GTK_BOX(box), drop, FALSE, FALSE, 0);

    GtkWidget* button = gtk_button_new_with_label(T("选择文件…", "Choose File…", "Выбрать файл…"));
    style(button, "kc-primary");
    gtk_widget_set_halign(button, GTK_ALIGN_CENTER);
    g_signal_connect(button, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) { chooseSkinFile(); }), nullptr);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);

    g_app->dressingStatus = gtk_label_new("");
    style(g_app->dressingStatus, "kc-status");
    gtk_label_set_line_wrap(GTK_LABEL(g_app->dressingStatus), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(g_app->dressingStatus), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(g_app->dressingStatus), 44);
    gtk_label_set_justify(GTK_LABEL(g_app->dressingStatus), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(box), g_app->dressingStatus, FALSE, FALSE, 0);

    std::string where = abbreviatedSkinsDirText();
    GtkWidget* footer = gtk_label_new(TS("皮肤独立保存在 " + where + "（软件更新会自动保留）  ·  右键小猫 → 猫咪皮肤 可切换或备份",
           "Skins are stored separately in " + where + " (kept across app updates)  ·  Right-click the cat → Cat Skin to switch or back up",
           "Скины хранятся отдельно в " + where + " (сохраняются при обновлении)  ·  ПКМ по коту → «Скин кота», чтобы сменить или сделать копию").c_str());
    g_app->dressingFooter = footer;
    style(footer, "kc-footer");
    gtk_label_set_line_wrap(GTK_LABEL(footer), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(footer), 56);
    gtk_label_set_justify(GTK_LABEL(footer), GTK_JUSTIFY_CENTER);
    gtk_label_set_selectable(GTK_LABEL(footer), TRUE);
    gtk_box_pack_start(GTK_BOX(box), footer, FALSE, FALSE, 0);

    setDressingStatus(*g_app, T("支持拖入多个文件；坏掉的文件会告诉你哪里不对。", "You can drop several files at once; broken files will tell you what's wrong.", "Можно перетащить сразу несколько файлов; для повреждённых будет показано, что не так."), 0);
    refreshDressingRoom(*g_app);
    g_signal_connect(win, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer) {
        g_app->dressingRoom = nullptr;
        g_app->dressingStatus = nullptr;
        g_app->dressingSubtitle = nullptr;
        g_app->dressingPreview = nullptr;
        g_app->dressingDrop = nullptr;
        g_app->dressingFooter = nullptr;
        g_app->dropHover = false;
    }), nullptr);
    gtk_widget_show_all(win);
}

static void confirmDeleteSkin(const std::string& id) {
    const SkinSpec* s = g_app->skins.find(id);
    if (!s) return;
    GtkWidget* dlg = gtk_message_dialog_new(nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
        T("删除皮肤「%s」？", "Delete skin \"%s\"?", "Удалить скин «%s»?"), s->name.c_str());
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s",
        T("会从皮肤文件夹里删除这个文件，删除后需要重新导入。", "The file will be removed from your skins folder. You'll need to import it again to use it.", "Файл будет удалён из папки скинов. Чтобы снова его использовать, придётся импортировать заново."));
    gtk_dialog_add_buttons(GTK_DIALOG(dlg), T("取消", "Cancel", "Отмена"), GTK_RESPONSE_CANCEL, T("删除", "Delete", "Удалить"), GTK_RESPONSE_ACCEPT, nullptr);
    gtk_window_set_title(GTK_WINDOW(dlg), "KuroCat");
    gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);
    int response = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (response != GTK_RESPONSE_ACCEPT) return;
    if (!g_app->skins.remove(id)) {
        const std::string path = SkinLibrary::dir() + "/" + id + ".kurocat";
        showMessage(GTK_MESSAGE_ERROR, T("删除失败", "Delete failed", "Не удалось удалить"), TS("无法删除 " + path, "Couldn't delete " + path, "Не удалось удалить " + path));
        return;
    }
    if (g_app->settings.customSkin == id) selectCustomSkin(*g_app, "");
    refreshDressingRoom(*g_app);
    refreshSettingsWindow(*g_app);
}

static void confirmBatchDeleteSkins() {
    LinuxApp& app = *g_app;
    const int lang = kuro_i18n::clampLanguage(app.settings.language);
    auto tr = [&](const char* zh, const char* eng, const char* ru) -> const char* { return kuro_i18n::pick(lang, zh, eng, ru); };
    if (app.skins.skins.empty()) {
        showMessage(GTK_MESSAGE_INFO, "KuroCat", tr("暂无已导入的自定义皮肤。", "No imported custom skins yet.", "Пока нет импортированных скинов."));
        return;
    }

    GtkWidget* dlg = gtk_dialog_new_with_buttons(
        tr("批量删除已导入皮肤", "Batch Delete Imported Skins", "Управление импортированными скинами"),
        app.settingsWindow ? GTK_WINDOW(app.settingsWindow) : nullptr,
        GTK_DIALOG_MODAL,
        tr("取消", "Cancel", "Отмена"), GTK_RESPONSE_CANCEL,
        tr("删除所选", "Delete Selected", "Удалить выбранные"), GTK_RESPONSE_ACCEPT,
        nullptr);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 420, 440);
    gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);

    GtkWidget* area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(area), 12);
    gtk_box_set_spacing(GTK_BOX(area), 8);

    GtkWidget* tip = gtk_label_new(tr("勾选要批量删除的 .kurocat 皮肤（内置猫咪不受影响）：",
                                      "Check imported .kurocat skins to remove (built-in cats stay safe):", "Отметьте импортированные скины .kurocat для удаления (встроенные коты не пострадают):"));
    gtk_widget_set_halign(tip, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(area), tip, FALSE, FALSE, 0);

    struct BatchRow { std::string id; GtkWidget* chk; };
    struct BatchCtx {
        std::vector<BatchRow> rows;
        GtkWidget* delBtn = nullptr;
        GtkWidget* countLbl = nullptr;
        int lang = kuro_i18n::LANG_ZH;
    } ctx;
    ctx.lang = lang;
    ctx.delBtn = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);

    GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* btnAll = gtk_button_new_with_label(tr("全选", "All", "Все"));
    GtkWidget* btnNone = gtk_button_new_with_label(tr("清空", "Clear", "Снять выбор"));
    ctx.countLbl = gtk_label_new("");
    gtk_widget_set_halign(ctx.countLbl, GTK_ALIGN_END);
    gtk_box_pack_start(GTK_BOX(bar), btnAll, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), btnNone, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(bar), ctx.countLbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(area), bar, FALSE, FALSE, 0);

    GtkWidget* scroller = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroller, TRUE);
    GtkWidget* listBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(listBox), 4);
    gtk_container_add(GTK_CONTAINER(scroller), listBox);
    gtk_box_pack_start(GTK_BOX(area), scroller, TRUE, TRUE, 0);

    auto updateUi = +[](BatchCtx* c) {
        int sel = 0;
        for (const auto& r : c->rows) {
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(r.chk))) ++sel;
        }
        char buf[64];
        if (c->lang == kuro_i18n::LANG_EN) std::snprintf(buf, sizeof buf, "Selected: %d / %zu", sel, c->rows.size());
        else if (c->lang == kuro_i18n::LANG_RU) std::snprintf(buf, sizeof buf, "Выбрано: %d / %zu", sel, c->rows.size());
        else std::snprintf(buf, sizeof buf, "已选 %d / %zu", sel, c->rows.size());
        gtk_label_set_text(GTK_LABEL(c->countLbl), buf);
        if (c->delBtn) gtk_widget_set_sensitive(c->delBtn, sel > 0 ? TRUE : FALSE);
    };

    for (const SkinSpec& s : app.skins.skins) {
        std::string label = s.name;
        if (s.id == app.settings.customSkin) label += tr(" [正在穿]", " [Active]", " [надет]");
        if (!s.author.empty()) label += " · " + s.author;
        GtkWidget* chk = gtk_check_button_new_with_label(label.c_str());
        g_signal_connect(chk, "toggled", G_CALLBACK(+[](GtkToggleButton*, gpointer data) {
            auto* c = (BatchCtx*)data;
            int sel = 0;
            for (const auto& r : c->rows) if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(r.chk))) ++sel;
            char buf[64];
            if (c->lang == kuro_i18n::LANG_EN) std::snprintf(buf, sizeof buf, "Selected: %d / %zu", sel, c->rows.size());
        else if (c->lang == kuro_i18n::LANG_RU) std::snprintf(buf, sizeof buf, "Выбрано: %d / %zu", sel, c->rows.size());
            else std::snprintf(buf, sizeof buf, "已选 %d / %zu", sel, c->rows.size());
            gtk_label_set_text(GTK_LABEL(c->countLbl), buf);
            if (c->delBtn) gtk_widget_set_sensitive(c->delBtn, sel > 0 ? TRUE : FALSE);
        }), &ctx);
        gtk_box_pack_start(GTK_BOX(listBox), chk, FALSE, FALSE, 0);
        ctx.rows.push_back({s.id, chk});
    }

    g_signal_connect(btnAll, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* c = (BatchCtx*)data;
        for (const auto& r : c->rows) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(r.chk), TRUE);
    }), &ctx);
    g_signal_connect(btnNone, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* c = (BatchCtx*)data;
        for (const auto& r : c->rows) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(r.chk), FALSE);
    }), &ctx);

    updateUi(&ctx);
    gtk_widget_show_all(dlg);
    int response = gtk_dialog_run(GTK_DIALOG(dlg));
    std::vector<std::string> selectedIds;
    if (response == GTK_RESPONSE_ACCEPT) {
        for (const auto& r : ctx.rows) {
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(r.chk))) selectedIds.push_back(r.id);
        }
    }
    gtk_widget_destroy(dlg);
    if (selectedIds.empty()) return;

    GtkWidget* ask = gtk_message_dialog_new(
        app.settingsWindow ? GTK_WINDOW(app.settingsWindow) : nullptr,
        GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
        T("确认批量删除这 %zu 款皮肤？", "Delete %zu selected skin(s)?", "Удалить выбранные скины (%zu)?"), selectedIds.size());
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(ask),
        "%s", tr("会从皮肤文件夹里删除对应 .kurocat 文件，删除后需要重新导入。",
           "Selected .kurocat files will be removed from the skins folder.", "Выбранные файлы .kurocat будут удалены из папки скинов."));
    gtk_dialog_add_buttons(GTK_DIALOG(ask), tr("取消", "Cancel", "Отмена"), GTK_RESPONSE_CANCEL,
                           tr("全部删除", "Delete", "Удалить"), GTK_RESPONSE_ACCEPT, nullptr);
    gtk_window_set_title(GTK_WINDOW(ask), "KuroCat");
    gtk_window_set_keep_above(GTK_WINDOW(ask), TRUE);
    int okDel = gtk_dialog_run(GTK_DIALOG(ask));
    gtk_widget_destroy(ask);
    if (okDel != GTK_RESPONSE_ACCEPT) return;

    std::vector<std::string> failed;
    std::vector<std::string> removed = app.skins.removeMany(selectedIds, &failed);
    if (std::find(removed.begin(), removed.end(), app.settings.customSkin) != removed.end()) {
        selectCustomSkin(app, "");
    }
    if (!failed.empty()) {
        char warnBuf[128];
        if (lang == kuro_i18n::LANG_EN) std::snprintf(warnBuf, sizeof warnBuf, "Deleted %zu, failed %zu.", removed.size(), failed.size());
        else if (lang == kuro_i18n::LANG_RU) std::snprintf(warnBuf, sizeof warnBuf, "Удалено: %zu, не удалось: %zu.", removed.size(), failed.size());
        else std::snprintf(warnBuf, sizeof warnBuf, "已删除 %zu 款，有 %zu 款文件未能删除。", removed.size(), failed.size());
        showMessage(GTK_MESSAGE_WARNING, tr("部分删除失败", "Partial Failure", "Удалено не всё"), warnBuf);
    }
    refreshDressingRoom(app);
    refreshSettingsWindow(app);
}

static void confirmDeleteKeyboardSkin(const std::string& id) {
    const KeyboardSkinSpec* kb = g_app->kbLibrary.find(id);
    if (!kb) return;
    GtkWidget* dlg = gtk_message_dialog_new(nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
        T("删除键盘皮肤「%s」？", "Delete keyboard skin \"%s\"?", "Удалить скин клавиатуры «%s»?"), kb->name.c_str());
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s",
        T("会从键盘皮肤文件夹里删除这个文件，删除后需要重新导入。", "The file will be removed from your keyboard skins folder. You'll need to import it again to use it.", "Файл будет удалён из папки скинов клавиатуры. Чтобы снова его использовать, придётся импортировать заново."));
    gtk_dialog_add_buttons(GTK_DIALOG(dlg), T("取消", "Cancel", "Отмена"), GTK_RESPONSE_CANCEL, T("删除", "Delete", "Удалить"), GTK_RESPONSE_ACCEPT, nullptr);
    gtk_window_set_title(GTK_WINDOW(dlg), "KuroCat");
    gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);
    int response = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (response != GTK_RESPONSE_ACCEPT) return;
    if (!g_app->kbLibrary.remove(id)) {
        const std::string path = KeyboardSkinLibrary::directory() + "/" + id + ".kurokb";
        showMessage(GTK_MESSAGE_ERROR, T("删除失败", "Delete failed", "Не удалось удалить"), TS("无法删除 " + path, "Couldn't delete " + path, "Не удалось удалить " + path));
        return;
    }
    if (g_app->settings.customKeyboard == id) selectCustomKeyboard(*g_app, "");
    refreshDressingRoom(*g_app);
    refreshSettingsWindow(*g_app);
}

static void showSettingsWindow();

static void refreshSettingsWindow(LinuxApp& app) {
    if (!app.settingsWindow) return;
    app.settingsUpdating = true;
    const int lang = kuro_i18n::clampLanguage(app.settings.language);
    auto tr = [&](const char* zh, const char* eng, const char* ru) -> const char* { return kuro_i18n::pick(lang, zh, eng, ru); };

    if (app.setCoatCombo) {
        gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(app.setCoatCombo));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setCoatCombo), tr("经典小黑猫", "Classic Black Cat", "Классический чёрный кот"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setCoatCombo), tr("挖煤暹罗猫", "Siamese Cat", "Сиамский кот"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setCoatCombo), tr("美短（银虎斑加白）", "Silver Tabby Shorthair", "Серебристый табби с белым"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setCoatCombo), tr("橘白猫", "Orange & White Cat", "Рыже-белый кот"));
        int sel = (int)app.settings.coatTheme;
        for (size_t i = 0; i < app.skins.skins.size(); ++i) {
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setCoatCombo), app.skins.skins[i].name.c_str());
            if (!app.settings.customSkin.empty() && app.skins.skins[i].id == app.settings.customSkin) sel = 4 + (int)i;
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(app.setCoatCombo), sel);
    }

    if (app.setEyeCombo) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(app.setEyeCombo), (int)app.settings.eyeTheme);
    }

    if (app.setKbCombo) {
        app.kbLibrary.reload();
        gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(app.setKbCombo));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKbCombo), tr("经典奶白暖黄", "Classic Milk White", "Классическая молочно-белая"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKbCombo), tr("暗夜极客黑", "Midnight Hacker Black", "Чёрная «Полночный хакер»"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKbCombo), tr("复古奶油灰", "Retro Cream Gray", "Ретро кремово-серая"));
        int sel = (int)app.settings.keyboardTheme;
        for (size_t i = 0; i < app.kbLibrary.skins.size(); ++i) {
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKbCombo), app.kbLibrary.skins[i].name.c_str());
            if (!app.settings.customKeyboard.empty() && app.kbLibrary.skins[i].id == app.settings.customKeyboard) sel = 3 + (int)i;
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(app.setKbCombo), sel);
    }

    if (app.setScaleSlider && app.setScaleLabel) {
        double pct = std::clamp((double)std::lround(app.settings.scale * 100.0f), 45.0, 250.0);
        gtk_range_set_value(GTK_RANGE(app.setScaleSlider), pct);
        char buf[32]; std::snprintf(buf, sizeof(buf), "%.0f%%", pct);
        gtk_label_set_text(GTK_LABEL(app.setScaleLabel), buf);
    }
    if (app.setRotSlider && app.setRotLabel) {
        double deg = std::clamp((double)std::lround(app.settings.rotationDeg), -180.0, 180.0);
        gtk_range_set_value(GTK_RANGE(app.setRotSlider), deg);
        char buf[32]; std::snprintf(buf, sizeof(buf), "%.0f\xC2\xB0", deg);
        gtk_label_set_text(GTK_LABEL(app.setRotLabel), buf);
    }

    auto setChk = [](GtkWidget* w, bool v) {
        if (w) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), v ? TRUE : FALSE);
    };
    setChk(app.setFlipChk, app.settings.flipHorizontal);
    setChk(app.setOutlineChk, app.settings.whiteOutline);
    setChk(app.setDragAnimChk, app.settings.enableDragAnimation);
    setChk(app.setAngerChk, app.settings.enableAnger);
    setChk(app.setPetChk, app.settings.petInteraction);
    setChk(app.setAlwaysHuntChk, app.settings.alwaysHunt);
    setChk(app.setBadgesChk, app.settings.showKeyBadges);
    setChk(app.setMouseBadgesChk, app.settings.showMouseBadges);
    setChk(app.setLegendsChk, app.settings.showKeyLegends);
    setChk(app.setMarqueeChk, app.settings.keyboardMarquee);
    if (app.setKeySoundCombo) gtk_combo_box_set_active(GTK_COMBO_BOX(app.setKeySoundCombo), app.settings.keySoundProfile);
    if (app.setKeySoundVolume) {
        gtk_range_set_value(GTK_RANGE(app.setKeySoundVolume), app.settings.keySoundVolume);
        gtk_widget_set_sensitive(app.setKeySoundVolume, app.settings.keySoundProfile != 0);
    }
    if (app.setPurrCombo) gtk_combo_box_set_active(GTK_COMBO_BOX(app.setPurrCombo), app.settings.purrMode);
    if (app.setPurrVolume) {
        gtk_range_set_value(GTK_RANGE(app.setPurrVolume), app.settings.purrVolume);
        gtk_widget_set_sensitive(app.setPurrVolume, app.settings.purrMode != 0);
    }
    setChk(app.setSkinSwapChk, app.settings.skinSwapAnimation);
    if (app.setGamepadCombo) gtk_combo_box_set_active(GTK_COMBO_BOX(app.setGamepadCombo),app.settings.gamepad.mode);
    setChk(app.setLevelKeyboardChk, app.settings.levelKeyboard);
    setChk(app.setTopmostChk, app.settings.alwaysOnTop);
    setChk(app.setAutohideChk, app.settings.autoHideFullscreen);
    setChk(app.setAutoHeadphonesChk, app.settings.autoHeadphonesOnMusic);
    setChk(app.setClickThroughChk, app.settings.fullClickThrough);
    setChk(app.setAutostartChk, isAutoStartEnabled());
    setChk(app.setHighFpsChk, app.settings.highFrameRate);
    setChk(app.setObsHideChk, app.settings.obsHideDesktop);
    if (app.setObsHideChk) gtk_widget_set_sensitive(app.setObsHideChk, app.settings.obsCaptureMode != 0);

    if (app.setTypingLimbCombo) {
        int limbIdx = app.settings.footEasterEgg
            ? (app.settings.tailEasterEgg ? 0 : 1)
            : (app.settings.tailEasterEgg ? 2 : 3);
        gtk_combo_box_set_active(GTK_COMBO_BOX(app.setTypingLimbCombo), limbIdx);
    }
    if (app.setTabletCombo) gtk_combo_box_set_active(GTK_COMBO_BOX(app.setTabletCombo), app.settings.tabletMode);
    if (app.setObsCombo) gtk_combo_box_set_active(GTK_COMBO_BOX(app.setObsCombo), app.settings.obsCaptureMode);
    if (app.setLangCombo) gtk_combo_box_set_active(GTK_COMBO_BOX(app.setLangCombo), kuro_i18n::clampLanguage(app.settings.language));
    if (app.setSkinsDirLabel) {
        gtk_label_set_text(GTK_LABEL(app.setSkinsDirLabel), abbreviatedSkinsDirText().c_str());
        gtk_widget_set_tooltip_text(app.setSkinsDirLabel, SkinLibrary::dir().c_str());
    }
    if (app.setDeleteSkinBtn) {
        bool hasCustom = !app.settings.customSkin.empty() && app.skins.find(app.settings.customSkin) != nullptr;
        gtk_widget_set_sensitive(app.setDeleteSkinBtn, hasCustom ? TRUE : FALSE);
    }
    if (app.setBatchDeleteSkinBtn) {
        gtk_widget_set_sensitive(app.setBatchDeleteSkinBtn, !app.skins.skins.empty() ? TRUE : FALSE);
    }
    if (app.setDeleteKbBtn) {
        bool hasCustomKb = !app.settings.customKeyboard.empty() && app.kbLibrary.find(app.settings.customKeyboard) != nullptr;
        gtk_widget_set_sensitive(app.setDeleteKbBtn, hasCustomKb ? TRUE : FALSE);
    }
    if (app.setResetSkinsDirBtn) {
        gtk_widget_set_sensitive(app.setResetSkinsDirBtn, SkinLibrary::isUsingCustomDir() ? TRUE : FALSE);
    }

    app.settingsUpdating = false;
}

static void applySkinsDirectory(LinuxApp& app, const std::string& rawDir) {
    std::string cleaned = SkinLibrary::trimmedDir(rawDir);
    SkinLibrary::customDir() = cleaned;
    app.settings.customSkinsDir = cleaned;
    app.settings.save();
    app.skins.reload();
    refreshDressingRoom(app);
    refreshSettingsWindow(app);
    if (app.drawArea) gtk_widget_queue_draw(app.drawArea);
}

static void showSettingsWindow() {
    LinuxApp& app = *g_app;
    if (app.settingsWindow) {
        refreshSettingsWindow(app);
        gtk_window_present(GTK_WINDOW(app.settingsWindow));
        return;
    }

    const int lang = kuro_i18n::clampLanguage(app.settings.language);
    auto tr = [&](const char* zh, const char* eng, const char* ru) -> const char* { return kuro_i18n::pick(lang, zh, eng, ru); };

    GtkWidget* win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(win, "kuro-settings-win");
    gtk_window_set_title(GTK_WINDOW(win), tr("KuroCat 设置", "KuroCat Settings", "Настройки KuroCat"));
    int defW = 520, defH = 570;
    GdkRectangle wa = { 0, 0, 1280, 800 };
    if (GdkDisplay* dpy = gdk_display_get_default()) {
        GdkMonitor* mon = gdk_display_get_primary_monitor(dpy);
        if (!mon) mon = gdk_display_get_monitor(dpy, 0);
        if (mon) {
            gdk_monitor_get_workarea(mon, &wa);
            defW = std::min(520, std::max(360, wa.width - 40));
            defH = std::min(570, std::max(380, wa.height - 72));
        }
    }
    gtk_window_set_default_size(GTK_WINDOW(win), defW, defH);
    gtk_window_move(GTK_WINDOW(win), wa.x + std::max(0, (wa.width - defW) / 2), wa.y + std::max(12, (wa.height - defH) / 2));
    app.settingsWindow = win;

    // Scoped Pure-White Minimal Operate CSS (matches macOS & Windows 1:1, never affects transparent pet window)
    static bool cssInstalled = false;
    if (!cssInstalled) {
        cssInstalled = true;
        GtkCssProvider* css = gtk_css_provider_new();
        const char* kSettingsCss =
            "#kuro-settings-win { background-color: #ffffff; color: #131316; }\n"
            "#kuro-settings-win .kuro-title { font-size: 16px; font-weight: 600; color: #131316; }\n"
            "#kuro-settings-win .kuro-sub { font-size: 11px; color: #6e6e73; }\n"
            "#kuro-settings-win .kuro-ver { background: #f4f4f6; color: #6e6e73; border-radius: 6px; padding: 2px 8px; font-size: 11px; }\n"
            "#kuro-settings-win stackswitcher { background: #f4f4f6; border-radius: 9px; padding: 3px; }\n"
            "#kuro-settings-win stackswitcher button { background: transparent; border: none; box-shadow: none; color: #6e6e73; border-radius: 6px; padding: 5px 12px; font-weight: 500; }\n"
            "#kuro-settings-win stackswitcher button:checked { background: #ffffff; color: #131316; border: 1px solid #e6e6eb; box-shadow: 0 1px 2px rgba(0,0,0,0.06); font-weight: 600; }\n"
            "#kuro-settings-win .kuro-card { background: #ffffff; border: 1px solid #e6e6eb; border-radius: 10px; padding: 14px; }\n"
            "#kuro-settings-win button { background: #ffffff; border: 1px solid #e6e6eb; border-radius: 7px; color: #131316; padding: 4px 10px; box-shadow: none; }\n"
            "#kuro-settings-win button:hover { background: #f4f4f6; }\n"
            "#kuro-settings-win button.kuro-primary { background: #18181b; border-color: #18181b; color: #ffffff; font-weight: 500; }\n"
            "#kuro-settings-win button.kuro-primary:hover { background: #323237; }\n"
            "#kuro-settings-win button.kuro-danger { background: #ffffff; border-color: rgba(220,38,38,0.35); color: #dc2626; }\n"
            "#kuro-settings-win button.kuro-danger:hover { background: #fef2f2; }\n"
            "#kuro-settings-win separator { background-color: #f0f0f3; min-height: 1px; }\n";
        gtk_css_provider_load_from_data(css, kSettingsCss, -1, nullptr);
        if (GdkScreen* scr = gdk_screen_get_default()) {
            gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        }
        g_object_unref(css);
    }

    g_signal_connect(win, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer) {
        g_app->settingsWindow = nullptr;
        g_app->setCoatCombo = g_app->setDeleteSkinBtn = g_app->setBatchDeleteSkinBtn = g_app->setSkinsDirLabel = g_app->setResetSkinsDirBtn = g_app->setEyeCombo = g_app->setKbCombo = g_app->setDeleteKbBtn = nullptr;
        g_app->setScaleSlider = g_app->setScaleLabel = g_app->setRotSlider = g_app->setRotLabel = nullptr;
        g_app->setFlipChk = g_app->setOutlineChk = g_app->setAngerChk = g_app->setPetChk = g_app->setAlwaysHuntChk = nullptr;
        g_app->setGamepadCombo = nullptr;
        g_app->setBadgesChk = g_app->setMouseBadgesChk = g_app->setLegendsChk = g_app->setMarqueeChk = g_app->setSkinSwapChk = g_app->setLevelKeyboardChk = g_app->setTypingLimbCombo = nullptr;
        g_app->setKeySoundCombo = g_app->setKeySoundVolume = nullptr;
        g_app->setPurrCombo = g_app->setPurrVolume = nullptr;
        g_app->setTabletCombo = g_app->setTopmostChk = g_app->setAutohideChk = g_app->setAutoHeadphonesChk = g_app->setClickThroughChk = nullptr;
        g_app->setAutostartChk = g_app->setHighFpsChk = g_app->setObsCombo = g_app->setObsHideChk = g_app->setLangCombo = nullptr;
    }), nullptr);

    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(outer), 18);
    gtk_container_add(GTK_CONTAINER(win), outer);

    // Minimal Typographic Header (no logo, no emoji)
    GtkWidget* headerRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* headerLeft = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget* titleLbl = gtk_label_new(tr("KuroCat 设置", "KuroCat Settings", "Настройки KuroCat"));
    gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(titleLbl), "kuro-title");
    std::string activeSkinName = localizedSkinName(activeSkin(app));
    std::string subStr = TS("当前皮肤：" + activeSkinName, "Active: " + activeSkinName, "Текущий: " + activeSkinName);
    GtkWidget* subLbl = gtk_label_new(subStr.c_str());
    gtk_widget_set_halign(subLbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(subLbl), "kuro-sub");
    gtk_box_pack_start(GTK_BOX(headerLeft), titleLbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(headerLeft), subLbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(headerRow), headerLeft, TRUE, TRUE, 0);

    std::string verStr = std::string("v") + APP_VERSION;
    GtkWidget* verLbl = gtk_label_new(verStr.c_str());
    gtk_widget_set_valign(verLbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(verLbl), "kuro-ver");
    gtk_box_pack_end(GTK_BOX(headerRow), verLbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outer), headerRow, FALSE, FALSE, 0);

    // 3-Tab Stack Switcher
    GtkWidget* stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_NONE);
    GtkWidget* switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(stack));
    gtk_box_set_homogeneous(GTK_BOX(switcher), TRUE);
    gtk_box_pack_start(GTK_BOX(outer), switcher, FALSE, FALSE, 0);

    GtkWidget* scroller = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroller), stack);
    gtk_box_pack_start(GTK_BOX(outer), scroller, TRUE, TRUE, 0);

    auto makeTabGrid = [&](const char* name, const char* title) -> GtkWidget* {
        GtkWidget* wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        GtkWidget* grid = gtk_grid_new();
        gtk_style_context_add_class(gtk_widget_get_style_context(grid), "kuro-card");
        gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
        gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
        gtk_box_pack_start(GTK_BOX(wrap), grid, FALSE, FALSE, 0);
        gtk_stack_add_titled(GTK_STACK(stack), wrap, name, title);
        return grid;
    };
    auto leftLabel = [](const char* txt) -> GtkWidget* {
        GtkWidget* l = gtk_label_new(txt);
        gtk_widget_set_halign(l, GTK_ALIGN_START);
        return l;
    };

    // Tab 1: Appearance
    {
        GtkWidget* g = makeTabGrid("appearance", tr("外观", "Appearance", "Внешний вид"));
        int r = 0;

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("猫咪皮肤", "Cat Skin", "Скин кота")), 0, r, 1, 1);
        app.setCoatCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setCoatCombo, TRUE);
        g_signal_connect(app.setCoatCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            int idx = gtk_combo_box_get_active(cb);
            if (idx < 0) return;
            if (idx < 4) {
                auto coat = (CatCoatTheme)idx;
                g_app->settings.overrideSkinIris = false;
                g_app->settings.coatTheme = coat;
                g_app->settings.customSkin.clear();
                g_app->settings.eyeTheme = coat == CatCoatTheme::Siamese ? EyeColorTheme::SiameseBlue :
                    (coat == CatCoatTheme::ClassicBlack ? EyeColorTheme::NeonChartreuse :
                    (coat == CatCoatTheme::Shorthair ? EyeColorTheme::ReferenceHazel : EyeColorTheme::WarmAmber));
            } else if ((size_t)(idx - 4) < g_app->skins.skins.size()) {
                g_app->settings.overrideSkinIris = false;
                g_app->settings.customSkin = g_app->skins.skins[idx - 4].id;
            }
            g_app->settings.save();
            updateInputShape(*g_app);
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
            refreshDressingRoom(*g_app);
            refreshSettingsWindow(*g_app);
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setCoatCombo, 1, r, 1, 1);
        GtkWidget* coatActions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        app.setDeleteSkinBtn = gtk_button_new_with_label(tr("删除", "Delete", "Удалить"));
        gtk_style_context_add_class(gtk_widget_get_style_context(app.setDeleteSkinBtn), "kuro-danger");
        g_signal_connect(app.setDeleteSkinBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            if (!g_app->settings.customSkin.empty()) confirmDeleteSkin(g_app->settings.customSkin);
        }), nullptr);
        gtk_box_pack_start(GTK_BOX(coatActions), app.setDeleteSkinBtn, FALSE, FALSE, 0);
        gtk_grid_attach(GTK_GRID(g), coatActions, 2, r++, 1, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("皮肤目录", "Skins Dir", "Папка")), 0, r, 1, 1);
        app.setSkinsDirLabel = leftLabel(abbreviatedSkinsDirText().c_str());
        gtk_label_set_ellipsize(GTK_LABEL(app.setSkinsDirLabel), PANGO_ELLIPSIZE_MIDDLE);
        gtk_widget_set_hexpand(app.setSkinsDirLabel, TRUE);
        gtk_widget_set_tooltip_text(app.setSkinsDirLabel, SkinLibrary::dir().c_str());
        gtk_grid_attach(GTK_GRID(g), app.setSkinsDirLabel, 1, r, 1, 1);

        GtkWidget* sDirActions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget* chooseDirBtn = gtk_button_new_with_label(tr("选择文件夹…", "Choose…", "Изменить…"));
        g_signal_connect(chooseDirBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            GtkWidget* dlg = gtk_file_chooser_dialog_new(
                T("选择皮肤文件夹", "Choose Skins Folder", "Выбрать папку скинов"),
                g_app->settingsWindow ? GTK_WINDOW(g_app->settingsWindow) : nullptr,
                GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
                T("取消", "Cancel", "Отмена"), GTK_RESPONSE_CANCEL,
                T("选择", "Select", "Выбрать"), GTK_RESPONSE_ACCEPT,
                nullptr);
            gtk_file_chooser_set_create_folders(GTK_FILE_CHOOSER(dlg), TRUE);
            std::string cur = SkinLibrary::dir();
            if (!cur.empty()) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), cur.c_str());
            if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
                char* folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
                if (folder) {
                    applySkinsDirectory(*g_app, folder);
                    g_free(folder);
                }
            }
            gtk_widget_destroy(dlg);
        }), nullptr);
        gtk_box_pack_start(GTK_BOX(sDirActions), chooseDirBtn, FALSE, FALSE, 0);

        app.setResetSkinsDirBtn = gtk_button_new_with_label(tr("恢复默认", "Reset", "Сбросить"));
        g_signal_connect(app.setResetSkinsDirBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            applySkinsDirectory(*g_app, "");
        }), nullptr);
        gtk_box_pack_start(GTK_BOX(sDirActions), app.setResetSkinsDirBtn, FALSE, FALSE, 0);
        gtk_grid_attach(GTK_GRID(g), sDirActions, 2, r++, 1, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("瞳色切换", "Eye Color", "Глаза")), 0, r, 1, 1);
        app.setEyeCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setEyeCombo, TRUE);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setEyeCombo), tr("经典荧光黄绿", "Neon Chartreuse", "Неоновый шартрёз"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setEyeCombo), tr("暹罗宝石蓝", "Siamese Ice Blue", "Сиамский ледяной голубой"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setEyeCombo), tr("琥珀金瞳", "Warm Amber", "Тёплый янтарь"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setEyeCombo), tr("冰晶浅蓝", "Ice Cyan", "Ледяной циан"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setEyeCombo), tr("柔和琥珀", "Soft Amber", "Мягкий янтарь"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setEyeCombo), tr("淡金青绿", "Golden Hazel", "Золотисто-ореховый"));
        g_signal_connect(app.setEyeCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            int idx = gtk_combo_box_get_active(cb);
            if (idx >= 0 && idx <= 5) {
                g_app->settings.overrideSkinIris = true;
                g_app->settings.eyeTheme = (EyeColorTheme)idx;
                g_app->settings.save();
                if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setEyeCombo, 1, r, 1, 1);
        GtkWidget* editBtn = gtk_button_new_with_label(tr("框选调整", "Edit Box", "Рамка правки"));
        g_signal_connect(editBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            g_app->settings.isEditMode = !g_app->settings.isEditMode;
            updateInputShape(*g_app);
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), editBtn, 2, r++, 1, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("键盘配色", "Keyboard", "Клавиатура")), 0, r, 1, 1);
        app.setKbCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setKbCombo, TRUE);
        g_signal_connect(app.setKbCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            int idx = gtk_combo_box_get_active(cb);
            if (idx < 0) return;
            if (idx < 3) {
                g_app->settings.keyboardTheme = (KeyboardTheme)idx;
                g_app->settings.customKeyboard.clear();
            } else if ((size_t)(idx - 3) < g_app->kbLibrary.skins.size()) {
                g_app->settings.customKeyboard = g_app->kbLibrary.skins[idx - 3].id;
            }
            g_app->settings.save();
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
            refreshSettingsWindow(*g_app);
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setKbCombo, 1, r, 1, 1);
        GtkWidget* kbActions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget* kbBtn = gtk_button_new_with_label(tr("导入键盘…", "Import…", "Импорт…"));
        g_signal_connect(kbBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) { chooseKeyboardSkinFile(); }), nullptr);
        app.setDeleteKbBtn = gtk_button_new_with_label(tr("删除", "Delete", "Удалить"));
        g_signal_connect(app.setDeleteKbBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            if (!g_app->settings.customKeyboard.empty()) confirmDeleteKeyboardSkin(g_app->settings.customKeyboard);
        }), nullptr);
        gtk_box_pack_start(GTK_BOX(kbActions), kbBtn, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(kbActions), app.setDeleteKbBtn, FALSE, FALSE, 0);
        gtk_grid_attach(GTK_GRID(g), kbActions, 2, r++, 1, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("缩放大小", "Pet Scale", "Размер питомца")), 0, r, 1, 1);
        app.setScaleSlider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 45.0, 250.0, 1.0);
        gtk_scale_set_draw_value(GTK_SCALE(app.setScaleSlider), FALSE);
        gtk_widget_set_hexpand(app.setScaleSlider, TRUE);
        g_signal_connect(app.setScaleSlider, "value-changed", G_CALLBACK(+[](GtkRange* range, gpointer) {
            if (g_app->settingsUpdating) return;
            double pct = std::round(gtk_range_get_value(range));
            g_app->settings.scale = (float)(pct / 100.0);
            applyWindowScaleAndPos(*g_app, true);
            if (g_app->setScaleLabel) {
                char buf[32]; std::snprintf(buf, sizeof(buf), "%.0f%%", pct);
                gtk_label_set_text(GTK_LABEL(g_app->setScaleLabel), buf);
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setScaleSlider, 1, r, 1, 1);
        app.setScaleLabel = gtk_label_new("100%");
        gtk_grid_attach(GTK_GRID(g), app.setScaleLabel, 2, r++, 1, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("朝向角度", "Rotation", "Поворот")), 0, r, 1, 1);
        app.setRotSlider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -180.0, 180.0, 1.0);
        gtk_scale_set_draw_value(GTK_SCALE(app.setRotSlider), FALSE);
        gtk_widget_set_hexpand(app.setRotSlider, TRUE);
        g_signal_connect(app.setRotSlider, "value-changed", G_CALLBACK(+[](GtkRange* range, gpointer) {
            if (g_app->settingsUpdating) return;
            double deg = std::round(gtk_range_get_value(range));
            if (std::fabs(deg) <= 3.0) deg = 0.0;
            else if (std::fabs(deg - 90.0) <= 3.0) deg = 90.0;
            else if (std::fabs(deg + 90.0) <= 3.0) deg = -90.0;
            g_app->settings.rotationDeg = (float)deg;
            g_app->settings.save();
            updateInputShape(*g_app);
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
            if (g_app->setRotLabel) {
                char buf[32]; std::snprintf(buf, sizeof(buf), "%.0f\xC2\xB0", deg);
                gtk_label_set_text(GTK_LABEL(g_app->setRotLabel), buf);
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setRotSlider, 1, r, 1, 1);
        GtkWidget* rotBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        app.setRotLabel = gtk_label_new("0\xC2\xB0");
        GtkWidget* rotZeroBtn = gtk_button_new_with_label(tr("归零", "0\xC2\xB0", "0\xC2\xB0"));
        g_signal_connect(rotZeroBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            g_app->settings.rotationDeg = 0.0f;
            g_app->settings.save();
            updateInputShape(*g_app);
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
            refreshSettingsWindow(*g_app);
        }), nullptr);
        gtk_box_pack_start(GTK_BOX(rotBox), app.setRotLabel, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(rotBox), rotZeroBtn, FALSE, FALSE, 0);
        gtk_grid_attach(GTK_GRID(g), rotBox, 2, r++, 1, 1);

        GtkWidget* optRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        app.setFlipChk = gtk_check_button_new_with_label(tr("水平翻转", "Flip Horizontal", "Отразить по горизонтали"));
        g_signal_connect(app.setFlipChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.flipHorizontal = gtk_toggle_button_get_active(b);
            g_app->settings.save();
            updateInputShape(*g_app);
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
        }), nullptr);
        app.setOutlineChk = gtk_check_button_new_with_label(tr("白色贴纸描边", "White Sticker Outline", "Белая обводка (как у стикера)"));
        g_signal_connect(app.setOutlineChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.whiteOutline = gtk_toggle_button_get_active(b);
            g_app->settings.save();
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
        }), nullptr);
        GtkWidget* resetBtn = gtk_button_new_with_label(tr("重置位置与朝向", "Reset Pose", "Сбросить позу"));
        g_signal_connect(resetBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            g_app->settings.scale = 1.0f;
            g_app->settings.rotationDeg = 0.0f;
            g_app->settings.flipHorizontal = false;
            g_app->settings.posX = -99999;
            g_app->settings.posY = -99999;
            applyWindowScaleAndPos(*g_app, false);
            refreshSettingsWindow(*g_app);
        }), nullptr);
        gtk_box_pack_start(GTK_BOX(optRow), app.setFlipChk, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(optRow), app.setOutlineChk, FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(optRow), resetBtn, FALSE, FALSE, 0);
        gtk_grid_attach(GTK_GRID(g), optRow, 0, r++, 3, 1);
    }

    // Tab 2: Interaction
    {
        GtkWidget* g = makeTabGrid("interaction", tr("互动", "Interaction", "Взаимодействие"));
        int r = 0;

        app.setDragAnimChk = gtk_check_button_new_with_label(tr("拎起拖拽动画", "Scruff-Drag Lift Animation", "Анимация «за шкирку» при перетаскивании"));
        g_signal_connect(app.setDragAnimChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.enableDragAnimation = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        app.setAngerChk = gtk_check_button_new_with_label(tr("高速打字生气表情", "Angry Expression on Fast Typing", "Злая мордочка при быстром наборе"));
        g_signal_connect(app.setAngerChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.enableAnger = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setDragAnimChk, 0, r, 1, 1);
        gtk_grid_attach(GTK_GRID(g), app.setAngerChk, 1, r++, 2, 1);

        app.setPetChk = gtk_check_button_new_with_label(tr("摸猫互动与咕噜特效", "Petting & Purr Sparkles", "Поглаживание и искорки мурчания"));
        g_signal_connect(app.setPetChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.petInteraction = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setPetChk, 0, r, 1, 1);

        app.setAlwaysHuntChk = gtk_check_button_new_with_label(tr("始终保持狩猎姿态", "Always Stay in Hunting Pose", "Всегда в охотничьей позе"));
        g_signal_connect(app.setAlwaysHuntChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.alwaysHunt = gtk_toggle_button_get_active(b);
            g_app->settings.save();
            gtk_widget_queue_draw(g_app->drawArea);
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setAlwaysHuntChk, 1, r++, 2, 1);

        app.setBadgesChk = gtk_check_button_new_with_label(tr("显示按键气泡", "Show Key Badges", "Показывать пузырьки клавиш"));
        g_signal_connect(app.setBadgesChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.showKeyBadges = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        app.setMouseBadgesChk = gtk_check_button_new_with_label(tr("显示鼠标点击", "Show Mouse Click Badges", "Показывать подсказки кликов мыши"));
        g_signal_connect(app.setMouseBadgesChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.showMouseBadges = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setBadgesChk, 0, r, 1, 1);
        gtk_grid_attach(GTK_GRID(g), app.setMouseBadgesChk, 1, r++, 2, 1);

        app.setLegendsChk = gtk_check_button_new_with_label(tr("显示键盘字符", "Show Keycap Legends", "Показывать символы на клавишах"));
        g_signal_connect(app.setLegendsChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.showKeyLegends = gtk_toggle_button_get_active(b);
            g_app->settings.save();
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
        }), nullptr);
        app.setMarqueeChk = gtk_check_button_new_with_label(tr("键盘跑马灯流光", "Keyboard RGB Marquee", "RGB-подсветка клавиатуры"));
        g_signal_connect(app.setMarqueeChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.keyboardMarquee = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setLegendsChk, 0, r, 1, 1);
        gtk_grid_attach(GTK_GRID(g), app.setMarqueeChk, 1, r++, 2, 1);

        app.setLevelKeyboardChk = gtk_check_button_new_with_label(tr("键盘水平摆放", "Level Keyboard", "Ровная клавиатура"));
        g_signal_connect(app.setLevelKeyboardChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.levelKeyboard = gtk_toggle_button_get_active(b);
            KeyboardLayout::levelKeyboard() = g_app->settings.levelKeyboard;
            g_app->settings.save();
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
        }), nullptr);
        app.setSkinSwapChk = gtk_check_button_new_with_label(tr("换肤动画（新猫滑入并顶头换位）", "Skin Swap Animation", "Анимация смены скина"));
        g_signal_connect(app.setSkinSwapChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.skinSwapAnimation = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setLevelKeyboardChk, 0, r, 1, 1);
        gtk_grid_attach(GTK_GRID(g), app.setSkinSwapChk, 1, r++, 2, 1);

        // Optional mechanical keyboard sounds (off by default) + volume.
        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("键盘音效", "Keyboard Sound", "Звук клавиатуры")), 0, r, 1, 1);
        app.setKeySoundCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setKeySoundCombo, TRUE);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKeySoundCombo), tr("关闭", "Off", "Выкл."));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKeySoundCombo), tr("红轴（线性 · 沉稳）", "Linear (Red Switch)", "Линейные (красные)"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKeySoundCombo), tr("茶轴（段落 · 温润）", "Tactile (Brown Switch)", "Тактильные (коричневые)"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKeySoundCombo), tr("青轴（清脆 · 咔哒）", "Clicky (Blue Switch)", "Кликающие (синие)"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setKeySoundCombo), tr("麻将音（厚润 · 咯哒）", "Mahjong (Marbly Thock)", "Маджонг (гулкий клик)"));
        g_signal_connect(app.setKeySoundCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.keySoundProfile = std::clamp((int)gtk_combo_box_get_active(cb), 0, 4);
            g_app->settings.save();
            g_app->keySound.configure(g_app->settings.keySoundProfile, g_app->settings.keySoundVolume);
            g_app->keySound.preview();
            if (g_app->setKeySoundVolume) gtk_widget_set_sensitive(g_app->setKeySoundVolume, g_app->settings.keySoundProfile != 0);
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setKeySoundCombo, 1, r++, 2, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("音效音量", "Sound Volume", "Громкость звука")), 0, r, 1, 1);
        app.setKeySoundVolume = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 5);
        gtk_scale_set_value_pos(GTK_SCALE(app.setKeySoundVolume), GTK_POS_RIGHT);
        gtk_widget_set_hexpand(app.setKeySoundVolume, TRUE);
        g_signal_connect(app.setKeySoundVolume, "value-changed", G_CALLBACK(+[](GtkRange* range, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.keySoundVolume = std::clamp((int)std::lround(gtk_range_get_value(range)), 0, 100);
            g_app->settings.save();
            g_app->keySound.configure(g_app->settings.keySoundProfile, g_app->settings.keySoundVolume);
        }), nullptr);
        // Preview once the user lets go of the slider, not on every step.
        g_signal_connect(app.setKeySoundVolume, "button-release-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
            g_app->keySound.preview();
            return FALSE;
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setKeySoundVolume, 1, r++, 2, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("呼噜声", "Cat Purring", "Мурлыканье")), 0, r, 1, 1);
        app.setPurrCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setPurrCombo, TRUE);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setPurrCombo), tr("关闭", "Off", "Выкл."));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setPurrCombo), tr("摸头与睡觉（默认）", "Pet & Sleep (Default)", "Поглаживание и сон"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setPurrCombo), tr("常驻白噪音（生气/眩晕停止）", "Always White Noise", "Постоянное (белый шум)"));
        g_signal_connect(app.setPurrCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.purrMode = std::clamp((int)gtk_combo_box_get_active(cb), 0, 2);
            g_app->settings.save();
            g_app->keySound.configurePurr(g_app->settings.purrMode, g_app->settings.purrVolume);
            g_app->keySound.previewPurr();
            if (g_app->setPurrVolume) gtk_widget_set_sensitive(g_app->setPurrVolume, g_app->settings.purrMode != 0);
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setPurrCombo, 1, r++, 2, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("呼噜音量", "Purr Volume", "Громкость мурлыканья")), 0, r, 1, 1);
        app.setPurrVolume = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 5);
        gtk_scale_set_value_pos(GTK_SCALE(app.setPurrVolume), GTK_POS_RIGHT);
        gtk_widget_set_hexpand(app.setPurrVolume, TRUE);
        g_signal_connect(app.setPurrVolume, "value-changed", G_CALLBACK(+[](GtkRange* range, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.purrVolume = std::clamp((int)std::lround(gtk_range_get_value(range)), 0, 100);
            g_app->settings.save();
            g_app->keySound.configurePurr(g_app->settings.purrMode, g_app->settings.purrVolume);
        }), nullptr);
        g_signal_connect(app.setPurrVolume, "button-release-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
            g_app->keySound.previewPurr();
            return FALSE;
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setPurrVolume, 1, r++, 2, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("多键打字方式", "Multi-Key Typing", "Набор несколькими клавишами")), 0, r, 1, 1);
        app.setTypingLimbCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setTypingLimbCombo, TRUE);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setTypingLimbCombo), tr("后脚 + 尾巴（3键后脚 / 4键尾巴）", "Hind Foot + Tail (3-Key / 4-Key)", "Задняя лапа + хвост (3 клавиши / 4 клавиши)"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setTypingLimbCombo), tr("用第三只脚打字（仅后脚）", "3rd Hind Foot Only", "Только задняя лапа"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setTypingLimbCombo), tr("用尾巴打字（仅尾巴）", "Tail Typing Only", "Только хвост"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setTypingLimbCombo), tr("只用两只爪爪打字", "Two Front Paws Only", "Только две передние лапы"));
        g_signal_connect(app.setTypingLimbCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            int idx = gtk_combo_box_get_active(cb);
            if (idx >= 0 && idx <= 3) {
                g_app->settings.footEasterEgg = (idx == 0 || idx == 1);
                g_app->settings.tailEasterEgg = (idx == 0 || idx == 2);
                g_app->settings.save();
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setTypingLimbCombo, 1, r++, 2, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("数位板模式", "Tablet Mode", "Режим планшета")), 0, r, 1, 1);
        app.setTabletCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setTabletCombo, TRUE);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setTabletCombo), tr("自动检测（连接数位板时自动切换）", "Auto-Detect (Switch When Connected)", "Автоопределение (при подключении)"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setTabletCombo), tr("始终显示数位板与触控笔", "Always Show Tablet & Stylus", "Всегда показывать планшет и стилус"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setTabletCombo), tr("始终显示鼠标", "Always Show Mouse", "Всегда показывать мышь"));
        g_signal_connect(app.setTabletCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            int idx = gtk_combo_box_get_active(cb);
            if (idx >= 0 && idx <= 2) {
                g_app->settings.tabletMode = idx;
                g_app->settings.save();
                if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setTabletCombo, 1, r++, 2, 1);

        gtk_grid_attach(GTK_GRID(g),leftLabel(tr("手柄模式", "Gamepad Layout", "Раскладка геймпада")),0,r,1,1);
        app.setGamepadCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setGamepadCombo,TRUE);
        for (const auto* name : {tr("自动询问", "Ask Automatically", "Спрашивать при подключении"),"Xbox","PlayStation","Nintendo Switch",tr("关闭手柄模式", "Off", "Выключено")})
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setGamepadCombo),name);
        gtk_combo_box_set_active(GTK_COMBO_BOX(app.setGamepadCombo),app.settings.gamepad.mode);
        g_signal_connect(app.setGamepadCombo,"changed",G_CALLBACK(+[](GtkComboBox* combo,gpointer) {
            if (g_app->settingsUpdating) return;
            const int mode = gtk_combo_box_get_active(combo);
            if (mode < 0) return;
            g_app->settings.gamepad.mode = mode;
            g_app->gamepadDeferred = false;
            g_app->settings.save();
        }),nullptr);
        gtk_grid_attach(GTK_GRID(g),app.setGamepadCombo,1,r++,2,1);
    }

    // Tab 3: System
    {
        GtkWidget* g = makeTabGrid("system", tr("系统", "System", "Система"));
        int r = 0;

        app.setTopmostChk = gtk_check_button_new_with_label(tr("窗口置顶显示", "Always On Top", "Поверх всех окон"));
        g_signal_connect(app.setTopmostChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.alwaysOnTop = gtk_toggle_button_get_active(b);
            applyWindowScaleAndPos(*g_app, false);
        }), nullptr);
        app.setAutohideChk = gtk_check_button_new_with_label(tr("全屏应用时自动隐藏", "Auto-Hide in Fullscreen", "Скрывать в полноэкранном режиме"));
        g_signal_connect(app.setAutohideChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.autoHideFullscreen = gtk_toggle_button_get_active(b);
            g_app->lastFullscreenCheck = 0.0;
            g_app->settings.save();
            if (!g_app->settings.autoHideFullscreen && g_app->hiddenByFullscreen) {
                g_app->hiddenByFullscreen = false;
                if (g_app->isVisible) gtk_widget_show(g_app->window);
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setTopmostChk, 0, r, 1, 1);
        gtk_grid_attach(GTK_GRID(g), app.setAutohideChk, 1, r++, 2, 1);

        app.setClickThroughChk = gtk_check_button_new_with_label(tr("完全鼠标穿透 (Alt 临时解锁)", "Full Click-Through (Hold Alt)", "Полностью пропускать клики (зажмите Alt)"));
        g_signal_connect(app.setClickThroughChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.fullClickThrough = gtk_toggle_button_get_active(b);
            updateInputShape(*g_app);
            g_app->settings.save();
        }), nullptr);
        app.setAutostartChk = gtk_check_button_new_with_label(tr("开机自动启动", "Launch at Login", "Запускать при входе в систему"));
        g_signal_connect(app.setAutostartChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            setAutoStartEnabled(gtk_toggle_button_get_active(b));
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setClickThroughChk, 0, r, 1, 1);
        gtk_grid_attach(GTK_GRID(g), app.setAutostartChk, 1, r++, 2, 1);

        app.setAutoHeadphonesChk = gtk_check_button_new_with_label(tr("听歌自动戴耳机（音乐/媒体播放器）", "Auto Headphones on Music", "Наушники, когда играет музыка"));
        g_signal_connect(app.setAutoHeadphonesChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.autoHeadphonesOnMusic = gtk_toggle_button_get_active(b);
            if (!g_app->settings.autoHeadphonesOnMusic) g_app->physics.isMusicPlaying = false;
            g_app->settings.save();
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setAutoHeadphonesChk, 0, r++, 3, 1);

        app.setHighFpsChk = gtk_check_button_new_with_label(tr("高帧率 60fps（电脑卡顿时请关闭）", "High FPS 60fps", "Высокая частота кадров (60 fps)"));
        g_signal_connect(app.setHighFpsChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.highFrameRate = gtk_toggle_button_get_active(b);
            g_app->settings.save();
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setHighFpsChk, 0, r++, 3, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("OBS 直播模式", "OBS Capture", "Захват в OBS")), 0, r, 1, 1);
        app.setObsCombo = gtk_combo_box_text_new();
        gtk_widget_set_hexpand(app.setObsCombo, TRUE);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setObsCombo), tr("关闭（正常悬浮）", "Off (Normal Overlay)", "Выкл. (обычное окно поверх)"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setObsCombo), tr("OBS 透明窗口捕获", "OBS Transparent Window", "OBS: прозрачное окно"));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setObsCombo), tr("OBS 绿幕模式 (#00FF00)", "OBS Green Screen", "OBS: хромакей"));
        g_signal_connect(app.setObsCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            int idx = gtk_combo_box_get_active(cb);
            if (idx >= 0 && idx <= 2) {
                g_app->settings.obsCaptureMode = idx;
                if (idx == 0) g_app->settings.obsHideDesktop = false;
                g_app->settings.save();
                applyOBSMode(*g_app);
                refreshSettingsWindow(*g_app);
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setObsCombo, 1, r, 1, 1);
        app.setObsHideChk = gtk_check_button_new_with_label(tr("后台隐藏桌面", "Hide Desktop", "Скрыть на рабочем столе"));
        g_signal_connect(app.setObsHideChk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer) {
            if (g_app->settingsUpdating) return;
            g_app->settings.obsHideDesktop = gtk_toggle_button_get_active(b);
            g_app->settings.save();
            applyOBSMode(*g_app);
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setObsHideChk, 2, r++, 1, 1);

        gtk_grid_attach(GTK_GRID(g), leftLabel(tr("界面语言", "Language", "Язык / Language")), 0, r, 1, 1);
        app.setLangCombo = gtk_combo_box_text_new();
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setLangCombo), "简体中文");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setLangCombo), "English");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.setLangCombo), "Русский");
        g_signal_connect(app.setLangCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer) {
            if (g_app->settingsUpdating) return;
            int active = gtk_combo_box_get_active(cb);
            int newLang = kuro_i18n::clampLanguage(active);
            if (active >= 0 && newLang != g_app->settings.language) {
                g_app->settings.language = newLang;
                kuro_i18n::currentLanguage() = newLang;
                g_app->settings.save();
                if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
                GtkWidget* old = g_app->settingsWindow;
                if (old) gtk_widget_destroy(old);
                g_idle_add(+[](gpointer) -> gboolean { showSettingsWindow(); return G_SOURCE_REMOVE; }, nullptr);
            }
        }), nullptr);
        gtk_grid_attach(GTK_GRID(g), app.setLangCombo, 1, r, 1, 1);
        GtkWidget* dirsBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget* sDirBtn = gtk_button_new_with_label(tr("皮肤目录", "Skins", "Скины"));
        g_signal_connect(sDirBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            SkinLibrary::ensureDir();
            openUrlInBrowser(SkinLibrary::dir());
        }), nullptr);
        GtkWidget* kDirBtn = gtk_button_new_with_label(tr("键盘目录", "Keyboards", "Клавиатуры"));
        g_signal_connect(kDirBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
            KeyboardSkinLibrary::ensureDir();
            openUrlInBrowser(KeyboardSkinLibrary::directory());
        }), nullptr);
        gtk_box_pack_start(GTK_BOX(dirsBox), sDirBtn, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(dirsBox), kDirBtn, TRUE, TRUE, 0);
        gtk_grid_attach(GTK_GRID(g), dirsBox, 2, r++, 1, 1);
    }

    // Clean Bottom Action Bar (matches macOS & Windows 1:1, no emoji)
    GtkWidget* sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(outer), sep, FALSE, FALSE, 2);
    GtkWidget* footerRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.setBatchDeleteSkinBtn = gtk_button_new_with_label(tr("批量删除皮肤", "Batch Delete", "Удалить скины"));
    gtk_style_context_add_class(gtk_widget_get_style_context(app.setBatchDeleteSkinBtn), "kuro-danger");
    g_signal_connect(app.setBatchDeleteSkinBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
        confirmBatchDeleteSkins();
    }), nullptr);
    gtk_box_pack_start(GTK_BOX(footerRow), app.setBatchDeleteSkinBtn, FALSE, FALSE, 0);

    GtkWidget* importBtn = gtk_button_new_with_label(tr("导入皮肤…", "Import Skin…", "Импорт скина…"));
    gtk_style_context_add_class(gtk_widget_get_style_context(importBtn), "kuro-primary");
    g_signal_connect(importBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) { showDressingRoom(); }), nullptr);
    gtk_box_pack_end(GTK_BOX(footerRow), importBtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outer), footerRow, FALSE, FALSE, 0);

    refreshSettingsWindow(app);
    gtk_widget_show_all(win);
    gtk_window_present(GTK_WINDOW(win));
}

static void showChangelogDialog() {
    if (!g_app) return;
    g_app->settings.lastSeenChangelogVersion = APP_VERSION;
    g_app->settings.save();
    const int lang = kuro_i18n::clampLanguage(g_app->settings.language);
    auto tr = [&](const char* zh, const char* eng, const char* ru) -> const char* { return kuro_i18n::pick(lang, zh, eng, ru); };
    std::string heading = std::string(tr("✨ KuroCat v", "✨ What's New in KuroCat v", "✨ Что нового в KuroCat v")) + APP_VERSION + (lang == kuro_i18n::LANG_ZH ? " 更新日志" : "");
    std::string body = tr(
        "• 专属音乐软件耳机识别：不再被小猫呼噜声、键盘声或全局 ALSA/PipeWire 占麦误触发戴耳机，仅在白名单音乐播放器通过 MPRIS 播放时戴上耳机。\n\n"
        "• 键盘音效升级 + 新增「麻将音」：红/茶/青轴改用腔体共振合成并大幅减少白噪感，拉开红轴沉稳与茶轴木质段落差异，设置 → 互动新增「麻将音（厚润 · 咯哒）」。\n\n"
        "• 音频与渲染修复：修复自定义皮肤头部花纹转头时冻结偏移、ALSA 异常恢复丢音频块、设备临时不可用后永久静音以及呼噜音量为 0 仍占声卡问题。",
        "• Dedicated Music-Player Headphone Detection: KuroCat's own purr, key sounds, and generic ALSA/PipeWire playback no longer trigger headphones; headphones now require a trusted MPRIS music player with Playing status.\n\n"
        "• Refined Switch Sounds + New \"Mahjong\" Profile: Damped modal cavity synthesis replaces noisy broadband hiss across Linear / Tactile / Clicky, plus a new \"Mahjong (Marbly Thock)\" switch option.\n\n"
        "• Audio & Rendering Fixes: Fixed frozen head markings when turning head on custom skins, ALSA recovery frame drops, permanent mute after transient device unavailability, and zero-volume purr holding the audio device.",
        "• Определение музыкальных плееров: собственное мурлыканье, звук клавиш и фоновые процессы больше не включают наушники — проверяется статус Playing в MPRIS у доверенных плееров.\n\n"
        "• Улучшенный звук клавиш + «Маджонг»: переработан синтез красных, коричневых и синих свитчей (меньше белого шума) и добавлен профиль «Маджонг (гулкий клик)».\n\n"
        "• Исправления звука и графики: устранено замирание узоров головы при повороте в пользовательских скинах, потеря кадров ALSA при восстановлении и удержание аудиоустройства при нулевой громкости."
    );
    GtkWidget* dlg = gtk_message_dialog_new(
        nullptr, GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_INFO, GTK_BUTTONS_NONE,
        "%s", heading.c_str());
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", body.c_str());
    gtk_dialog_add_button(GTK_DIALOG(dlg), tr("打开设置", "Open Settings", "Открыть настройки"), GTK_RESPONSE_ACCEPT);
    gtk_dialog_add_button(GTK_DIALOG(dlg), tr("知道了", "Got It", "Понятно"), GTK_RESPONSE_CLOSE);
    g_signal_connect(dlg, "response", G_CALLBACK(+[](GtkDialog* d, gint resp, gpointer) {
        if (resp == GTK_RESPONSE_ACCEPT) showSettingsWindow();
        gtk_widget_destroy(GTK_WIDGET(d));
    }), nullptr);
    gtk_widget_show_all(dlg);
}

static void showPopupMenu(LinuxApp& app, GdkEventButton* evt) {
    GtkWidget* menu = gtk_menu_new();

    auto addDisabled = [&](const std::string& label) {
        GtkWidget* it = gtk_menu_item_new_with_label(label.c_str());
        gtk_widget_set_sensitive(it, FALSE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), it);
    };
    auto addSep = [&]() {
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    };
    auto addAction = [&](const char* label, GCallback cb, gpointer data = nullptr) {
        GtkWidget* it = gtk_menu_item_new_with_label(label);
        g_signal_connect(it, "activate", cb, data);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), it);
    };

    const int lang = kuro_i18n::clampLanguage(app.settings.language);
    auto tr = [&](const char* zh, const char* eng, const char* ru) -> const char* { return kuro_i18n::pick(lang, zh, eng, ru); };

    addDisabled(app.input.statusText());
    {
        const std::string today = std::to_string(app.input.totalKeystrokesToday);
        const std::string kpm = std::to_string(app.input.currentKPM());
        const std::string pets = std::to_string(app.physics.totalPetSessions);
        addDisabled(TS("今日击键 " + today + "  ·  KPM " + kpm + "  ·  摸猫 " + pets + " 次",
                       "Today " + today + "  ·  KPM " + kpm + "  ·  Pets " + pets,
                       "Сегодня " + today + "  ·  KPM " + kpm + "  ·  Погладили " + pets));
    }
    addSep();

    addAction(app.isVisible ? tr("隐藏桌宠", "Hide Pet", "Скрыть питомца") : tr("显示桌宠", "Show Pet", "Показать питомца"), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
        g_app->isVisible = !g_app->isVisible;
        g_app->hiddenByFullscreen = false;
        if (g_app->isVisible) gtk_widget_show(g_app->window);
        else gtk_widget_hide(g_app->window);
    }));

    // Quick Cat Skin switcher submenu
    {
        GtkWidget* sub = gtk_menu_new();
        bool customActive = app.skins.find(app.settings.customSkin) != nullptr;
        auto addCoat = [&](const char* lbl, CatCoatTheme c) {
            GtkWidget* it = gtk_check_menu_item_new_with_label(lbl);
            gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(it), !customActive && app.settings.coatTheme == c);
            g_signal_connect(it, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer p) {
                auto coat = (CatCoatTheme)(intptr_t)p;
                g_app->settings.overrideSkinIris = false;
                g_app->settings.coatTheme = coat;
                g_app->settings.customSkin.clear();
                g_app->settings.eyeTheme = coat == CatCoatTheme::Siamese ? EyeColorTheme::SiameseBlue :
                    (coat == CatCoatTheme::ClassicBlack ? EyeColorTheme::NeonChartreuse :
                    (coat == CatCoatTheme::Shorthair ? EyeColorTheme::ReferenceHazel : EyeColorTheme::WarmAmber));
                g_app->settings.save();
                updateInputShape(*g_app);
                refreshDressingRoom(*g_app);
            }), (gpointer)(intptr_t)c);
            gtk_menu_shell_append(GTK_MENU_SHELL(sub), it);
        };
        addCoat(tr("经典小黑猫 (原版)", "Classic Black Cat", "Классический чёрный кот"), CatCoatTheme::ClassicBlack);
        addCoat(tr("挖煤暹罗猫", "Siamese Cat", "Сиамский кот"), CatCoatTheme::Siamese);
        addCoat(tr("美短（银虎斑加白）", "Silver Tabby Shorthair", "Серебристый табби с белым"), CatCoatTheme::Shorthair);
        addCoat(tr("橘白猫", "Orange & White Cat", "Рыже-белый кот"), CatCoatTheme::OrangeWhite);
        if (!app.skins.skins.empty()) gtk_menu_shell_append(GTK_MENU_SHELL(sub), gtk_separator_menu_item_new());
        for (const SkinSpec& s : app.skins.skins) {
            GtkWidget* it = gtk_check_menu_item_new_with_label(s.name.c_str());
            gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(it), app.settings.customSkin == s.id);
            g_object_set_data_full(G_OBJECT(it), "skin-id", g_strdup(s.id.c_str()), g_free);
            g_signal_connect(it, "activate", G_CALLBACK(+[](GtkMenuItem* item, gpointer) {
                selectCustomSkin(*g_app, (const char*)g_object_get_data(G_OBJECT(item), "skin-id"));
            }), nullptr);
            gtk_menu_shell_append(GTK_MENU_SHELL(sub), it);
        }
        gtk_menu_shell_append(GTK_MENU_SHELL(sub), gtk_separator_menu_item_new());
        if (!app.skins.skins.empty()) {
            GtkWidget* delSub = gtk_menu_new();
            for (const SkinSpec& s : app.skins.skins) {
                GtkWidget* di = gtk_menu_item_new_with_label(s.name.c_str());
                g_object_set_data_full(G_OBJECT(di), "skin-id", g_strdup(s.id.c_str()), g_free);
                g_signal_connect(di, "activate", G_CALLBACK(+[](GtkMenuItem* item, gpointer) {
                    confirmDeleteSkin((const char*)g_object_get_data(G_OBJECT(item), "skin-id"));
                }), nullptr);
                gtk_menu_shell_append(GTK_MENU_SHELL(delSub), di);
            }
            GtkWidget* delParent = gtk_menu_item_new_with_label(tr("删除已导入皮肤…", "Delete Imported Skin…", "Удалить импортированный скин…"));
            gtk_menu_item_set_submenu(GTK_MENU_ITEM(delParent), delSub);
            gtk_menu_shell_append(GTK_MENU_SHELL(sub), delParent);

            GtkWidget* batchDelItem = gtk_menu_item_new_with_label(tr("📦 批量删除皮肤…", "📦 Batch Delete Skins…", "📦 Удалить несколько скинов…"));
            g_signal_connect(batchDelItem, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer) { confirmBatchDeleteSkins(); }), nullptr);
            gtk_menu_shell_append(GTK_MENU_SHELL(sub), batchDelItem);
        }
        GtkWidget* importItem = gtk_menu_item_new_with_label(tr("导入皮肤 / 换装间…", "Import Skin / Wardrobe…", "Импорт скина / гардероб…"));
        g_signal_connect(importItem, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer) { showDressingRoom(); }), nullptr);
        gtk_menu_shell_append(GTK_MENU_SHELL(sub), importItem);

        GtkWidget* subWorkshopItem = gtk_menu_item_new_with_label(tr("打开皮肤工坊…", "Open Skin Workshop…", "Открыть мастерскую скинов…"));
        g_signal_connect(subWorkshopItem, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            openUrlInBrowser("https://chanke17.github.io/KuroCat-Workshop/");
        }), nullptr);
        gtk_menu_shell_append(GTK_MENU_SHELL(sub), subWorkshopItem);

        GtkWidget* parent = gtk_menu_item_new_with_label(tr("猫咪皮肤 🐱", "Cat Skin 🐱", "Скин кота 🐱"));
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(parent), sub);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), parent);
    }

    addAction(tr("🎨 皮肤工坊（制作皮肤）…", "🎨 Skin Workshop (Create Skins)…", "🎨 Мастерская скинов (создать свой)…"), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
        openUrlInBrowser("https://chanke17.github.io/KuroCat-Workshop/");
    }));

    addAction(tr("🌐 软件官网 (kurocat.cc)", "🌐 Website (kurocat.cc)", "🌐 Сайт (kurocat.cc)"), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
        openUrlInBrowser("https://kurocat.cc");
    }));

    {
        GtkWidget* lvlItem = gtk_check_menu_item_new_with_label(tr("键盘水平摆放", "Level Keyboard", "Ровная клавиатура"));
        gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(lvlItem), app.settings.levelKeyboard);
        g_signal_connect(lvlItem, "toggled", G_CALLBACK(+[](GtkCheckMenuItem* item, gpointer) {
            g_app->settings.levelKeyboard = gtk_check_menu_item_get_active(item);
            KeyboardLayout::levelKeyboard() = g_app->settings.levelKeyboard;
            g_app->settings.save();
            if (g_app->drawArea) gtk_widget_queue_draw(g_app->drawArea);
            refreshSettingsWindow(*g_app);
        }), nullptr);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), lvlItem);
    }

    addAction(tr("⚙️ 设置…", "⚙️ Settings…", "⚙️ Настройки…"), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
        showSettingsWindow();
    }));

    addSep();
    {
        std::string clLbl = std::string(tr("✨ 更新日志 (v", "✨ What's New (v", "✨ Что нового (v")) + APP_VERSION + ")";
        addAction(clLbl.c_str(), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            showChangelogDialog();
        }));
    }
    if (!app.availableUpdateVersion.empty()) {
        std::string lbl = app.isUpdating
            ? (std::string(tr("⏳ 正在下载更新 ", "⏳ Downloading update ", "⏳ Загрузка обновления ")) + app.availableUpdateVersion + "...")
            : (std::string(tr("🆕 发现新版本 ", "🆕 Update Available ", "🆕 Доступно обновление ")) + app.availableUpdateVersion);
        if (app.isUpdating) {
            GtkWidget* item = gtk_menu_item_new_with_label(lbl.c_str());
            gtk_widget_set_sensitive(item, FALSE);
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
        } else {
            addAction(lbl.c_str(), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
                startInAppUpdate();
            }));
        }
    } else if (app.isCheckingUpdates) {
        GtkWidget* item = gtk_menu_item_new_with_label(tr("⏳ 正在检查更新...", "⏳ Checking for Updates...", "⏳ Проверка обновлений..."));
        gtk_widget_set_sensitive(item, FALSE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    } else {
        std::string lbl = std::string(tr("检查更新 (当前 v", "Check for Updates (v", "Проверить обновления (v")) + APP_VERSION + ")";
        addAction(lbl.c_str(), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            startAsyncUpdateCheck(true, 0);
        }));
    }
    addSep();
    addAction(tr("退出 KuroCat", "Quit KuroCat", "Выйти из KuroCat"), G_CALLBACK(+[](GtkMenuItem*, gpointer) {
        releaseSingleInstance();
        gtk_main_quit();
    }));

    gtk_widget_show_all(menu);
    if (evt) {
        gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent*)evt);
    } else {
        gtk_menu_popup_at_pointer(GTK_MENU(menu), nullptr);
    }
}

static gboolean onDraw(GtkWidget* widget, cairo_t* cr, gpointer) {
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    if (g_app && g_app->settings.obsCaptureMode == 2) {
        cairo_set_source_rgba(cr, 0.0, 1.0, 0.0, 1.0);
    } else {
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.0);
    }
    cairo_paint(cr);
    cairo_restore(cr);

    cairo_save(cr);
    cairo_scale(cr, (double)w / CatPhysics::CanvasWidth, (double)h / CatPhysics::CanvasHeight);
    CatRenderer::draw(cr, g_app->physics, g_app->settings, activeSkin(*g_app), activeKeyboardSkin(*g_app));
    const auto& quota = g_app->quota;
    if (quota.count > 0) {
        const auto& skin = activeSkin(*g_app);
        const auto head = CatRenderer::headPosition(g_app->physics, skin);
        auto pos = kurocat_quota_origin(head.x, head.y, skin.shape.headScale, skin.shape.earSize,
            g_app->physics.lieIntensity.value, g_app->settings.flipHorizontal, g_app->settings.rotationDeg, 0, quota.count);
        g_app->drawnQuotaOrigin = pos;
        cairo_translate(cr, pos.x, pos.y);
        roundedRectPath(cr, 0, 0, KuroQuotaCellWidth * quota.count, KuroQuotaHeight, 15);
        cairo_set_source_rgba(cr, 0.085, 0.085, 0.085, 0.94);
        cairo_fill(cr);
        auto* layout = pango_cairo_create_layout(cr);
        auto* font = pango_font_description_from_string("Sans Medium");
        auto text = [&](const char* value, double x, double y, double size, double gray, PangoWeight weight,
                        bool accent = false, bool trailing = false) {
            if (!*value) return;
            pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
            pango_font_description_set_weight(font, weight);
            pango_layout_set_font_description(layout, font);
            pango_layout_set_text(layout, value, -1);
            if (accent) cairo_set_source_rgb(cr, 0.63, 0.81, 1);
            else cairo_set_source_rgb(cr, gray, gray, gray);
            if (trailing) {
                int width;
                pango_layout_get_pixel_size(layout, &width, nullptr);
                x -= width;
            }
            cairo_move_to(cr, x, y);
            pango_cairo_show_layout(cr, layout);
        };
        constexpr double pi = 3.141592653589793;
        cairo_set_line_width(cr, 3);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        for (int i = 0; i < quota.count; ++i) {
            const auto& dial = quota.dials[i];
            double x = i * KuroQuotaCellWidth;
            cairo_set_source_rgb(cr, 0.36, 0.36, 0.36);
            cairo_arc(cr, x + 20, 19, 10, 0, 2 * pi);
            cairo_stroke(cr);
            if (dial.remaining > 0) {
                cairo_set_source_rgb(cr, (dial.rgb >> 16) / 255.0, ((dial.rgb >> 8) & 255) / 255.0, (dial.rgb & 255) / 255.0);
                cairo_arc(cr, x + 20, 19, 10, -pi / 2, -pi / 2 + dial.remaining * pi / 50);
                cairo_stroke(cr);
            }
            text(dial.title, x + 37, 4, 10.5, 0.81, PANGO_WEIGHT_MEDIUM);
            text(dial.value, x + 37, 15, 16, 1, PANGO_WEIGHT_SEMIBOLD);
        }
        int selected = g_app->quotaHover.visible;
        if (auto tip = kurocat_quota_tip(selected, g_app->settings.language, std::time(nullptr), g_app->quotaHover.page); tip.height > 0) {
            auto p = kurocat_quota_tip_origin(pos, selected, tip.height, 0);
            cairo_translate(cr, p.x - pos.x, p.y - pos.y);
            roundedRectPath(cr, 0.5, 0.5, KuroQuotaTipWidth - 1, tip.height - 1, 10);
            cairo_set_source_rgba(cr, 0.075, 0.088, 0.11, 0.98);
            cairo_fill_preserve(cr);
            cairo_set_line_width(cr, 1);
            cairo_set_source_rgba(cr, 0.52, 0.52, 0.52, 0.55);
            cairo_stroke(cr);
            text(tip.heading, 12, 7, 10.5, 1, PANGO_WEIGHT_MEDIUM, true);
            text(tip.reset, 12, 22, 16, 1, PANGO_WEIGHT_SEMIBOLD);
            text(tip.countdown, 12, 45, 11, 0.77, PANGO_WEIGHT_NORMAL);
            cairo_set_source_rgba(cr, 1, 1, 1, 0.15);
            cairo_rectangle(cr, 12, 65, KuroQuotaTipWidth - 24, 0.7);
            cairo_fill(cr);
            text(tip.cardsLabel, 12, 72, 10.5, 0.77, PANGO_WEIGHT_MEDIUM);
            text(tip.countLabel, KuroQuotaTipWidth - 12, 72, 10.5, 1, PANGO_WEIGHT_SEMIBOLD, true, true);
            for (int i = 0; i < tip.rowCount; ++i) {
                const double y = 90 + 18 * i;
                roundedRectPath(cr, 12, y, 22, 15, 4);
                cairo_set_source_rgba(cr, 0.63, 0.81, 1, 0.13);
                cairo_fill(cr);
                text(tip.rows[i].number, 16, y + 1, 9.5, 1, PANGO_WEIGHT_MEDIUM, true);
                text(tip.rows[i].expiry, 42, y, 11.5, 1, PANGO_WEIGHT_MEDIUM);
            }
        }
        pango_font_description_free(font);
        g_object_unref(layout);
    }
    cairo_restore(cr);
    return FALSE;
}

static void dismissEditBoxOnOutsideClick(LinuxApp& app) {
    if (!app.settings.isEditMode || app.isDragging || app.isRotating || app.activeResizeCorner >= 0) return;
    GdkWindow* overlay = gtk_widget_get_window(app.window);
    if (!overlay) return;
    GdkSeat* seat = gdk_display_get_default_seat(gdk_window_get_display(overlay));
    GdkDevice* pointer = seat ? gdk_seat_get_pointer(seat) : nullptr;
    if (!pointer) return;

    gint x = 0, y = 0;
    GdkWindow* underPointer = gdk_device_get_window_at_position(pointer, &x, &y);
    if (underPointer && gdk_window_get_toplevel(underPointer) == overlay) {
        gint originX = 0, originY = 0, overlayX = 0, overlayY = 0;
        gdk_window_get_origin(underPointer, &originX, &originY);
        gdk_window_get_origin(overlay, &overlayX, &overlayY);
        const Pt point = {
            (x + originX - overlayX) * CatPhysics::CanvasWidth / gdk_window_get_width(overlay),
            (y + originY - overlayY) * CatPhysics::CanvasHeight / gdk_window_get_height(overlay)
        };
        if (CatRenderer::hitTestEditOverlay(point) >= 0) return;
    }
    app.settings.isEditMode = false;
    updateInputShape(app);
    gtk_widget_queue_draw(app.drawArea);
}

static gboolean onButtonPress(GtkWidget*, GdkEventButton* evt, gpointer) {
    if (evt->button == 3) {
        showPopupMenu(*g_app, evt);
        return TRUE;
    }
    if (evt->button == 1 && evt->type == GDK_2BUTTON_PRESS) {
        if (g_app->settings.isEditMode && g_app->winW > 0 && g_app->winH > 0) {
            Pt rawCp = {
                (float)(evt->x / (double)g_app->winW * CatPhysics::CanvasWidth),
                (float)(evt->y / (double)g_app->winH * CatPhysics::CanvasHeight)
            };
            if (CatRenderer::hitTestEditOverlay(rawCp) == 20) {
                g_app->isRotating = false;
                g_app->settings.rotationDeg = 0.0f;
                g_app->settings.save();
                updateInputShape(*g_app);
                gtk_widget_queue_draw(g_app->drawArea);
                refreshSettingsWindow(*g_app);
                return TRUE;
            }
        }
        g_app->settings.isEditMode = !g_app->settings.isEditMode;
        updateInputShape(*g_app);
        gtk_widget_queue_draw(g_app->drawArea);
        return TRUE;
    }
    if (evt->button == 1 && (g_app->settings.isEditMode || !g_app->settings.fullClickThrough || g_app->clickThroughTemporarilyUnlocked)) {
        if (g_app->settings.isEditMode && g_app->winW > 0 && g_app->winH > 0) {
            Pt rawCp = {
                (float)(evt->x / (double)g_app->winW * CatPhysics::CanvasWidth),
                (float)(evt->y / (double)g_app->winH * CatPhysics::CanvasHeight)
            };
            int hit = CatRenderer::hitTestEditOverlay(rawCp);
            if (hit == 20) {
                g_app->isRotating = true;
                g_app->rotateMoved = false;
                int wx = 0, wy = 0, ww = 0, wh = 0;
                gtk_window_get_position(GTK_WINDOW(g_app->window), &wx, &wy);
                gtk_window_get_size(GTK_WINDOW(g_app->window), &ww, &wh);
                double cx = wx + ww * 0.5;
                double cy = wy + wh * 0.5;
                g_app->rotateStartAngle = std::atan2(evt->y_root - cy, evt->x_root - cx);
                g_app->rotateStartDeg = g_app->settings.rotationDeg;
                return TRUE;
            }
            if (hit >= 0 && hit <= 3) {
                g_app->activeResizeCorner = hit;
                int wx = 0, wy = 0, ww = 0, wh = 0;
                gtk_window_get_position(GTK_WINDOW(g_app->window), &wx, &wy);
                gtk_window_get_size(GTK_WINDOW(g_app->window), &ww, &wh);
                if (hit == 0) { g_app->resizeAnchorX = wx + ww; g_app->resizeAnchorY = wy + wh; }
                else if (hit == 1) { g_app->resizeAnchorX = wx; g_app->resizeAnchorY = wy + wh; }
                else if (hit == 2) { g_app->resizeAnchorX = wx + ww; g_app->resizeAnchorY = wy; }
                else { g_app->resizeAnchorX = wx; g_app->resizeAnchorY = wy; }
                return TRUE;
            }
            if (hit < 0) {
                g_app->settings.isEditMode = false;
                updateInputShape(*g_app);
                gtk_widget_queue_draw(g_app->drawArea);
                return TRUE;
            }
        }
        g_app->isDragging = true;
        g_app->dragStartRootX = evt->x_root;
        g_app->dragStartRootY = evt->y_root;
        g_app->lastDragRootX = evt->x_root;
        g_app->lastDragRootY = evt->y_root;
        gtk_window_get_position(GTK_WINDOW(g_app->window), &g_app->dragStartWinX, &g_app->dragStartWinY);
        g_app->physics.setDragging(g_app->settings.enableDragAnimation, 0.0f, 0.0f);
        return TRUE;
    }
    return FALSE;
}

static gboolean onMotionNotify(GtkWidget*, GdkEventMotion* evt, gpointer) {
    g_app->input.noteLocalPointerMotion(static_cast<float>(evt->x_root), static_cast<float>(evt->y_root));
    if (g_app->isRotating) {
        int wx = 0, wy = 0, ww = 0, wh = 0;
        gtk_window_get_position(GTK_WINDOW(g_app->window), &wx, &wy);
        gtk_window_get_size(GTK_WINDOW(g_app->window), &ww, &wh);
        double cx = wx + ww * 0.5;
        double cy = wy + wh * 0.5;
        double angle = std::atan2(evt->y_root - cy, evt->x_root - cx);
        double deltaDeg = (angle - g_app->rotateStartAngle) * (180.0 / 3.14159265358979323846);
        while (deltaDeg > 180.0) deltaDeg -= 360.0;
        while (deltaDeg < -180.0) deltaDeg += 360.0;
        if (std::fabs(deltaDeg) > 1.5) g_app->rotateMoved = true;
        if (g_app->rotateMoved) {
            double deg = (double)g_app->rotateStartDeg + deltaDeg;
            while (deg > 180.0) deg -= 360.0;
            while (deg <= -180.0) deg += 360.0;
            const double snaps[5] = { 0.0, 90.0, -90.0, 180.0, -180.0 };
            for (double s : snaps) {
                if (std::fabs(deg - s) <= 5.0) { deg = (s == -180.0 ? 180.0 : s); break; }
            }
            g_app->settings.rotationDeg = (float)deg;
            gtk_widget_queue_draw(g_app->drawArea);
        }
        return TRUE;
    }
    if (g_app->activeResizeCorner >= 0) {
        double dx = std::fabs(evt->x_root - g_app->resizeAnchorX);
        double dy = std::fabs(evt->y_root - g_app->resizeAnchorY);
        float newScale = std::clamp((float)std::max(dx / CatPhysics::CanvasWidth, dy / CatPhysics::CanvasHeight), 0.45f, 2.50f);
        int nw = (int)std::round(CatPhysics::CanvasWidth * newScale);
        int nh = (int)std::round(CatPhysics::CanvasHeight * newScale);
        int nx = (g_app->activeResizeCorner == 0 || g_app->activeResizeCorner == 2)
            ? (int)std::round(g_app->resizeAnchorX - nw) : (int)std::round(g_app->resizeAnchorX);
        int ny = (g_app->activeResizeCorner == 0 || g_app->activeResizeCorner == 1)
            ? (int)std::round(g_app->resizeAnchorY - nh) : (int)std::round(g_app->resizeAnchorY);
        g_app->settings.scale = newScale;
        gtk_window_resize(GTK_WINDOW(g_app->window), nw, nh);
        gtk_window_move(GTK_WINDOW(g_app->window), nx, ny);
        return TRUE;
    }
    if (g_app->isDragging) {
        int nx = g_app->dragStartWinX + (int)std::round(evt->x_root - g_app->dragStartRootX);
        int ny = g_app->dragStartWinY + (int)std::round(evt->y_root - g_app->dragStartRootY);
        float dx = (float)(evt->x_root - g_app->lastDragRootX);
        float dy = (float)(evt->y_root - g_app->lastDragRootY);
        g_app->lastDragRootX = evt->x_root;
        g_app->lastDragRootY = evt->y_root;
        float rad = -g_app->settings.rotationDeg * (3.14159265f / 180.0f);
        float c = std::cos(rad), s = std::sin(rad);
        float localDx = dx * c - dy * s;
        float localDy = dx * s + dy * c;
        g_app->physics.setDragging(g_app->settings.enableDragAnimation, g_app->settings.flipHorizontal ? -localDx : localDx, localDy);
        gtk_window_move(GTK_WINDOW(g_app->window), nx, ny);
        return TRUE;
    }
    return FALSE;
}

static gboolean onButtonRelease(GtkWidget*, GdkEventButton* evt, gpointer) {
    if (evt->button == 1 && g_app->isRotating) {
        g_app->isRotating = false;
        if (!g_app->rotateMoved) {
            g_app->settings.flipHorizontal = !g_app->settings.flipHorizontal;
        }
        g_app->settings.save();
        updateInputShape(*g_app);
        gtk_widget_queue_draw(g_app->drawArea);
        refreshSettingsWindow(*g_app);
        return TRUE;
    }
    if (evt->button == 1 && g_app->activeResizeCorner >= 0) {
        g_app->activeResizeCorner = -1;
        gtk_window_get_position(GTK_WINDOW(g_app->window), &g_app->settings.posX, &g_app->settings.posY);
        g_app->settings.save();
        updateInputShape(*g_app);
        refreshSettingsWindow(*g_app);
        return TRUE;
    }
    if (evt->button == 1 && g_app->isDragging) {
        g_app->isDragging = false;
        g_app->physics.setDragging(false, 0.0f);
        gtk_window_get_position(GTK_WINDOW(g_app->window), &g_app->settings.posX, &g_app->settings.posY);
        g_app->settings.save();
        refreshSettingsWindow(*g_app);
        return TRUE;
    }
    return FALSE;
}

static gboolean onScrollEvent(GtkWidget*, GdkEventScroll* evt, gpointer) {
    if (!g_app) return FALSE;
    bool altHeld = (evt->state & GDK_MOD1_MASK) != 0;
    if (g_app->settings.fullClickThrough && !altHeld) return FALSE;
    double step = 0.0;
    if (evt->direction == GDK_SCROLL_UP) step = 0.06;
    else if (evt->direction == GDK_SCROLL_DOWN) step = -0.06;
    else if (evt->direction == GDK_SCROLL_SMOOTH) step = -evt->delta_y * 0.06;
    if (std::fabs(step) < 0.0005) return FALSE;
    float factor = 1.0f + std::clamp((float)step, -0.25f, 0.25f);
    g_app->settings.scale = std::clamp(g_app->settings.scale * factor, 0.45f, 2.50f);
    applyWindowScaleAndPos(*g_app, true);
    refreshSettingsWindow(*g_app);
    return TRUE;
}

static void refreshWindowGeometry(LinuxApp& app) {
    if (!app.window) return;
    gtk_window_get_position(GTK_WINDOW(app.window), &app.winX, &app.winY);
    gtk_window_get_size(GTK_WINDOW(app.window), &app.winW, &app.winH);
    app.lastGeometryRefresh = nowSeconds();
}

/// Adaptive frame pacing. The old fixed 60fps redraw of a translucent always-on-top window made
/// software-composited desktops (统信 UOS / 麒麟 on weak or 国产 GPUs, VMs) so slow that only
/// typing still worked. Now: 30fps while the user is typing/moving/petting, 20fps when idle,
/// 10fps when the cat is asleep, 4fps when hidden. "高帧率 60fps" in the menu restores 60fps.
static guint desiredFrameIntervalMs(const LinuxApp& app) {
    if (!app.isVisible || app.hiddenByFullscreen) return 250;
    if (app.settings.highFrameRate) return 16;
    double now = nowSeconds();
    bool busy = app.isDragging || app.demoActive || !app.input.activeKeys.empty()
        || app.input.leftMouseDown || app.input.rightMouseDown || app.input.otherMouseDown
        || (now - app.input.lastAnyInputTime()) < 2.5
        || !app.physics.floatingKeycaps.empty() || !app.physics.tabletTrail.empty()
        || app.physics.scruffDrag.value > 0.02f || app.physics.scruffDropTimer > 0.01f
        || app.physics.scruffDizzyIntensity.value > 0.02f || app.physics.mousePressMiddle.value > 0.02f
        || app.physics.douniSlapTimer > 0.01f || app.physics.kbSparkTimer > 0.005f
        || std::fabs(app.physics.kbImpactY.value) > 0.01f
        || std::fabs(app.physics.kbImpactTilt.value) > 0.01f
        || (app.physics.douniLoafBlend.value > 0.01f && app.physics.douniLoafBlend.value < 0.99f)
        || std::fabs(app.physics.douniLoafBlend.velocity) > 0.02f
        || (app.physics.douniMouseBlend.value > 0.01f && app.physics.douniMouseBlend.value < 0.99f)
        || std::fabs(app.physics.douniMouseBlend.velocity) > 0.05f
        || std::fabs(app.physics.douniLeftRaise.velocity) > 0.05f
        || std::fabs(app.physics.douniRightRaise.velocity) > 0.05f
        || app.physics.huntIntensity.value > 0.02f
        || app.physics.dizzyIntensity.value > 0.02f
        || app.physics.angerIntensity.value > 0.02f
        || app.physics.petHeadIntensity > 0.02f || app.physics.petBodyIntensity > 0.02f
        || app.physics.isSkinSwapping();
    if (busy) return 33;
    // Headphone nod/sway is continuous motion: keep it at 30fps instead of the 20fps idle rate (#52).
    if (app.physics.musicIntensity > 0.01f || app.physics.isMusicPlaying) return 33;
    if (app.physics.sleepiness > 0.6f) return 100;
    return 50;
}

static bool isX11ShowingDesktop() {
    GdkDisplay* gdpy = gdk_display_get_default();
    if (!gdpy || !GDK_IS_X11_DISPLAY(gdpy)) return false;
    Display* dpy = GDK_DISPLAY_XDISPLAY(gdpy);
    if (!dpy) return false;
    static Atom aShowDesk = 0;
    if (aShowDesk == 0) aShowDesk = XInternAtom(dpy, "_NET_SHOWING_DESKTOP", True);
    if (aShowDesk == 0) return false;
    Atom actualType = 0;
    int actualFormat = 0;
    unsigned long nItems = 0, bytesAfter = 0;
    unsigned char* prop = nullptr;
    bool showing = false;
    if (XGetWindowProperty(dpy, DefaultRootWindow(dpy), aShowDesk, 0, 1, False, XA_CARDINAL,
                           &actualType, &actualFormat, &nItems, &bytesAfter, &prop) == Success && prop) {
        if (nItems >= 1 && *(unsigned long*)prop != 0) showing = true;
        XFree(prop);
    }
    return showing;
}

static void keepPetVisibleOnShowDesktop(LinuxApp& app) {
    if (!app.window || !app.isVisible || app.hiddenByFullscreen) return;
    if (!app.settings.alwaysOnTop || app.settings.obsCaptureMode > 0) return;
    GdkWindow* gw = gtk_widget_get_window(app.window);
    if (!gw) return;
    GdkWindowState st = gdk_window_get_state(gw);
    bool iconified = (st & GDK_WINDOW_STATE_ICONIFIED) != 0;
    bool withdrawn = (st & GDK_WINDOW_STATE_WITHDRAWN) != 0;
    bool notAbove = (st & GDK_WINDOW_STATE_ABOVE) == 0;
    if (iconified || withdrawn || notAbove || isX11ShowingDesktop()) {
        if (withdrawn) gtk_widget_show(app.window);
        if (iconified) gtk_window_deiconify(GTK_WINDOW(app.window));
        gtk_window_set_keep_above(GTK_WINDOW(app.window), TRUE);
        gdk_window_raise(gw);
    }
}

static gboolean onWindowStateEvent(GtkWidget*, GdkEventWindowState* ev, gpointer) {
    if (!g_app || !ev) return FALSE;
    if (g_app->isVisible && !g_app->hiddenByFullscreen && g_app->settings.alwaysOnTop && g_app->settings.obsCaptureMode == 0) {
        if ((ev->new_window_state & GDK_WINDOW_STATE_ICONIFIED) != 0) {
            // Kylin/UKUI Win+D or "Show Desktop" + clicking desktop minimizes UTILITY windows;
            // restore immediately so the desktop pet never vanishes.
            gtk_window_deiconify(GTK_WINDOW(g_app->window));
            gtk_window_set_keep_above(GTK_WINDOW(g_app->window), TRUE);
            if (GdkWindow* gw = gtk_widget_get_window(g_app->window)) gdk_window_raise(gw);
        }
    }
    return FALSE;
}

static std::string readLinuxProcBasename(uint32_t pid) {
    if (pid == 0) return {};
    char exePath[PATH_MAX] = {};
    const std::string linkPath = "/proc/" + std::to_string(pid) + "/exe";
    const ssize_t n = readlink(linkPath.c_str(), exePath, sizeof(exePath) - 1);
    if (n > 0) {
        exePath[n] = '\0';
        const char* slash = std::strrchr(exePath, '/');
        return slash ? std::string(slash + 1) : std::string(exePath);
    }
    std::ifstream comm("/proc/" + std::to_string(pid) + "/comm");
    std::string line;
    if (std::getline(comm, line)) return line;
    return {};
}

/// Detect playback strictly from a trusted dedicated music player exposing MPRIS over D-Bus.
/// Excludes KuroCat itself and never falls back to whole-device ALSA/PipeWire occupancy.
static bool isMprisMusicPlaying() {
    static GDBusConnection* bus = nullptr;
    if (!bus) {
        GError* err = nullptr;
        bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
        if (err) { g_error_free(err); return false; }
        if (!bus) return false;
    }
    GError* err = nullptr;
    GVariant* namesVar = g_dbus_connection_call_sync(
        bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "ListNames", nullptr, G_VARIANT_TYPE("(as)"), G_DBUS_CALL_FLAGS_NONE, 80, nullptr, &err);
    if (err) { g_error_free(err); return false; }
    if (!namesVar) return false;

    const uint32_t ownPid = static_cast<uint32_t>(getpid());
    bool playing = false;
    GVariantIter* iter = nullptr;
    g_variant_get(namesVar, "(as)", &iter);
    const gchar* name = nullptr;
    while (iter && g_variant_iter_loop(iter, "&s", &name)) {
        if (playing) continue;
        if (!name || std::strncmp(name, "org.mpris.MediaPlayer2.", 23) != 0) continue;

        guint32 ownerPid = 0;
        {
            GError* pidErr = nullptr;
            GVariant* pidVar = g_dbus_connection_call_sync(
                bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                "GetConnectionUnixProcessID", g_variant_new("(s)", name),
                G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 40, nullptr, &pidErr);
            if (pidErr) {
                g_error_free(pidErr);
            } else if (pidVar) {
                g_variant_get(pidVar, "(u)", &ownerPid);
                g_variant_unref(pidVar);
            }
        }
        if (ownerPid != 0 && ownerPid == ownPid) continue;

        std::string desktopEntry;
        {
            GError* dErr = nullptr;
            GVariant* dProp = g_dbus_connection_call_sync(
                bus, name, "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get",
                g_variant_new("(ss)", "org.mpris.MediaPlayer2", "DesktopEntry"),
                G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, 40, nullptr, &dErr);
            if (dErr) {
                g_error_free(dErr);
            } else if (dProp) {
                GVariant* inner = nullptr;
                g_variant_get(dProp, "(v)", &inner);
                if (inner) {
                    if (g_variant_is_of_type(inner, G_VARIANT_TYPE_STRING)) {
                        const gchar* s = g_variant_get_string(inner, nullptr);
                        if (s) desktopEntry = s;
                    }
                    g_variant_unref(inner);
                }
                g_variant_unref(dProp);
            }
        }

        const std::string procName = readLinuxProcBasename(ownerPid);
        if (!kuro_music::isTrustedLinuxMprisPlayer(name, desktopEntry, procName)) continue;

        GError* pErr = nullptr;
        GVariant* prop = g_dbus_connection_call_sync(
            bus, name, "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get",
            g_variant_new("(ss)", "org.mpris.MediaPlayer2.Player", "PlaybackStatus"),
            G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, 60, nullptr, &pErr);
        if (pErr) { g_error_free(pErr); continue; }
        if (prop) {
            GVariant* inner = nullptr;
            g_variant_get(prop, "(v)", &inner);
            if (inner) {
                if (g_variant_is_of_type(inner, G_VARIANT_TYPE_STRING)) {
                    const gchar* status = g_variant_get_string(inner, nullptr);
                    if (status && std::strcmp(status, "Playing") == 0) playing = true;
                }
                g_variant_unref(inner);
            }
            g_variant_unref(prop);
        }
    }
    if (iter) g_variant_iter_free(iter);
    g_variant_unref(namesVar);
    return playing;
}

static std::atomic<bool> g_musicPollerRunning{false};
static std::atomic<bool> g_musicCheckEnabled{false};
static std::atomic<bool> g_musicPlayingCached{false};
static std::thread g_musicPollerThread;

static void startMusicPoller() {
    if (g_musicPollerRunning.exchange(true)) return;
    g_musicPollerThread = std::thread([]() {
        double lastPlayingSeen = 0.0;
        while (g_musicPollerRunning.load()) {
            if (!g_musicCheckEnabled.load()) {
                lastPlayingSeen = 0.0;
                g_musicPlayingCached.store(false);
            } else {
                const double now = nowSeconds();
                if (isMprisMusicPlaying()) {
                    lastPlayingSeen = now;
                    g_musicPlayingCached.store(true);
                } else {
                    const bool wasPlaying = g_musicPlayingCached.load();
                    if (!wasPlaying || (now - lastPlayingSeen) >= 1.8) {
                        g_musicPlayingCached.store(false);
                    }
                }
            }
            for (int i = 0; i < 9 && g_musicPollerRunning.load(); ++i) {
                usleep(100 * 1000);
            }
        }
    });
}

static void stopMusicPoller() {
    g_musicPollerRunning.store(false);
    if (g_musicPollerThread.joinable()) g_musicPollerThread.join();
}

static gboolean onFrameTick(gpointer);

static void scheduleFrames(guint intervalMs) {
    g_frameIntervalMs = intervalMs;
    g_timeout_add(intervalMs, onFrameTick, nullptr);
}

static void dismissGamepadPrompt(LinuxApp& app) {
    if (!app.gamepadPrompt) return;
    auto* prompt = app.gamepadPrompt;
    app.gamepadPrompt = nullptr;
    gtk_widget_destroy(prompt);
}

static void showGamepadPrompt(LinuxApp& app,int recommendation) {
    if (app.gamepadPrompt) return;
    const auto lang = app.settings.language;
    auto tr = [lang](const char* zh,const char* en,const char* ru) {
        return kuro_i18n::pick(lang,zh,en,ru);
    };
    auto* prompt = gtk_dialog_new_with_buttons(
        tr("首次连接手柄 · 请选择键位分布", "Gamepad Connected · Choose Button Layout", "Геймпад подключён · Выберите раскладку"),
        app.settingsWindow ? GTK_WINDOW(app.settingsWindow) : nullptr, GTK_DIALOG_DESTROY_WITH_PARENT,
        tr("稍后", "Later", "Позже"),GTK_RESPONSE_CANCEL,tr("确认", "Confirm", "Выбрать"),GTK_RESPONSE_ACCEPT,nullptr);
    app.gamepadPrompt = prompt;
    gtk_window_set_position(GTK_WINDOW(prompt),GTK_WIN_POS_CENTER);
    gtk_window_set_keep_above(GTK_WINDOW(prompt),true);
    gtk_window_set_focus_on_map(GTK_WINDOW(prompt),false);
    gtk_window_set_resizable(GTK_WINDOW(prompt),false);
    gtk_window_set_default_size(GTK_WINDOW(prompt),450,-1);
    auto* white = gtk_css_provider_new();
    gtk_css_provider_load_from_data(white,"dialog { background-color: #fff; color: #262730; }",-1,nullptr);
    gtk_style_context_add_provider(gtk_widget_get_style_context(prompt),GTK_STYLE_PROVIDER(white),
                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(white);
    auto* box = gtk_dialog_get_content_area(GTK_DIALOG(prompt));
    gtk_container_set_border_width(GTK_CONTAINER(box),16);
    gtk_box_set_spacing(GTK_BOX(box),10);
    auto* hint = gtk_label_new(tr("按键气泡按所选键位显示。", "Button badges use your chosen layout.", "Подсказки кнопок следуют выбранной раскладке."));
    gtk_label_set_xalign(GTK_LABEL(hint),0);
    gtk_box_pack_start(GTK_BOX(box),hint,false,false,0);
    auto* picker = gtk_combo_box_text_new();
    for (const auto* name : {
        tr("Xbox · 下 A 右 B · 错位摇杆", "Xbox · Bottom A, right B · Offset sticks", "Xbox · A снизу, B справа · Асимметричные стики"),
        tr("PlayStation · ✕ ○ □ △ · 对称摇杆", "PlayStation · ✕ ○ □ △ · Symmetric sticks", "PlayStation · ✕ ○ □ △ · Симметричные стики"),
        tr("Nintendo Switch · 下 B 右 A · 错位摇杆", "Nintendo Switch · Bottom B, right A · Offset sticks", "Nintendo Switch · B снизу, A справа · Асимметричные стики")
    }) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(picker),name);
    gtk_combo_box_set_active(GTK_COMBO_BOX(picker),recommendation-1);
    gtk_box_pack_start(GTK_BOX(box),picker,false,false,0);
    g_object_set_data(G_OBJECT(prompt),"layout-combo",picker);
    gtk_dialog_set_default_response(GTK_DIALOG(prompt),GTK_RESPONSE_ACCEPT);
    g_signal_connect(prompt,"response",G_CALLBACK(+[](GtkDialog* dialog,gint response,gpointer data) {
        auto& state = *static_cast<LinuxApp*>(data);
        if (response == GTK_RESPONSE_ACCEPT) {
            auto* picker = GTK_COMBO_BOX(g_object_get_data(G_OBJECT(dialog),"layout-combo"));
            state.settings.gamepad.confirm(state.gamepadID,gtk_combo_box_get_active(picker)+1);
            state.settings.save();
        } else state.gamepadDeferred = true;
        dismissGamepadPrompt(state);
    }), &app);
    g_signal_connect(prompt,"destroy",G_CALLBACK(+[](GtkWidget* window,gpointer data) {
        auto& state = *static_cast<LinuxApp*>(data);
        if (state.gamepadPrompt == window) state.gamepadPrompt = nullptr;
    }), &app);
    gtk_widget_show_all(prompt);
}

static void updateGamepad(LinuxApp& app,double now,float dt,bool supportsGamepad) {
    const auto& device = app.gamepadInput.poll(now,app.settings.gamepad.mode != 4);
    if (app.gamepadID != device.id) {
        dismissGamepadPrompt(app);
        app.gamepadID = device.id;
        app.gamepadDeferred = false;
        app.physics.gamepad = {};
    }
    const int layout = device.id.empty() ? 0 : app.settings.gamepad.choice(device);
    if (!supportsGamepad || device.id.empty() || layout) dismissGamepadPrompt(app);
    else if (!app.gamepadDeferred) showGamepadPrompt(app,device.recommendation);
    app.physics.gamepad.update(device.input,supportsGamepad ? layout : 0,std::clamp(dt,0.0f,0.15f));
}

static gboolean onFrameTick(gpointer) {
    if (!g_app) return G_SOURCE_REMOVE;
    if (!g_app->isVisible) {
        guint want = desiredFrameIntervalMs(*g_app);
        if (want != g_frameIntervalMs) { scheduleFrames(want); return G_SOURCE_REMOVE; }
        return G_SOURCE_CONTINUE;
    }

    double now = nowSeconds();
    if (now - g_app->lastFullscreenCheck > 0.5) {
        g_app->lastFullscreenCheck = now;
        bool obsBg = (g_app->settings.obsCaptureMode > 0 && g_app->settings.obsHideDesktop);
        if (g_app->settings.autoHideFullscreen && !obsBg) {
            bool fs = isOtherWindowFullscreen(*g_app);
            if (fs && !g_app->hiddenByFullscreen) {
                g_app->hiddenByFullscreen = true;
                gtk_widget_hide(g_app->window);
            } else if (!fs && g_app->hiddenByFullscreen) {
                g_app->hiddenByFullscreen = false;
                if (g_app->isVisible) {
                    gtk_widget_show(g_app->window);
                    if (g_app->settings.alwaysOnTop) gtk_window_set_keep_above(GTK_WINDOW(g_app->window), TRUE);
                    g_app->lastTickTime = now;
                }
            }
        } else if (g_app->hiddenByFullscreen) {
            g_app->hiddenByFullscreen = false;
            if (g_app->isVisible) {
                gtk_widget_show(g_app->window);
                if (g_app->settings.alwaysOnTop) gtk_window_set_keep_above(GTK_WINDOW(g_app->window), TRUE);
                g_app->lastTickTime = now;
            }
        }
        keepPetVisibleOnShowDesktop(*g_app);
        g_musicCheckEnabled.store(g_app->settings.autoHeadphonesOnMusic);
        g_app->physics.isMusicPlaying = g_app->settings.autoHeadphonesOnMusic ? g_musicPlayingCached.load() : false;
    }
    if (g_app->hiddenByFullscreen) {
        guint want = desiredFrameIntervalMs(*g_app);
        if (want != g_frameIntervalMs) { scheduleFrames(want); return G_SOURCE_REMOVE; }
        return G_SOURCE_CONTINUE;
    }
    float dt = (float)(now - g_app->lastTickTime);
    g_app->lastTickTime = now;
    if (dt <= 0.0f || dt > 0.5f) dt = 1.0f / 30.0f;

    // Fallback GDK cursor query + Alt check — only needed without XInput2 (Wayland / no XI2).
    // With XI2 the input thread already tracks the cursor, so skip these two X round-trips per frame.
    float fbX = 0.0f, fbY = 0.0f;
    bool hasFb = false;
    bool gdkAltHeld = false;
    if (!g_app->input.isXI2Active) {
        if (GdkDisplay* dpy = gdk_display_get_default()) {
            if (GdkSeat* seat = gdk_display_get_default_seat(dpy)) {
                if (GdkDevice* ptr = gdk_seat_get_pointer(seat)) {
                    gint gx = 0, gy = 0;
                    gdk_device_get_position(ptr, nullptr, &gx, &gy);
                    fbX = (float)gx; fbY = (float)gy; hasFb = true;
                    if (GdkWindow* gw = gtk_widget_get_window(g_app->window)) {
                        GdkModifierType mask = (GdkModifierType)0;
                        gdk_window_get_device_position(gw, ptr, nullptr, nullptr, &mask);
                        if (mask & GDK_MOD1_MASK) gdkAltHeld = true;
                    }
                }
            }
        }
    }

    g_app->input.pollAndDrain(dt, fbX, fbY, hasFb);

    // Hold Alt to temporarily unlock Full Click-Through so the user can always right-click/drag!
    bool altHeld = gdkAltHeld
        || g_app->input.activeKeys.count(PhysicalKey::LeftOption) > 0
        || g_app->input.activeKeys.count(PhysicalKey::RightOption) > 0;
    if (altHeld != g_app->clickThroughTemporarilyUnlocked) {
        g_app->clickThroughTemporarilyUnlocked = altHeld;
        if (g_app->settings.fullClickThrough) {
            updateInputShape(*g_app);
        }
    }

    if (g_app->demoActive) {
        static const PhysicalKey demoKeys[] = {
            PhysicalKey::W, PhysicalKey::A, PhysicalKey::S, PhysicalKey::D,
            PhysicalKey::F, PhysicalKey::J, PhysicalKey::O, PhysicalKey::E,
            PhysicalKey::Space, PhysicalKey::LeftShift
        };
        int targetIdx = (int)((now - g_app->demoStartTime) / 0.13);
        while (g_app->demoStepIdx <= targetIdx && g_app->demoStepIdx < 10) {
            g_app->physics.triggerKeyDown(demoKeys[g_app->demoStepIdx], g_app->settings, activeSkin(*g_app).typingStyle, &g_app->input);
            g_app->demoStepIdx++;
        }
        if (g_app->demoStepIdx >= 10) g_app->demoActive = false;
    }

    // Geometry comes from configure-event; re-sync occasionally as a safety net.
    if (now - g_app->lastGeometryRefresh > 3.0) refreshWindowGeometry(*g_app);
    // XQueryPointer uses root pixels; the GTK window geometry uses logical units.
    const int cursorScale = g_app->input.cursorUsesX11RootPixels()
        ? gtk_widget_get_scale_factor(g_app->window) : 1;
    const int winX = g_app->winX * cursorScale, winY = g_app->winY * cursorScale;
    const int winW = g_app->winW * cursorScale, winH = g_app->winH * cursorScale;

    // Petting detection using global cursor position (works in Smart AND Full Click-Through modes!)
    KuroQuotaPoint quotaPointer{-1000, -1000};
    if (g_app->input.hasExactCursorPosition() &&
        !g_app->isDragging && !g_app->isRotating && g_app->activeResizeCorner < 0 && winW > 0 && winH > 0) {
        Pt cur = g_app->input.lastCursorPos;
        if (cur.x >= winX && cur.x <= winX + winW && cur.y >= winY && cur.y <= winY + winH) {
            Pt rawCp = {
                (cur.x - (float)winX) / (float)winW * CatPhysics::CanvasWidth,
                (cur.y - (float)winY) / (float)winH * CatPhysics::CanvasHeight
            };
            if (!g_app->settings.isEditMode) quotaPointer = {rawCp.x, rawCp.y};
            Pt cp = CatRenderer::canvasPointToCatSpace(rawCp, g_app->settings.flipHorizontal, g_app->settings.rotationDeg);
            CatHitZone zone = CatRenderer::hitTest(cp, g_app->physics, activeSkin(*g_app));
            g_app->physics.updateTailHover(&cp);
            if (zone == CatHitZone::Head) {
                bool skipPetForHunt = ((activeSkin(*g_app).renderStyle == SkinRenderStyle::Douni || activeSkin(*g_app).renderStyle == SkinRenderStyle::Beagle)
                    && g_app->physics.huntIntensity.value > 0.20f);
                if (!skipPetForHunt && g_app->hasLastHover) {
                    float d = std::hypot(cp.x - g_app->lastHoverCanvas.x, cp.y - g_app->lastHoverCanvas.y);
                    if (d > 1.2f && d < 80.0f) {
                        g_app->physics.registerPetStroke(cp, d, true, g_app->settings);
                        if (g_app->physics.totalPetSessions != g_app->lastSavedPetSessions) {
                            g_app->lastSavedPetSessions = g_app->physics.totalPetSessions;
                            CatSettings::saveStats(g_app->statsDay, g_app->input.totalKeystrokesToday, g_app->physics.totalPetSessions);
                        }
                    }
                }
                g_app->lastHoverCanvas = cp;
                g_app->hasLastHover = true;
            } else {
                g_app->hasLastHover = false;
            }
        } else {
            g_app->hasLastHover = false;
            g_app->physics.updateTailHover(nullptr);
        }
    } else if (!g_app->input.hasExactCursorPosition()) {
        g_app->physics.updateTailHover(nullptr);
        g_app->hasLastHover = false;
    }

    if (kurocat_quota_hover(&g_app->quotaHover, g_app->drawnQuotaOrigin, g_app->quota.count, quotaPointer.x, quotaPointer.y, now))
        gtk_widget_queue_draw(g_app->drawArea);

    // Physics clamps dt to 1/25s; sub-step slower idle frames so animations keep real-time speed.
    int substeps = std::max(1, std::min(4, (int)std::ceil(dt / 0.034f)));
    const SkinSpec& curSkin = activeSkin(*g_app);
    bool isClassicBuiltIn = (curSkin.id == "builtin:0" || curSkin.id == "builtin:1" || curSkin.id == "builtin:2" || curSkin.id == "builtin:3");
    const bool wasHoldingGamepad = g_app->physics.holdsGamepad();
    updateGamepad(*g_app,now,dt,curSkin.supportsGamepad());
    for (int i = 0; i < substeps; ++i) {
        g_app->physics.step(dt / (float)substeps, (float)winX, (float)winY, (float)winW,
                            g_app->input, g_app->settings, curSkin.typingStyle, curSkin.renderStyle, isClassicBuiltIn);
    }
    g_app->keySound.updatePurrMood(std::max(g_app->physics.petHeadIntensity, g_app->physics.petBodyIntensity),
                                   g_app->physics.sleepiness,
                                   g_app->physics.lieIntensity.value,
                                   g_app->physics.angerIntensity.value,
                                   g_app->physics.dizzyIntensity.value,
                                   g_app->physics.scruffDizzyIntensity.value);
    g_app->physics.skinSwap.update(curSkin, dt, g_app->settings.skinSwapAnimation);
    const bool gamepadPoseChanged = wasHoldingGamepad != g_app->physics.holdsGamepad();
    if (gamepadPoseChanged) updateInputShape(*g_app);

    // Idle dirty-check: skip gtk_widget_queue_draw when completely static to achieve 0fps idle redraw.
    struct RenderedPoseSnapshot {
        bool valid = false;
        int winW = 0, winH = 0;
        std::string skinId;
        std::string kbSkinId;
        float scale = 0.0f, rotationDeg = 0.0f;
        bool flipHorizontal = false, isEditMode = false, showKeyBadges = false, showMouseBadges = false;
        int obsCaptureMode = 0;
        bool isMusicPlaying = false;
        size_t activeKeyCount = 0;
        uint64_t activeKeyHash = 0;
        bool lmb = false, rmb = false, omb = false;
        float cursorX = 0.0f, cursorY = 0.0f;
        float sleepiness = 0.0f, breathOffset = 0.0f, blinkProg = 0.0f;
        float earTwitch = 0.0f;
        float hunt = 0.0f, dizzy = 0.0f, anger = 0.0f, petHead = 0.0f, petBody = 0.0f;
        size_t floatingKeycaps = 0, tabletTrail = 0;
        bool skinSwapping = false;
    };
    static RenderedPoseSnapshot s_lastDrawn;

    guint want = desiredFrameIntervalMs(*g_app);
    uint64_t keyHash = 14695981039346656037ULL;
    for (auto k : g_app->input.activeKeys) {
        keyHash ^= (uint64_t)k;
        keyHash *= 1099511628211ULL;
    }
    const auto& ph = g_app->physics;
    const auto& st = g_app->settings;
    const std::string& kbId = activeKeyboardSkin(*g_app).id;
    auto nearEq = [](float a, float b) { return std::fabs(a - b) <= 0.001f; };

    bool dirty = !s_lastDrawn.valid || gamepadPoseChanged || ph.holdsGamepad()
        || ph.isSkinSwapping() || s_lastDrawn.skinSwapping != ph.isSkinSwapping()
        || want < 50
        || g_app->isDragging || g_app->isRotating || g_app->activeResizeCorner >= 0 || g_app->demoActive
        || s_lastDrawn.winW != winW || s_lastDrawn.winH != winH
        || s_lastDrawn.skinId != curSkin.id || s_lastDrawn.kbSkinId != kbId
        || !nearEq(s_lastDrawn.scale, st.scale) || !nearEq(s_lastDrawn.rotationDeg, st.rotationDeg)
        || s_lastDrawn.flipHorizontal != st.flipHorizontal
        || s_lastDrawn.isEditMode != st.isEditMode
        || s_lastDrawn.showKeyBadges != st.showKeyBadges
        || s_lastDrawn.showMouseBadges != st.showMouseBadges
        || s_lastDrawn.obsCaptureMode != st.obsCaptureMode
        || s_lastDrawn.isMusicPlaying != ph.isMusicPlaying
        || s_lastDrawn.activeKeyCount != g_app->input.activeKeys.size()
        || s_lastDrawn.activeKeyHash != keyHash
        || s_lastDrawn.lmb != g_app->input.leftMouseDown
        || s_lastDrawn.rmb != g_app->input.rightMouseDown
        || s_lastDrawn.omb != g_app->input.otherMouseDown
        || std::fabs(s_lastDrawn.cursorX - g_app->input.lastCursorPos.x) > 0.5f
        || std::fabs(s_lastDrawn.cursorY - g_app->input.lastCursorPos.y) > 0.5f
        || !nearEq(s_lastDrawn.sleepiness, ph.sleepiness)
        || !nearEq(s_lastDrawn.breathOffset, ph.breathingOffset())
        || !nearEq(s_lastDrawn.blinkProg, ph.blinkProgress())
        || !nearEq(s_lastDrawn.earTwitch, ph.earTwitch.value)
        || !nearEq(s_lastDrawn.hunt, ph.huntIntensity.value)
        || !nearEq(s_lastDrawn.dizzy, ph.dizzyIntensity.value)
        || !nearEq(s_lastDrawn.anger, ph.angerIntensity.value)
        || !nearEq(s_lastDrawn.petHead, ph.petHeadIntensity)
        || !nearEq(s_lastDrawn.petBody, ph.petBodyIntensity)
        || s_lastDrawn.floatingKeycaps != ph.floatingKeycaps.size()
        || s_lastDrawn.tabletTrail != ph.tabletTrail.size();

    if (dirty) {
        s_lastDrawn.valid = true;
        s_lastDrawn.winW = winW; s_lastDrawn.winH = winH;
        s_lastDrawn.skinId = curSkin.id; s_lastDrawn.kbSkinId = kbId;
        s_lastDrawn.skinSwapping = ph.isSkinSwapping();
        s_lastDrawn.scale = st.scale; s_lastDrawn.rotationDeg = st.rotationDeg;
        s_lastDrawn.flipHorizontal = st.flipHorizontal;
        s_lastDrawn.isEditMode = st.isEditMode;
        s_lastDrawn.showKeyBadges = st.showKeyBadges;
        s_lastDrawn.showMouseBadges = st.showMouseBadges;
        s_lastDrawn.obsCaptureMode = st.obsCaptureMode;
        s_lastDrawn.isMusicPlaying = ph.isMusicPlaying;
        s_lastDrawn.activeKeyCount = g_app->input.activeKeys.size();
        s_lastDrawn.activeKeyHash = keyHash;
        s_lastDrawn.lmb = g_app->input.leftMouseDown;
        s_lastDrawn.rmb = g_app->input.rightMouseDown;
        s_lastDrawn.omb = g_app->input.otherMouseDown;
        s_lastDrawn.cursorX = g_app->input.lastCursorPos.x;
        s_lastDrawn.cursorY = g_app->input.lastCursorPos.y;
        s_lastDrawn.sleepiness = ph.sleepiness;
        s_lastDrawn.breathOffset = ph.breathingOffset();
        s_lastDrawn.blinkProg = ph.blinkProgress();
        s_lastDrawn.earTwitch = ph.earTwitch.value;
        s_lastDrawn.hunt = ph.huntIntensity.value;
        s_lastDrawn.dizzy = ph.dizzyIntensity.value;
        s_lastDrawn.anger = ph.angerIntensity.value;
        s_lastDrawn.petHead = ph.petHeadIntensity;
        s_lastDrawn.petBody = ph.petBodyIntensity;
        s_lastDrawn.floatingKeycaps = ph.floatingKeycaps.size();
        s_lastDrawn.tabletTrail = ph.tabletTrail.size();
        gtk_widget_queue_draw(g_app->drawArea);
    }

    if (want != g_frameIntervalMs) {
        scheduleFrames(want);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static gboolean onQuitSignal(gpointer) {
    releaseSingleInstance();
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}

/// SIGUSR1 = "KuroCat was launched again": show the cat, cancel full click-through, open the menu.
static gboolean onWakeSignal(gpointer) {
    if (!g_app || !g_app->window) return G_SOURCE_CONTINUE;
    if (g_app->settings.fullClickThrough) {
        g_app->settings.fullClickThrough = false;
        g_app->settings.save();
        updateInputShape(*g_app);
    }
    if (!g_app->isVisible) {
        g_app->isVisible = true;
        gtk_widget_show(g_app->window);
    }
    showPopupMenu(*g_app, nullptr);
    return G_SOURCE_CONTINUE;
}

// Wide keys (space, enter, shift, backspace, caps lock) get the deeper stabilised sound.
static bool isWideKeySound(PhysicalKey k) {
    switch (k) {
    case PhysicalKey::Space: case PhysicalKey::Enter: case PhysicalKey::Backspace:
    case PhysicalKey::LeftShift: case PhysicalKey::RightShift: case PhysicalKey::CapsLock:
        return true;
    default:
        return false;
    }
}

static std::string layoutKeyBadge(PhysicalKey key, uint16_t keycode) {
    if (keyBadgeLabel(key).size() != 1 || keycode < 8 || keycode > 255) return {};
    GdkDisplay* display = gdk_display_get_default();
    if (!display || !GDK_IS_X11_DISPLAY(display)) return {};
    Display* xDisplay = gdk_x11_display_get_xdisplay(display);
    XkbStateRec state = {};
    if (XkbGetState(xDisplay, XkbUseCoreKbd, &state) != Success) return {};
    guint keyval = 0;
    // GDK refreshes its keymap when the compositor replaces the layout, as well as when the group changes.
    if (!gdk_keymap_translate_keyboard_state(gdk_keymap_get_for_display(display), keycode,
            static_cast<GdkModifierType>(0), state.group, &keyval, nullptr, nullptr, nullptr)) return {};
    const gunichar character = gdk_keyval_to_unicode(keyval);
    if (!g_unichar_isprint(character) || g_unichar_isspace(character)) return {};
    char utf8[6] = {};
    const int length = g_unichar_to_utf8(g_unichar_toupper(character), utf8);
    return std::string(utf8, length);
}

int main(int argc, char** argv) {
    SkinSpec::appVersion = APP_VERSION; // skins carrying a newer minAppVersion are refused with an upgrade hint
    if (argc > 1 && (std::strcmp(argv[1], "--version") == 0 || std::strcmp(argv[1], "-v") == 0)) {
        std::printf("KuroCat %s\n", APP_VERSION);
        return 0;
    }
    if (!std::getenv("KUROCAT_NO_REDIRECT")) redirectToNewestInstalledCopy(argv);
    unsetenv("KUROCAT_NO_REDIRECT");

    // The XInput2 reader runs on its own thread with its own Display. libX11 < 1.8 (统信 UOS 20,
    // 麒麟 V10, Debian 10/11) is not thread-safe unless this is called before any other Xlib call.
    XInitThreads();
    // Positioning, keep-above and click-through shapes need X11 (XWayland on Wayland sessions).
    gdk_set_allowed_backends("x11,*");
    gtk_init(&argc, &argv);

    LinuxApp app;
    g_app = &app;

    // Install signal handlers BEFORE publishing our PID in the lock file (SIGUSR1 would otherwise
    // kill us by default if a second launch pokes us during startup).
    g_unix_signal_add(SIGTERM, onQuitSignal, nullptr);
    g_unix_signal_add(SIGINT, onQuitSignal, nullptr);
    g_unix_signal_add(SIGHUP, onQuitSignal, nullptr);
    g_unix_signal_add(SIGUSR1, onWakeSignal, nullptr);
    if (!acquireSingleInstance()) {
        g_app = nullptr;
        return 0;
    }

    app.settings.load();
    app.keySound.configure(app.settings.keySoundProfile, app.settings.keySoundVolume);
    app.keySound.configurePurr(app.settings.purrMode, app.settings.purrVolume);
    SkinLibrary::customDir() = app.settings.customSkinsDir;
    KeyboardLayout::levelKeyboard() = app.settings.levelKeyboard;
    CatSettings::loadStats(app.statsDay, app.input.totalKeystrokesToday, app.physics.totalPetSessions);
    app.lastSavedPetSessions = app.physics.totalPetSessions;
    app.skins.reload();
    app.kbLibrary.reload();
    for (int i = 1; i < argc; ++i) {
        if (!argv[i] || argv[i][0] == '-') continue;
        std::string arg = argv[i];
        if (KeyboardSkinLibrary::looksLikeKeyboardFile(arg) || hasSuffixCI(arg, ".kurocat")) {
            importDroppedFile(app, arg, true);
        }
    }
    if (isAutoStartEnabled()) {
        // Keep Exec path updated if user moved portable kurocat binary
        setAutoStartEnabled(true);
    }

    app.input.onKeyDown = [&](PhysicalKey k, uint16_t keycode) {
        std::string today = CatSettings::todayDateString();
        if (today != app.statsDay) {
            app.statsDay = today;
            app.input.totalKeystrokesToday = 1;
            CatSettings::saveStats(app.statsDay, app.input.totalKeystrokesToday, app.physics.totalPetSessions);
        } else if (app.input.totalKeystrokesToday % 10 == 0) {
            CatSettings::saveStats(app.statsDay, app.input.totalKeystrokesToday, app.physics.totalPetSessions);
        }
        auto label = app.settings.showKeyBadges ? layoutKeyBadge(k, keycode) : std::string{};
        app.physics.triggerKeyDown(k, app.settings, activeSkin(app).typingStyle, &app.input, label);
        app.keySound.keyDown(isWideKeySound(k));
    };
    app.input.onKeyUp = [&](PhysicalKey k) {
        app.keySound.keyUp(isWideKeySound(k));
    };
    app.input.onMouseClick = [&](int btn, bool down) {
        if (down) dismissEditBoxOnOutsideClick(app);
        app.physics.triggerMouseClick(btn, down, app.settings, activeSkin(app).renderStyle);
    };
    app.input.start();

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "KuroCat");
    gtk_window_set_decorated(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(app.window), app.settings.obsCaptureMode == 0);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(app.window), app.settings.obsCaptureMode == 0);
    gtk_window_set_accept_focus(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(app.window), app.settings.obsCaptureMode == 0 ? GDK_WINDOW_TYPE_HINT_UTILITY : GDK_WINDOW_TYPE_HINT_NORMAL);
    gtk_window_stick(GTK_WINDOW(app.window));
    gtk_widget_set_app_paintable(app.window, TRUE);

    GdkScreen* screen = gtk_widget_get_screen(app.window);
    if (GdkVisual* visual = gdk_screen_get_rgba_visual(screen)) {
        gtk_widget_set_visual(app.window, visual);
    }

    app.drawArea = gtk_drawing_area_new();
    gtk_container_add(GTK_CONTAINER(app.window), app.drawArea);

    gtk_widget_add_events(app.window, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_STRUCTURE_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_TOUCHPAD_GESTURE_MASK);
    g_signal_connect(app.drawArea, "draw", G_CALLBACK(onDraw), nullptr);
    g_signal_connect(app.window, "button-press-event", G_CALLBACK(onButtonPress), nullptr);
    g_signal_connect(app.window, "motion-notify-event", G_CALLBACK(onMotionNotify), nullptr);
    g_signal_connect(app.window, "button-release-event", G_CALLBACK(onButtonRelease), nullptr);
    g_signal_connect(app.window, "scroll-event", G_CALLBACK(onScrollEvent), nullptr);
    g_signal_connect(app.window, "window-state-event", G_CALLBACK(onWindowStateEvent), nullptr);
    app.zoomGesture = gtk_gesture_zoom_new(app.window);
    g_signal_connect(app.zoomGesture, "begin", G_CALLBACK(+[](GtkGesture*, GdkEventSequence*, gpointer) {
        if (g_app) g_app->pinchStartScale = g_app->settings.scale;
    }), nullptr);
    g_signal_connect(app.zoomGesture, "scale-changed", G_CALLBACK(+[](GtkGestureZoom*, gdouble zoomScale, gpointer) {
        if (!g_app || g_app->settings.fullClickThrough) return;
        g_app->settings.scale = std::clamp(g_app->pinchStartScale * (float)zoomScale, 0.45f, 2.50f);
        applyWindowScaleAndPos(*g_app, true);
        refreshSettingsWindow(*g_app);
    }), nullptr);
    g_signal_connect(app.window, "configure-event", G_CALLBACK(+[](GtkWidget*, GdkEventConfigure*, gpointer) -> gboolean {
        if (g_app) refreshWindowGeometry(*g_app);
        return FALSE;
    }), nullptr);
    g_signal_connect(app.window, "destroy", G_CALLBACK(gtk_main_quit), nullptr);
    enableSkinDrop(app.window, true, true); // .kurocat / .kurokb / keyboard.json dropped onto the cat is imported and worn right away
    g_signal_connect(app.window, "realize", G_CALLBACK(+[](GtkWidget* w, gpointer) {
        updateInputShape(*g_app);
        if (GdkWindow* gw = gtk_widget_get_window(w)) {
            GdkCursor* hand = gdk_cursor_new_from_name(gdk_window_get_display(gw), "grab");
            if (hand) {
                gdk_window_set_cursor(gw, hand);
                g_object_unref(hand);
            }
        }
    }), nullptr);

    // System tray icon (works cleanly on 统信 UOS, Deepin, KDE, XFCE, MATE!)
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (GdkPixbuf* pb = createCatTrayPixbuf()) {
        app.trayIcon = gtk_status_icon_new_from_pixbuf(pb);
        gtk_status_icon_set_tooltip_text(app.trayIcon, T("KuroCat 黑猫键盘桌宠 (右键设置)", "KuroCat Desktop Pet (right-click for settings)", "KuroCat — питомец-котик (ПКМ — настройки)"));
        g_signal_connect(app.trayIcon, "popup-menu", G_CALLBACK(+[](GtkStatusIcon*, guint, guint, gpointer) {
            showPopupMenu(*g_app, nullptr);
        }), nullptr);
        g_signal_connect(app.trayIcon, "activate", G_CALLBACK(+[](GtkStatusIcon*, gpointer) {
            showPopupMenu(*g_app, nullptr);
        }), nullptr);
        g_object_unref(pb);
    }
    G_GNUC_END_IGNORE_DEPRECATIONS

    applyWindowScaleAndPos(app, false);
    gtk_widget_show_all(app.window);
    refreshWindowGeometry(app);

    app.lastTickTime = nowSeconds();
    startMusicPoller();
    scheduleFrames(desiredFrameIntervalMs(app));
    if (app.settings.lastSeenChangelogVersion != APP_VERSION) {
        g_timeout_add(1200, +[](gpointer) -> gboolean {
            if (g_app) showChangelogDialog();
            return G_SOURCE_REMOVE;
        }, nullptr);
    }
    startAsyncUpdateCheck(false, 2500);

    kurocat_quota_start(nullptr);
    auto quotaTimer = g_timeout_add_seconds(1, +[](gpointer) -> gboolean {
        auto quota = kurocat_quota_badge();
        if (std::memcmp(&g_app->quota, &quota, sizeof(quota)) != 0) {
            g_app->quota = quota;
            gtk_widget_queue_draw(g_app->drawArea);
        }
        return G_SOURCE_CONTINUE;
    }, nullptr);
    gtk_main();
    g_source_remove(quotaTimer);
    kurocat_quota_stop();
    stopMusicPoller();
    CatSettings::saveStats(app.statsDay, app.input.totalKeystrokesToday, app.physics.totalPetSessions);
    app.input.stop();
    releaseSingleInstance();
    g_app = nullptr;
    return 0;
}
