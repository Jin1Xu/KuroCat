import Foundation
import AppKit
import CoreAudio
import CryptoKit
import Security
import GameController

final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate {
    private enum RenderCadence {
        case paused
        case fullscreenHidden // 2 Hz check while hidden behind a fullscreen app
        case asleep           // 15 Hz adaptive cadence while sleeping
        case idle             // 30 Hz adaptive cadence while awake at rest
        case active           // 60 Hz full cadence during input or motion

        var interval: TimeInterval {
            switch self {
            case .paused:           return 0
            case .fullscreenHidden: return 0.5
            case .asleep:           return 1.0 / 15.0
            case .idle:             return 1.0 / 30.0
            case .active:           return 1.0 / 60.0
            }
        }

        var tolerance: TimeInterval {
            switch self {
            case .paused:           return 0
            case .fullscreenHidden: return 0.15
            case .asleep:           return 0.012
            case .idle:             return 0.004
            case .active:           return 0.002
            }
        }
    }

    private var statusItem: NSStatusItem!
    private var overlayWindow: OverlayWindow!
    private var outsideClickMonitors: [Any] = []
    private var renderTimer: Timer?
    private var renderCadence: RenderCadence = .paused
    private var windowWatchdogTimer: Timer?
    private var lastFrameTime: CFTimeInterval = CACurrentMediaTime()
    private var lastMusicCheckTime: CFTimeInterval = 0
    private weak var activeGamepad: GCController?
    private var gamepadPrompt: NSPanel?
    private var gamepadPicker: NSPopUpButton?
    private var gamepadPromptID: String?
    private var postponedGamepads = Set<String>()
    private var musicAudioSustainedSince: CFTimeInterval = 0
    private var musicLastPlayingSeen: CFTimeInterval = 0
    private var cachedMusicPlaying: Bool = false
    private let musicCheckQueue = DispatchQueue(label: "com.kurocat.musiccheck", qos: .utility)
    private let musicNotifLock = NSLock()
    /// Passive player playback state observed from DistributedNotificationCenter (zero permissions):
    /// key = canonical lowercase bundle ID (e.g. "com.apple.music", "com.spotify.client").
    private var passivePlayerPlaying: [String: Bool] = [:]
    private var musicNotifObservers: [NSObjectProtocol] = []
    private var workspaceMusicObservers: [NSObjectProtocol] = []
    private var lastFullscreenCheckTime: CFTimeInterval = 0
    private var hiddenByFullscreen = false
    private var screensAsleep = false
    private var lastDemoKeyTime: CFTimeInterval = 0
    private var isPetVisible = true
    private var availableUpdateVersion: String?
    private var availableUpdateURL: URL?
    private var availableAssetSHA256: String?   // GitHub-published digest; nil = notify only
    private var availableAssetGitHubURL: URL?
    private var availableAssetMirrorURL: URL?
    private var availableUpdateNotes: String?
    private var isUpdating = false
    private var isCheckingUpdates = false
    private var pendingManualUpdateCheck = false
    private var isHandingOverToNewerCopy = false
    private var modalAlertDepth = 0
    private var isPresentingModalAlert: Bool { modalAlertDepth > 0 }
    private var dressingRoom: DressingRoomWindowController?
    private var settingsWindow: SettingsWindowController?
    private var skinManagerWindow: SkinBatchDeleteWindowController?
    private var updatePromptController: UpdatePromptWindowController?

    // MARK: - Hourly Announcement
    private var minuteTimer: Timer?
    private var lastAnnouncedHour: Int = -1

    private var currentAppVersion: String {
        Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "1.7.1"
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.accessory)
        if resolveDuplicateRunningCopies() { return }

        overlayWindow = OverlayWindow()
        overlayWindow.orderFrontRegardless()
        let outsideClickMask: NSEvent.EventTypeMask = [.leftMouseDown, .rightMouseDown, .otherMouseDown]
        if let monitor = NSEvent.addGlobalMonitorForEvents(matching: outsideClickMask, handler: { [weak self] _ in
            self?.overlayWindow.catView.dismissEditBox()
        }) {
            outsideClickMonitors.append(monitor)
        }
        if let monitor = NSEvent.addLocalMonitorForEvents(matching: outsideClickMask, handler: { [weak self] event in
            if let self, event.window !== self.overlayWindow {
                self.overlayWindow.catView.dismissEditBox()
            }
            return event
        }) {
            outsideClickMonitors.append(monitor)
        }

        let catView = overlayWindow.catView
        catView.onRequestPermission = { [weak self] in
            self?.openInputMonitoringSettings()
        }
        catView.onRightClickMenu = { [weak self] event in
            guard let self else { return }
            self.wakeToActive()
            let menu = self.buildMenu()
            NSMenu.popUpContextMenu(menu, with: event, for: self.overlayWindow.catView)
        }
        catView.onUserInteraction = { [weak self] in
            self?.wakeToActive()
        }
        catView.onDropSkinFiles = { [weak self] urls in
            for url in urls { self?.importDroppedFile(from: url) }
        }

        // Wire dual-layer InputEngine -> CatPhysics
        let engine = InputEngine.shared
        engine.onKeyDown = { [weak self] key, nativeCode in
            DispatchQueue.main.async {
                guard let self else { return }
                let label = CatSettings.shared.showKeyBadges ? InputEngine.layoutBadge(for: key, nativeCode: nativeCode) : nil
                self.overlayWindow.catView.physics.triggerKeyDown(key, badgeLabel: label)
                KeySoundEngine.shared.keyDown(wide: KeySoundEngine.isWide(key))
                self.wakeToActive()
            }
        }
        engine.onKeyUp = { key in
            DispatchQueue.main.async {
                KeySoundEngine.shared.keyUp(wide: KeySoundEngine.isWide(key))
            }
        }
        KeySoundEngine.shared.configure(profile: CatSettings.shared.keySoundProfile,
                                        volume: CatSettings.shared.keySoundVolume)
        KeySoundEngine.shared.configurePurr(mode: CatSettings.shared.purrMode,
                                            volume: CatSettings.shared.purrVolume)
        engine.onMouseClick = { [weak self] button, isDown in
            DispatchQueue.main.async {
                guard let self else { return }
                self.overlayWindow.catView.physics.triggerMouseClick(button: button, isDown: isDown)
                self.wakeToActive()
            }
        }
        engine.start()
        NotificationCenter.default.addObserver(self, selector: #selector(gamepadConnectionChanged),
                                               name: .GCControllerDidConnect, object: nil)
        NotificationCenter.default.addObserver(self, selector: #selector(gamepadConnectionChanged),
                                               name: .GCControllerDidDisconnect, object: nil)

        setupStatusItem()
        updateStatusItemToolTip()
        if isAutoStartEnabled() {
            // Keep LaunchAgent path updated if user moved KuroCat.app into /Applications
            _ = setAutoStartEnabled(true)
        }
        observePowerNotifications()
        observeMusicPlayerNotifications()
        startRenderLoop()
        if let desktopApp = NSWorkspace.shared.urlForApplication(withBundleIdentifier: "com.openai.codex") {
            let codexCLI = desktopApp.appendingPathComponent("Contents/Resources/codex-cli/CodexCLI.app/Contents/MacOS/codex")
            codexCLI.withUnsafeFileSystemRepresentation { kurocat_quota_start($0) }
        } else {
            kurocat_quota_start(nil)
        }
        startWindowWatchdog()
        startHourlyAnnouncement()

        // Show one-time What's New changelog after an update to a new version
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.2) { [weak self] in
            guard let self, !self.isHandingOverToNewerCopy else { return }
            if CatSettings.shared.lastSeenChangelogVersion != self.currentAppVersion {
                self.showChangelog()
            }
        }

        // Auto-check GitHub Releases for updates shortly after launch
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.5) { [weak self] in
            self?.checkForUpdates(manual: false)
        }
    }

    func applicationWillTerminate(_ notification: Notification) {
        outsideClickMonitors.forEach(NSEvent.removeMonitor)
        outsideClickMonitors.removeAll()
        let dnc = DistributedNotificationCenter.default()
        musicNotifObservers.forEach { dnc.removeObserver($0) }
        musicNotifObservers.removeAll()
        let wsnc = NSWorkspace.shared.notificationCenter
        workspaceMusicObservers.forEach { wsnc.removeObserver($0) }
        workspaceMusicObservers.removeAll()
        // Quitting during launch because a newer copy is running: leave its stats alone.
        if isHandingOverToNewerCopy { return }
        renderTimer?.invalidate()
        renderTimer = nil
        renderCadence = .paused
        windowWatchdogTimer?.invalidate()
        kurocat_quota_stop()
        minuteTimer?.invalidate()
        NSWorkspace.shared.notificationCenter.removeObserver(self)
        InputEngine.shared.flushStats()
        InputEngine.shared.stop()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        false
    }

    // MARK: - One KuroCat at a time (newest copy wins)

    /// Users often download a new KuroCat.app while an older copy is still running (or is started
    /// by the login item from another folder). That old process kept running and kept announcing
    /// "new version available" even though they had already updated. Keep only the newest copy:
    /// quit older ones, or hand over to an already-running newer one. Returns true if THIS process quits.
    private func resolveDuplicateRunningCopies() -> Bool {
        guard let bundleID = Bundle.main.bundleIdentifier else { return false }
        let myPID = ProcessInfo.processInfo.processIdentifier
        let myURL = Bundle.main.bundleURL.standardizedFileURL
        let others = NSRunningApplication.runningApplications(withBundleIdentifier: bundleID)
            .filter { $0.processIdentifier != myPID }
        if others.isEmpty { return false }

        for other in others {
            guard let otherURL = other.bundleURL?.standardizedFileURL, otherURL != myURL,
                  let otherVersion = Self.shortVersion(ofAppAt: otherURL) else { continue }
            if isVersion(otherVersion, newerThan: currentAppVersion) {
                isHandingOverToNewerCopy = true
                _ = other.activate(options: [])
                NSApp.terminate(nil)
                return true
            }
        }
        for other in others {
            // Same path (replaced in place by an update) or an older/equal copy elsewhere.
            if !other.terminate() { _ = other.forceTerminate() }
            DispatchQueue.main.asyncAfter(deadline: .now() + 3.0) {
                if !other.isTerminated { _ = other.forceTerminate() }
            }
        }
        return false
    }

    /// Reads CFBundleShortVersionString straight from disk (Bundle(url:) may return cached info).
    private static func shortVersion(ofAppAt url: URL) -> String? {
        let plistURL = url.appendingPathComponent("Contents/Info.plist")
        guard let dict = NSDictionary(contentsOf: plistURL) as? [String: Any] else { return nil }
        return dict["CFBundleShortVersionString"] as? String
    }

    /// A newer KuroCat.app that is already on disk (e.g. downloaded to ~/Downloads but never
    /// launched because LaunchServices just re-activated this running copy).
    private func newestDownloadedCopy() -> (url: URL, version: String)? {
        guard let bundleID = Bundle.main.bundleIdentifier else { return nil }
        let myURL = Bundle.main.bundleURL.standardizedFileURL
        var best: (url: URL, version: String)?
        let appURLs: [URL]
        if #available(macOS 12.0, *) {
            appURLs = NSWorkspace.shared.urlsForApplications(withBundleIdentifier: bundleID)
        } else {
            appURLs = (LSCopyApplicationURLsForBundleIdentifier(bundleID as CFString, nil)?.takeRetainedValue() as? [URL]) ?? []
        }
        for url in appURLs {
            let std = url.standardizedFileURL
            guard std != myURL, !std.path.contains("/.Trash/"),
                  let v = Self.shortVersion(ofAppAt: std),
                  isVersion(v, newerThan: best?.version ?? currentAppVersion) else { continue }
            best = (std, v)
        }
        return best
    }

    private func switchToDownloadedCopy(_ url: URL) {
        let config = NSWorkspace.OpenConfiguration()
        config.createsNewApplicationInstance = true
        NSWorkspace.shared.openApplication(at: url, configuration: config) { _, error in
            DispatchQueue.main.async {
                if error == nil { NSApp.terminate(nil) }
            }
        }
    }

    // MARK: - Adaptive Redraw

    private func observePowerNotifications() {
        let nc = NSWorkspace.shared.notificationCenter
        nc.addObserver(self, selector: #selector(handleScreenOrSystemSleep),
                       name: NSWorkspace.screensDidSleepNotification, object: nil)
        nc.addObserver(self, selector: #selector(handleScreenOrSystemWake),
                       name: NSWorkspace.screensDidWakeNotification, object: nil)
        nc.addObserver(self, selector: #selector(handleScreenOrSystemSleep),
                       name: NSWorkspace.willSleepNotification, object: nil)
        nc.addObserver(self, selector: #selector(handleScreenOrSystemWake),
                       name: NSWorkspace.didWakeNotification, object: nil)
    }

    @objc private func handleScreenOrSystemSleep() {
        screensAsleep = true
        overlayWindow.catView.physics.gamepad = GamepadPose()
        configureRenderTimer(for: .paused)
    }

    @objc private func handleScreenOrSystemWake() {
        screensAsleep = false
        lastFrameTime = CACurrentMediaTime()
        wakeToActive(immediateRedraw: true)
    }

    private func startRenderLoop() {
        lastFrameTime = CACurrentMediaTime()
        wakeToActive()
    }

    private func wakeToActive(immediateRedraw: Bool = false) {
        guard isPetVisible, !screensAsleep else { return }
        configureRenderTimer(for: hiddenByFullscreen ? .fullscreenHidden : .active)
        if immediateRedraw && !hiddenByFullscreen {
            overlayWindow?.catView.needsDisplay = true
        }
    }

    private func configureRenderTimer(for cadence: RenderCadence) {
        guard cadence != renderCadence || (cadence != .paused && renderTimer == nil) else { return }
        renderTimer?.invalidate()
        renderTimer = nil
        renderCadence = cadence
        guard cadence != .paused else { return }
        let timer = Timer(timeInterval: cadence.interval, repeats: true) { [weak self] _ in
            self?.renderTick()
        }
        timer.tolerance = cadence.tolerance
        RunLoop.main.add(timer, forMode: .common)
        renderTimer = timer
    }

    private let fullscreenCheckQueue = DispatchQueue(label: "com.kurocat.fullscreen-check", qos: .utility)
    private var fullscreenCheckInFlight = false

    private func updateFullscreenAutoHide(now: CFTimeInterval) -> Bool {
        let s = CatSettings.shared
        let obsBg = (s.obsCaptureMode > 0 && s.obsHideDesktop)
        if !s.autoHideFullscreen || obsBg {
            if hiddenByFullscreen {
                hiddenByFullscreen = false
                overlayWindow.alphaValue = 1.0
                lastFrameTime = now
                overlayWindow.catView.needsDisplay = true
            }
            return false
        }
        if now - lastFullscreenCheckTime <= 0.5 || fullscreenCheckInFlight {
            return hiddenByFullscreen
        }
        lastFullscreenCheckTime = now
        fullscreenCheckInFlight = true
        fullscreenCheckQueue.async { [weak self] in
            let fs = Self.isOtherAppFullscreen()
            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.fullscreenCheckInFlight = false
                let s = CatSettings.shared
                let obsBg = (s.obsCaptureMode > 0 && s.obsHideDesktop)
                guard s.autoHideFullscreen && !obsBg else { return }
                if fs != self.hiddenByFullscreen {
                    self.hiddenByFullscreen = fs
                    self.overlayWindow.alphaValue = fs ? 0.0 : 1.0
                    if fs {
                        self.overlayWindow.ignoresMouseEvents = true
                    } else {
                        self.lastFrameTime = CACurrentMediaTime()
                        self.overlayWindow.catView.needsDisplay = true
                    }
                }
            }
        }
        return hiddenByFullscreen
    }

    /// Dedicated music player bundle IDs on macOS (lowercase).
    /// Generic browsers (Safari/Chrome/Edge/Firefox) and chat/meeting apps are intentionally excluded
    /// so notifications, voice calls, and KuroCat's own key/purr sounds never trigger headphones.
    private static let trustedMusicBundleIDs: [String] = [
        // Apple Music / iTunes
        "com.apple.music",
        "com.apple.itunes",
        // NetEase Cloud Music & popular clients
        "com.netease.163music",
        "com.netease.cloudmusic",
        "io.github.qier222.yesplaymusic",
        "com.yesplaymusic.app",
        "com.imsyy.splayer",
        "com.splayer.app",
        // QQ Music
        "com.tencent.qqmusicmac",
        "com.tencent.qqmusic",
        // Spotify
        "com.spotify.client",
        // KuGou / KuWo / Soda Music (汽水音乐)
        "com.kugou.mac.music",
        "com.kugou.kugoumusic",
        "com.kugou.mac",
        "cn.kuwo.kuwomusic",
        "com.kuwo.mac",
        "com.sodamusic.app",
        "com.luna.music",
        "com.bytedance.sodamusic",
        "com.bytedance.qishuimusic",
        // YouTube Music Desktop / Tidal / Deezer / Qobuz / Amazon Music
        "com.github.th-ch.youtube-music",
        "app.ytmdesktop.ytmdesktop",
        "com.ytmdesktop.app",
        "com.tidal.desktop",
        "com.deezer.deezer-desktop",
        "com.qobuz.qobuzdesktop",
        "com.amazon.music",
        // Open-source & local music players
        "cn.toside.music.desktop",
        "com.musicfree.desktop",
        "com.listen1.desktop",
        "sh.cider.cider",
        "com.cidercollective.cider",
        "com.foobar2000.mac",
        "com.coppertino.vox",
        "com.swinsian.swinsian",
        "com.roon.roon",
        "com.audirvana.audirvana-studio",
        "com.audirvana.audirvana-origin",
        "com.colliderli.iina",
        "org.videolan.vlc",
        "org.jeffvli.feishin",
        "org.strawberrymusicplayer.strawberry",
        "org.clementine-player.clementine",
    ]

    /// Returns the matching canonical trusted music bundle ID (allowing dot-boundary helper
    /// subprocesses such as `com.spotify.client.helper`), or nil if not a trusted music player.
    private static func matchedMusicBundleID(_ rawBundleID: String) -> String? {
        let bid = rawBundleID.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        guard !bid.isEmpty else { return nil }
        for entry in trustedMusicBundleIDs {
            if bid == entry || bid.hasPrefix(entry + ".") {
                return entry
            }
        }
        return nil
    }

    private func observeMusicPlayerNotifications() {
        let dnc = DistributedNotificationCenter.default()
        let mappings: [(name: String, bundleID: String)] = [
            ("com.apple.Music.playerInfo", "com.apple.music"),
            ("com.apple.iTunes.playerInfo", "com.apple.itunes"),
            ("com.spotify.client.PlaybackStateChanged", "com.spotify.client"),
        ]
        for mapping in mappings {
            let obs = dnc.addObserver(forName: Notification.Name(mapping.name), object: nil, queue: nil) { [weak self] note in
                guard let self,
                      let state = note.userInfo?["Player State"] as? String else { return }
                let playing: Bool?
                switch state {
                case "Playing": playing = true
                case "Paused", "Stopped": playing = false
                default: playing = nil
                }
                guard let isPlaying = playing else { return }
                self.musicNotifLock.lock()
                self.passivePlayerPlaying[mapping.bundleID] = isPlaying
                self.musicNotifLock.unlock()
            }
            musicNotifObservers.append(obs)
        }

        // Clear stale passive state when a music player launches or exits/crashes so an old
        // "Playing" or "Paused" broadcast never leaks into a newly launched process instance.
        let wsnc = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.didLaunchApplicationNotification, NSWorkspace.didTerminateApplicationNotification] {
            let obs = wsnc.addObserver(forName: name, object: nil, queue: nil) { [weak self] note in
                guard let self,
                      let app = note.userInfo?[NSWorkspace.applicationUserInfoKey] as? NSRunningApplication,
                      let bid = app.bundleIdentifier,
                      let canonical = Self.matchedMusicBundleID(bid) else { return }
                self.musicNotifLock.lock()
                self.passivePlayerPlaying.removeValue(forKey: canonical)
                self.musicNotifLock.unlock()
            }
            workspaceMusicObservers.append(obs)
        }
    }

    private func passiveStateSnapshot() -> [String: Bool] {
        musicNotifLock.lock()
        let snapshot = passivePlayerPlaying
        musicNotifLock.unlock()
        // Drop entries whose app has already exited (belt-and-suspenders alongside workspace hooks).
        var cleaned: [String: Bool] = [:]
        for (bundleID, isPlaying) in snapshot {
            let stillRunning = !NSRunningApplication.runningApplications(withBundleIdentifier: bundleID).isEmpty
            if stillRunning {
                cleaned[bundleID] = isPlaying
            }
        }
        return cleaned
    }

    /// Detects whether a dedicated trusted music player is actively outputting audio.
    /// - macOS 14.2+: CoreAudio Process Object API (`prs#` / `ppid` / `pbid` / `piro`) with zero
    ///   permission prompts, always excluding KuroCat itself and generic non-music apps.
    /// - macOS 11-14.1: Passive DistributedNotificationCenter state for supported players (Apple
    ///   Music / Spotify); never falls back to whole-device audio occupancy.
    private static func isTrustedMusicAppPlaying(passiveStates: [String: Bool]) -> Bool {
        // CoreAudio Process Object selectors (macOS 14.2+); written as explicit UInt32 fourCCs
        // so builds remain compatible with older macOS SDKs while probing safely at runtime.
        let selProcessList: AudioObjectPropertySelector = 0x70727323       // 'prs#'
        let selProcessPID: AudioObjectPropertySelector = 0x70706964        // 'ppid'
        let selProcessBundleID: AudioObjectPropertySelector = 0x70626964   // 'pbid'
        let selProcessRunOut: AudioObjectPropertySelector = 0x7069726F     // 'piro'

        let sysObj = AudioObjectID(kAudioObjectSystemObject)
        var listAddr = AudioObjectPropertyAddress(
            mSelector: selProcessList,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )

        if AudioObjectHasProperty(sysObj, &listAddr) {
            var propSize: UInt32 = 0
            if AudioObjectGetPropertyDataSize(sysObj, &listAddr, 0, nil, &propSize) == noErr,
               propSize >= UInt32(MemoryLayout<AudioObjectID>.size) {
                let count = Int(propSize) / MemoryLayout<AudioObjectID>.size
                var procObjs = [AudioObjectID](repeating: AudioObjectID(kAudioObjectUnknown), count: count)
                if AudioObjectGetPropertyData(sysObj, &listAddr, 0, nil, &propSize, &procObjs) == noErr {
                    let actualCount = min(count, Int(propSize) / MemoryLayout<AudioObjectID>.size)
                    let ownPid = getpid()
                    let ownBid = (Bundle.main.bundleIdentifier ?? "").lowercased()

                    for idx in 0..<actualCount {
                        let obj = procObjs[idx]
                        if obj == AudioObjectID(kAudioObjectUnknown) { continue }

                        var runOut: UInt32 = 0
                        var runSize = UInt32(MemoryLayout<UInt32>.size)
                        var runAddr = AudioObjectPropertyAddress(
                            mSelector: selProcessRunOut,
                            mScope: kAudioObjectPropertyScopeGlobal,
                            mElement: kAudioObjectPropertyElementMain
                        )
                        guard AudioObjectHasProperty(obj, &runAddr),
                              AudioObjectGetPropertyData(obj, &runAddr, 0, nil, &runSize, &runOut) == noErr,
                              runOut != 0 else {
                            continue
                        }

                        var pid: pid_t = 0
                        var pidSize = UInt32(MemoryLayout<pid_t>.size)
                        var pidAddr = AudioObjectPropertyAddress(
                            mSelector: selProcessPID,
                            mScope: kAudioObjectPropertyScopeGlobal,
                            mElement: kAudioObjectPropertyElementMain
                        )
                        if AudioObjectHasProperty(obj, &pidAddr),
                           AudioObjectGetPropertyData(obj, &pidAddr, 0, nil, &pidSize, &pid) == noErr {
                            if pid <= 0 || pid == ownPid { continue }
                        }

                        var bid = ""
                        var bidAddr = AudioObjectPropertyAddress(
                            mSelector: selProcessBundleID,
                            mScope: kAudioObjectPropertyScopeGlobal,
                            mElement: kAudioObjectPropertyElementMain
                        )
                        if AudioObjectHasProperty(obj, &bidAddr) {
                            var cfBid: Unmanaged<CFString>? = nil
                            var bidSize = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
                            if AudioObjectGetPropertyData(obj, &bidAddr, 0, nil, &bidSize, &cfBid) == noErr,
                               let retained = cfBid {
                                bid = retained.takeRetainedValue() as String
                            }
                        }
                        if bid.isEmpty && pid > 0 {
                            bid = NSRunningApplication(processIdentifier: pid)?.bundleIdentifier ?? ""
                        }
                        if bid.isEmpty { continue }
                        if !ownBid.isEmpty && bid.lowercased() == ownBid { continue }

                        if let canonical = matchedMusicBundleID(bid) {
                            // If passive playback notifications explicitly tell us this player is
                            // paused/stopped (some players keep an output stream open with silence),
                            // veto the false positive.
                            if passiveStates[canonical] == false { continue }
                            return true
                        }
                    }
                    return false
                }
            }
        }

        // macOS 11-14.1 fallback: rely strictly on passive playback notifications from running players.
        let runningCheckMap: [(canonical: String, bundleID: String)] = [
            ("com.apple.music", "com.apple.Music"),
            ("com.apple.itunes", "com.apple.iTunes"),
            ("com.spotify.client", "com.spotify.client"),
        ]
        for item in runningCheckMap {
            if passiveStates[item.canonical] == true,
               !NSRunningApplication.runningApplications(withBundleIdentifier: item.bundleID).isEmpty {
                return true
            }
        }
        return false
    }

    private func pollMusicStateIfNeeded(now: CFTimeInterval) {
        guard CatSettings.shared.autoHeadphonesOnMusic else {
            if cachedMusicPlaying {
                cachedMusicPlaying = false
                musicAudioSustainedSince = 0
                musicLastPlayingSeen = 0
                overlayWindow.catView.physics.isMusicPlaying = false
            }
            return
        }
        if now - lastMusicCheckTime < 0.9 { return }
        lastMusicCheckTime = now

        let passiveSnapshot = passiveStateSnapshot()
        musicCheckQueue.async { [weak self] in
            guard let self = self else { return }
            let musicRunning = Self.isTrustedMusicAppPlaying(passiveStates: passiveSnapshot)
            DispatchQueue.main.async {
                let playing: Bool
                if musicRunning {
                    if self.musicAudioSustainedSince == 0 {
                        self.musicAudioSustainedSince = now
                    }
                    self.musicLastPlayingSeen = now
                    // Brief sustain window avoids transient blips when opening a player.
                    playing = (now - self.musicAudioSustainedSince) >= 0.8
                } else {
                    if self.cachedMusicPlaying && (now - self.musicLastPlayingSeen) < 1.8 {
                        // Short grace window so headphones don't blink off between tracks.
                        playing = true
                    } else {
                        self.musicAudioSustainedSince = 0
                        playing = false
                    }
                }
                self.cachedMusicPlaying = playing
                self.overlayWindow.catView.physics.isMusicPlaying = playing
            }
        }
    }

    private func renderTick() {
        guard isPetVisible, !screensAsleep else {
            configureRenderTimer(for: .paused)
            return
        }
        let now = CACurrentMediaTime()
        if updateFullscreenAutoHide(now: now) {
            configureRenderTimer(for: .fullscreenHidden)
            return
        }
        pollMusicStateIfNeeded(now: now)

        let dt = CGFloat(now - lastFrameTime)
        lastFrameTime = now

        let view = overlayWindow.catView
        let physics = view.physics
        let skin = CatSettings.shared.activeSkin
        let wasHoldingGamepad = physics.holdsGamepad
        updateGamepad(physics: physics, dt: dt, supportsGamepad: skin.supportsGamepad)
        let input = InputEngine.shared
        let windowFrame = overlayWindow.frame
        let physicsFrame = overlayWindow.physicsFrameInScreen
        let previousMouseMoveTime = input.lastMouseMoveTime
        let wasBlinking = physics.isBlinking
        let wasYawning = physics.isYawning
        let wasToastActive = view.toastActive
        physics.step(dt: dt, windowFrameInScreen: physicsFrame)
        KeySoundEngine.shared.updatePurrMood(
            petIntensity: Float(max(physics.petHeadIntensity, physics.petBodyIntensity)),
            sleepiness: Float(physics.sleepiness),
            lieIntensity: Float(physics.lieIntensity.value),
            angerIntensity: Float(physics.angerIntensity.value),
            dizzyIntensity: Float(physics.dizzyIntensity.value),
            scruffDizzyIntensity: Float(physics.scruffDizzyIntensity.value)
        )
        view.updateHoverAndClickThrough()
        view.tickToast(dt: dt)

        let lastDirectInput = max(input.lastKeyActivityTime, input.lastMouseClickTime, lastDemoKeyTime)
        let mouseMoving = now - input.lastMouseMoveTime < 0.12
        let mouseStartedMoving = mouseMoving && now - previousMouseMoveTime >= 0.12
        let mouseNearPet = mouseMoving && windowFrame.insetBy(dx: -24, dy: -24).contains(input.lastMouseLocation)
        let isAsleep = physics.sleepiness >= 0.95
        let hasActiveSparkles = physics.sparkles.contains { !$0.isSleepZ }
        let hasMotion = hasActiveSparkles || !physics.floatingKeycaps.isEmpty
            || physics.isSkinSwapping
            || !physics.keyGlow.isEmpty || !physics.tabletTrail.isEmpty
            || physics.kbSparkTimer > 0.005
            || physics.petHeadIntensity > 0.02 || physics.petBodyIntensity > 0.02
            || physics.huntIntensity.value > 0.02
            || physics.scruffDrag.value > 0.02 || physics.isChangingLie
            || abs(physics.scruffSwing.value) > 0.01 || abs(physics.scruffSwingY.value) > 0.01
            || abs(physics.scruffTailSwing.value) > 0.01
            || (physics.douniLoafBlend.value > 0.005 && physics.douniLoafBlend.value < 0.995)
            || abs(physics.douniLoafBlend.velocity) > 0.02
            || abs(physics.douniLeftRaise.velocity) > 0.05 || abs(physics.douniRightRaise.velocity) > 0.05
            || abs(physics.douniMouseBlend.velocity) > 0.05
            || abs(physics.kbImpactY.value) > 0.01 || abs(physics.kbImpactTilt.value) > 0.01
            || physics.angerIntensity.value > 0.02 || physics.dizzyIntensity.value > 0.02
            || physics.scruffDizzyIntensity.value > 0.02 || physics.mousePressMiddle.value > 0.02
            || wasYawning || physics.isYawning
            || (!isAsleep && (wasBlinking || physics.isBlinking || physics.musicIntensity > 0.01))
        let isActive = now - lastDirectInput < 0.8 || !input.activeKeys.isEmpty || physics.gamepad.keys != 0
            || mouseStartedMoving || mouseNearPet
            || input.leftMouseDown || input.rightMouseDown || input.otherMouseDown
            || view.isDraggingOrResizing || hasMotion
            || wasToastActive || view.toastActive  // hourly toast animates at full rate

        let desiredCadence: RenderCadence = isActive ? .active : (isAsleep ? .asleep : .idle)
        if desiredCadence != renderCadence {
            if desiredCadence == .asleep {
                CatRenderer.purgeVolatileCaches()
            }
            configureRenderTimer(for: desiredCadence)
        }
        if isActive || physics.holdsGamepad || wasHoldingGamepad || view.poseNeedsDisplay() {
            view.needsDisplay = true
        }
    }

    // MARK: - Menu Bar Icon & Menu

    private func setupStatusItem() {
        statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        if let button = statusItem.button {
            button.image = makeMenuBarCatIcon()
            button.toolTip = L("KuroCat 黑猫键盘桌宠", "KuroCat Desktop Pet", "KuroCat — питомец-котик")
        }
        let menu = NSMenu()
        menu.delegate = self
        statusItem.menu = menu
    }

    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        for item in buildMenu().items {
            item.menu?.removeItem(item)
            menu.addItem(item)
        }
    }

    private func buildMenu() -> NSMenu {
        let menu = NSMenu()
        let engine = InputEngine.shared
        let settings = CatSettings.shared
        let physics = overlayWindow.catView.physics

        func tr(_ zh: String, _ eng: String, _ ru: String) -> String { L(zh, eng, ru) }

        // Status header
        let statusPrefix = engine.status.needsAttention ? "⚠️" : "🟢"
        let statusText = engine.status.localizedDescription
        let statusItem = NSMenuItem(title: "\(statusPrefix) \(statusText)", action: engine.status.needsAttention ? #selector(openInputMonitoringSettings) : nil, keyEquivalent: "")
        statusItem.target = self
        menu.addItem(statusItem)

        if engine.status == .needsPermission {
            let grantItem = NSMenuItem(title: tr("🔑 前往系统设置开启「输入监控」...", "🔑 Open Input Monitoring Settings...", "🔑 Открыть настройки «Мониторинга ввода»..."), action: #selector(openInputMonitoringSettings), keyEquivalent: "")
            grantItem.target = self
            menu.addItem(grantItem)
        }

        // Live stats
        let statsTitle = L(
            "⌨️ 今日击键 \(engine.totalKeystrokesToday)  ·  KPM \(engine.currentKPM)  ·  摸猫 \(physics.totalPetSessions) 次",
            "⌨️ Today \(engine.totalKeystrokesToday)  ·  KPM \(engine.currentKPM)  ·  Pets \(physics.totalPetSessions)",
            "⌨️ Сегодня \(engine.totalKeystrokesToday)  ·  KPM \(engine.currentKPM)  ·  Погладили \(physics.totalPetSessions)")
        let statsItem = NSMenuItem(title: statsTitle, action: nil, keyEquivalent: "")
        statsItem.isEnabled = false
        menu.addItem(statsItem)

        menu.addItem(.separator())

        // Essential everyday actions only — everything else lives cleanly in the unified Settings window!
        let visItem = NSMenuItem(title: isPetVisible ? tr("隐藏桌宠", "Hide Pet", "Скрыть питомца") : tr("显示桌宠", "Show Pet", "Показать питомца"), action: #selector(toggleVisibility), keyEquivalent: "")
        visItem.target = self
        menu.addItem(visItem)

        // Quick Cat Skin switcher submenu
        let coatMenu = NSMenu()
        let library = SkinLibrary.shared
        let customActive = library.skin(id: settings.customSkin) != nil
        for coat in CatCoatTheme.allCases {
            let coatTitle = coat.localizedName
            let item = NSMenuItem(title: coatTitle, action: #selector(selectCoatTheme(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = coat.rawValue
            item.state = !customActive && settings.coatTheme == coat ? .on : .off
            coatMenu.addItem(item)
        }
        if !library.skins.isEmpty {
            coatMenu.addItem(.separator())
            for skin in library.skins {
                let item = NSMenuItem(title: library.displayName(for: skin), action: #selector(selectCustomSkin(_:)), keyEquivalent: "")
                item.target = self
                item.representedObject = skin.id
                item.state = settings.customSkin == skin.id ? .on : .off
                if !skin.author.isEmpty { item.toolTip = tr("作者：\(skin.author)", "Author: \(skin.author)", "Автор: \(skin.author)") }
                coatMenu.addItem(item)
            }
        }
        coatMenu.addItem(.separator())
        let importItem = NSMenuItem(title: tr("导入皮肤…", "Import Skin…", "Импорт скина…"), action: #selector(showDressingRoom), keyEquivalent: "")
        importItem.target = self
        coatMenu.addItem(importItem)
        let workshopItem = NSMenuItem(title: tr("打开皮肤工坊…", "Open Skin Workshop…", "Открыть мастерскую скинов…"), action: #selector(openSkinWorkshop), keyEquivalent: "")
        workshopItem.target = self
        coatMenu.addItem(workshopItem)
        let openDirItem = NSMenuItem(title: tr("打开皮肤文件夹", "Open Skins Folder", "Открыть папку скинов"), action: #selector(openSkinsFolder), keyEquivalent: "")
        openDirItem.target = self
        coatMenu.addItem(openDirItem)
        if !library.skins.isEmpty {
            coatMenu.addItem(.separator())
            let renameMenu = NSMenu()
            for skin in library.skins {
                let item = NSMenuItem(title: "✏️ " + library.displayName(for: skin), action: #selector(renameCustomSkin(_:)), keyEquivalent: "")
                item.target = self
                item.representedObject = skin.id
                renameMenu.addItem(item)
            }
            let renameParent = NSMenuItem(title: tr("✏️ 重命名皮肤…", "✏️ Rename Skin…", "✏️ Переименовать скин…"), action: nil, keyEquivalent: "")
            renameParent.submenu = renameMenu
            coatMenu.addItem(renameParent)

            let deleteMenu = NSMenu()
            for skin in library.skins {
                let delTitle = "🗑 " + library.displayName(for: skin)
                let item = NSMenuItem(title: delTitle, action: #selector(deleteCustomSkin(_:)), keyEquivalent: "")
                item.attributedTitle = NSAttributedString(
                    string: delTitle,
                    attributes: [.foregroundColor: NSColor.systemRed, .font: NSFont.menuFont(ofSize: 0)]
                )
                item.target = self
                item.representedObject = skin.id
                deleteMenu.addItem(item)
            }
            let deleteTitle = tr("🗑 删除已导入皮肤…", "🗑 Delete Imported Skin…", "🗑 Удалить импортированный скин…")
            let deleteParent = NSMenuItem(title: deleteTitle, action: nil, keyEquivalent: "")
            deleteParent.attributedTitle = NSAttributedString(
                string: deleteTitle,
                attributes: [.foregroundColor: NSColor.systemRed, .font: NSFont.boldSystemFont(ofSize: NSFont.systemFontSize)]
            )
            deleteParent.submenu = deleteMenu
            coatMenu.addItem(deleteParent)

            let batchTitle = tr("📦 批量删除皮肤…", "📦 Batch Delete Skins…", "📦 Удалить несколько скинов…")
            let batchItem = NSMenuItem(title: batchTitle, action: #selector(openSkinManagerWindow), keyEquivalent: "")
            batchItem.attributedTitle = NSAttributedString(
                string: batchTitle,
                attributes: [.foregroundColor: NSColor.systemRed, .font: NSFont.menuFont(ofSize: 0)]
            )
            batchItem.target = self
            coatMenu.addItem(batchItem)
        }
        let coatParent = NSMenuItem(title: tr("猫咪皮肤 🐱", "Cat Skin 🐱", "Скин кота 🐱"), action: nil, keyEquivalent: "")
        coatParent.submenu = coatMenu
        menu.addItem(coatParent)

        let websiteItem = NSMenuItem(
            title: tr("🌐 软件官网 (kurocat.cc)", "🌐 Website (kurocat.cc)", "🌐 Сайт (kurocat.cc)"),
            action: #selector(openWebsite),
            keyEquivalent: ""
        )
        websiteItem.target = self
        menu.addItem(websiteItem)

        let levelKbItem = NSMenuItem(
            title: tr("键盘水平摆放（平行屏幕）", "Level Keyboard (Parallel to Screen)", "Ровная клавиатура (параллельно экрану)"),
            action: #selector(toggleLevelKeyboard),
            keyEquivalent: ""
        )
        levelKbItem.target = self
        levelKbItem.state = settings.levelKeyboard ? .on : .off
        menu.addItem(levelKbItem)

        let settingsItem = NSMenuItem(title: tr("⚙️ 设置…", "⚙️ Settings…", "⚙️ Настройки…"), action: #selector(openSettingsWindow), keyEquivalent: ",")
        settingsItem.target = self
        menu.addItem(settingsItem)

        menu.addItem(.separator())

        let changelogItem = NSMenuItem(
            title: tr("✨ 更新日志 (v\(currentAppVersion))", "✨ What's New (v\(currentAppVersion))", "✨ Что нового (v\(currentAppVersion))"),
            action: #selector(openChangelog),
            keyEquivalent: ""
        )
        changelogItem.target = self
        menu.addItem(changelogItem)

        if let ver = availableUpdateVersion {
            let title = isUpdating
                ? tr("⏳ 正在下载更新 \(ver)...", "⏳ Downloading update \(ver)...", "⏳ Загрузка обновления \(ver)...")
                : tr("🆕 发现新版本 \(ver) — 点击自动更新", "🆕 Update Available \(ver) — Click to Update", "🆕 Доступно обновление \(ver) — нажмите, чтобы обновить")
            let updateItem = NSMenuItem(title: title, action: #selector(openUpdateDownload), keyEquivalent: "")
            updateItem.target = self
            updateItem.isEnabled = !isUpdating
            menu.addItem(updateItem)
        } else {
            let checkTitle = isCheckingUpdates
                ? tr("⏳ 正在检查更新...", "⏳ Checking for Updates...", "⏳ Проверка обновлений...")
                : tr("检查更新 (v\(currentAppVersion))", "Check for Updates (v\(currentAppVersion))", "Проверить обновления (v\(currentAppVersion))")
            let checkItem = NSMenuItem(
                title: checkTitle,
                action: #selector(manualCheckForUpdates),
                keyEquivalent: ""
            )
            checkItem.target = self
            checkItem.isEnabled = !isCheckingUpdates
            menu.addItem(checkItem)
        }

        menu.addItem(.separator())

        let relaunchItem = NSMenuItem(title: tr("重启 KuroCat", "Restart KuroCat", "Перезапустить KuroCat"), action: #selector(relaunchApp), keyEquivalent: "")
        relaunchItem.target = self
        menu.addItem(relaunchItem)

        let quitItem = NSMenuItem(title: tr("退出 KuroCat", "Quit KuroCat", "Выйти из KuroCat"), action: #selector(quitApp), keyEquivalent: "q")
        quitItem.target = self
        menu.addItem(quitItem)

        return menu
    }

    @objc private func gamepadConnectionChanged(_ notification: Notification) {
        DispatchQueue.main.async { [weak self] in
            guard let self else { return }
            if notification.name == .GCControllerDidDisconnect, let pad = notification.object as? GCController {
                let id = self.gamepadID(pad)
                self.postponedGamepads.remove(id)
                if self.gamepadPromptID == id { self.dismissGamepadPrompt() }
                if self.activeGamepad === pad { self.activeGamepad = nil }
            }
            self.wakeToActive()
        }
    }

    private func gamepadID(_ pad: GCController) -> String {
        [pad.productCategory, pad.vendorName ?? ""].map {
            $0.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        }.joined(separator: "|")
    }

    private func gamepadInput(_ pad: GCController) -> GamepadInput {
        var input = GamepadInput()
        func read(_ buttons: [GCControllerButtonInput?], startingAt start: Int = 0) {
            for (index, button) in buttons.enumerated() where button?.isPressed == true {
                input.keys |= GamepadPose.bit(start + index)
            }
        }
        if let extended = pad.extendedGamepad {
            // Game Controller's ABXY positions are south, east, west, north.
            read([extended.buttonA,extended.buttonB,extended.buttonX,extended.buttonY,
                  extended.leftShoulder,extended.rightShoulder,nil,nil,
                  extended.leftThumbstickButton,extended.rightThumbstickButton,
                  extended.buttonOptions,extended.buttonMenu,
                  extended.dpad.up,extended.dpad.down,extended.dpad.left,extended.dpad.right])
            if #available(macOS 12.0,*), pad.physicalInputProfile.buttons[GCInputButtonShare]?.isPressed == true {
                input.keys |= GamepadPose.bit(10)
            }
            input.lt = CGFloat(extended.leftTrigger.value)
            input.rt = CGFloat(extended.rightTrigger.value)
            let l = extended.leftThumbstick, r = extended.rightThumbstick
            let leftLength = hypot(l.xAxis.value, l.yAxis.value)
            let rightLength = hypot(r.xAxis.value, r.yAxis.value)
            let stick = leftLength >= rightLength ? l : r
            input.x = CGFloat(stick.xAxis.value)
            input.y = -CGFloat(stick.yAxis.value)
        } else if let micro = pad.microGamepad {
            read([micro.buttonA,nil,micro.buttonX,nil,nil,nil,nil,nil,nil,nil,nil,micro.buttonMenu,
                  micro.dpad.up,micro.dpad.down,micro.dpad.left,micro.dpad.right])
        }
        return input
    }

    private func updateGamepad(physics: CatPhysics, dt: CGFloat, supportsGamepad: Bool) {
        let settings = CatSettings.shared
        let controllers = settings.gamepadMode == 4 ? [] : GCController.controllers().filter {
            $0.extendedGamepad != nil || $0.microGamepad != nil
        }
        let pad = activeGamepad.flatMap { candidate in controllers.first { $0 === candidate } } ?? controllers.first
        if activeGamepad !== pad {
            activeGamepad = pad
            physics.gamepad = GamepadPose()
        }
        guard let pad else {
            dismissGamepadPrompt()
            physics.gamepad.update(GamepadInput(), layout: 0, dt: dt)
            return
        }
        let id = gamepadID(pad)
        let layout = settings.gamepadMode == 0
            ? settings.gamepadLayouts[id] ?? (id == "|" ? settings.gamepadDefault : 0)
            : settings.gamepadMode
        if !supportsGamepad || layout != 0 {
            dismissGamepadPrompt()
        } else if !postponedGamepads.contains(id) {
            let sony = ["sony","playstation","dualshock","dualsense"].contains { id.contains($0) }
            let nintendo = ["nintendo","switch","joy-con"].contains { id.contains($0) }
            showGamepadPrompt(id: id, recommendation: sony ? 2 : nintendo ? 3 : 1)
        }
        physics.gamepad.update(gamepadInput(pad), layout: supportsGamepad ? layout : 0, dt: dt)
    }

    private func showGamepadPrompt(id: String, recommendation: Int) {
        guard gamepadPrompt == nil else { return }
        let window = NSPanel(contentRect: NSRect(x: 0,y: 0,width: 450,height: 132),
                             styleMask: [.titled,.closable,.nonactivatingPanel],backing: .buffered,defer: false)
        window.title = L("首次连接手柄 · 请选择键位分布", "Gamepad Connected · Choose Button Layout", "Геймпад подключён · Выберите раскладку")
        window.appearance = NSAppearance(named: .aqua)
        window.backgroundColor = .white
        window.isReleasedWhenClosed = false
        let content = NSView(frame: NSRect(x: 0,y: 0,width: 450,height: 132))
        let hint = NSTextField(labelWithString: L("按键气泡按所选键位显示。", "Button badges use your chosen layout.", "Подсказки кнопок следуют выбранной раскладке."))
        hint.frame = NSRect(x: 20,y: 99,width: 410,height: 18)
        content.addSubview(hint)
        let picker = NSPopUpButton(frame: NSRect(x: 18,y: 60,width: 414,height: 28))
        picker.addItems(withTitles: [
            L("Xbox · 下 A 右 B · 错位摇杆", "Xbox · Bottom A, right B · Offset sticks", "Xbox · A снизу, B справа · Асимметричные стики"),
            L("PlayStation · ✕ ○ □ △ · 对称摇杆", "PlayStation · ✕ ○ □ △ · Symmetric sticks", "PlayStation · ✕ ○ □ △ · Симметричные стики"),
            L("Nintendo Switch · 下 B 右 A · 错位摇杆", "Nintendo Switch · Bottom B, right A · Offset sticks", "Nintendo Switch · B снизу, A справа · Асимметричные стики")
        ])
        picker.selectItem(at: recommendation - 1)
        content.addSubview(picker)
        let confirm = NSButton(title: L("确认", "Confirm", "Выбрать"),target:self,action:#selector(confirmGamepadPrompt))
        confirm.frame = NSRect(x: 345,y: 15,width: 88,height: 30)
        confirm.keyEquivalent = "\r"
        content.addSubview(confirm)
        let later = NSButton(title: L("稍后", "Later", "Позже"),target:self,action:#selector(postponeGamepadPrompt))
        later.frame = NSRect(x: 250,y: 15,width: 88,height: 30)
        later.keyEquivalent = "\u{1b}"
        content.addSubview(later)
        window.contentView = content
        gamepadPrompt = window
        gamepadPicker = picker
        gamepadPromptID = id
        releaseOnClose(window) { [weak self, weak window] in
            guard let self, self.gamepadPrompt === window else { return }
            self.postponedGamepads.insert(id)
            self.gamepadPrompt = nil
            self.gamepadPicker = nil
            self.gamepadPromptID = nil
        }
        window.level = .floating
        window.hidesOnDeactivate = false
        window.center()
        window.orderFrontRegardless()
    }

    private func dismissGamepadPrompt() {
        let window = gamepadPrompt
        gamepadPrompt = nil
        gamepadPicker = nil
        gamepadPromptID = nil
        window?.close()
    }

    @objc private func confirmGamepadPrompt() {
        if let id = gamepadPromptID, let picker = gamepadPicker {
            CatSettings.shared.confirmGamepad(id, layout: picker.indexOfSelectedItem + 1)
        }
        dismissGamepadPrompt()
        wakeToActive()
    }

    @objc private func postponeGamepadPrompt() {
        if let id = gamepadPromptID { postponedGamepads.insert(id) }
        dismissGamepadPrompt()
    }

    @objc private func openSettingsWindow() {
        if settingsWindow == nil {
            let ctrl = SettingsWindowController()
            ctrl.onSettingsChanged = { [weak self] in
                self?.wakeToActive(immediateRedraw: true)
                self?.dressingRoom?.refresh()
            }
            ctrl.onScaleChanged = { [weak self] newScale in
                self?.overlayWindow.applyScale(newScale)
                self?.wakeToActive()
            }
            ctrl.onResetPoseAndPosition = { [weak self] in
                self?.overlayWindow.applyScale(1.0)
                self?.overlayWindow.resetPosition()
                self?.wakeToActive(immediateRedraw: true)
            }
            ctrl.onOpenDressingRoom = { [weak self] in
                self?.showDressingRoom()
            }
            ctrl.onOpenSkinManager = { [weak self] in
                self?.openSkinManagerWindow()
            }
            ctrl.onSkinsDirectoryChanged = { [weak self] in
                self?.overlayWindow.catView.needsDisplay = true
                self?.dressingRoom?.refresh()
                self?.skinManagerWindow?.refresh()
            }
            ctrl.onRenameSkin = { [weak self] id in
                self?.performRenameSkin(id: id)
            }
            ctrl.onDeleteSkin = { [weak self] id in
                self?.performDeleteSkin(id: id)
            }
            ctrl.onImportKeyboardSkin = { [weak self] in
                self?.promptImportKeyboardSkin()
            }
            ctrl.onApplyWindowLevel = { [weak self] in
                self?.overlayWindow.applyWindowLevelAndBehavior()
                self?.dressingRoom?.syncWindowLevel()
                self?.settingsWindow?.syncWindowLevel()
                self?.skinManagerWindow?.syncWindowLevel()
                self?.updatePromptController?.syncWindowLevel()
                self?.syncWindowTopmost()
            }
            ctrl.onApplyOBSMode = { [weak self] in
                self?.overlayWindow.applyOBSMode()
                self?.wakeToActive(immediateRedraw: true)
            }
            ctrl.onAutoHideChanged = { [weak self] in
                guard let self else { return }
                if !CatSettings.shared.autoHideFullscreen && self.hiddenByFullscreen {
                    self.hiddenByFullscreen = false
                    self.overlayWindow.alphaValue = 1.0
                    self.wakeToActive(immediateRedraw: true)
                }
            }
            ctrl.getAutoStart = { [weak self] in
                self?.isAutoStartEnabled() ?? false
            }
            ctrl.setAutoStart = { [weak self] on in
                _ = self?.setAutoStartEnabled(on)
            }
            ctrl.onLanguageChanged = { [weak self] in
                self?.wakeToActive(immediateRedraw: true)
            }
            releaseOnClose(ctrl.window) { [weak self] in self?.settingsWindow = nil }
            settingsWindow = ctrl
        }
        settingsWindow?.present()
    }

    private func releaseOnClose(_ window: NSWindow?, clear: @escaping () -> Void) {
        guard let window else { return }
        var token: NSObjectProtocol?
        token = NotificationCenter.default.addObserver(
            forName: NSWindow.willCloseNotification,
            object: window,
            queue: .main
        ) { _ in
            if let token {
                NotificationCenter.default.removeObserver(token)
            }
            DispatchQueue.main.async {
                clear()
            }
        }
    }

    private func purgeSkinCachesIfNeeded() {
        if CatSettings.shared.activeSkin.renderStyle != .beagle {
            BeagleAtlas.purgeCache()
        }
        CatRenderer.purgeVolatileCaches()
    }

    // MARK: - Actions

    @objc private func openInputMonitoringSettings() {
        if InputEngine.shared.status == .needsRestart {
            NSApp.activate(ignoringOtherApps: true)
            let alert = NSAlert()
            alert.messageText = L("已授权，键盘监听启动失败", "Permission granted, but keyboard monitoring failed to start", "Доступ выдан, но отслеживание клавиатуры не запустилось")
            alert.informativeText = L(
                "请重启 KuroCat，让系统重新建立键盘监听。\n当前程序位置：\(Bundle.main.bundlePath)",
                "Restart KuroCat so macOS can set up keyboard monitoring again.\nApp location: \(Bundle.main.bundlePath)",
                "Перезапустите KuroCat, чтобы macOS заново включила отслеживание клавиатуры.\nРасположение приложения: \(Bundle.main.bundlePath)")
            alert.addButton(withTitle: L("重启 KuroCat", "Restart KuroCat", "Перезапустить KuroCat"))
            alert.addButton(withTitle: L("打开输入监控", "Open Input Monitoring", "Открыть «Мониторинг ввода»"))
            alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
            let response = runModalAlert(alert)
            if response == .alertFirstButtonReturn {
                relaunchApp()
                return
            }
            if response != .alertSecondButtonReturn { return }
        }
        InputEngine.shared.requestPermissionsAndOpenSettings()
    }

    private func updateStatusItemToolTip() {
        guard let button = statusItem?.button else { return }
        if isPetVisible {
            button.toolTip = L("KuroCat 黑猫键盘桌宠", "KuroCat Desktop Pet", "KuroCat — питомец-котик")
        } else {
            button.toolTip = L("KuroCat 黑猫键盘桌宠（已隐藏 · 点击菜单「显示桌宠」唤回）", "KuroCat (Hidden — Click to Show Pet)", "KuroCat (скрыт — выберите «Показать питомца» в меню)")
        }
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        if !isPetVisible {
            toggleVisibility()
        }
        return true
    }

    @objc private func toggleVisibility() {
        isPetVisible.toggle()
        statusItem?.isVisible = true
        if isPetVisible {
            hiddenByFullscreen = false
            lastFrameTime = CACurrentMediaTime()
            overlayWindow.applyWindowLevelAndBehavior()
            overlayWindow.orderFrontRegardless()
            wakeToActive(immediateRedraw: true)
            syncWindowTopmost()
        } else {
            configureRenderTimer(for: .paused)
            overlayWindow.orderOut(nil)
        }
        updateStatusItemToolTip()
    }

    @objc private func selectTabletMode(_ sender: NSMenuItem) {
        if let mode = sender.representedObject as? Int {
            CatSettings.shared.tabletMode = mode
            wakeToActive(immediateRedraw: true)
        }
    }

    @objc private func toggleClickThrough() {
        CatSettings.shared.fullClickThrough.toggle()
    }

    @objc private func toggleFullScreenOverlay() {
        CatSettings.shared.fullScreenOverlay.toggle()
        overlayWindow.applyWindowLevelAndBehavior()
        dressingRoom?.syncWindowLevel()
        settingsWindow?.syncWindowLevel()
        updatePromptController?.syncWindowLevel()
        syncWindowTopmost()
    }

    // MARK: - Topmost Watchdog (Space / App Activation)

    private func startWindowWatchdog() {
        let nc = NSWorkspace.shared.notificationCenter
        nc.addObserver(self, selector: #selector(handleWorkspaceStateChanged),
                       name: NSWorkspace.activeSpaceDidChangeNotification, object: nil)
        nc.addObserver(self, selector: #selector(handleWorkspaceStateChanged),
                       name: NSWorkspace.didActivateApplicationNotification, object: nil)

        windowWatchdogTimer?.invalidate()
        let timer = Timer(timeInterval: 1.0, repeats: true) { [weak self] _ in
            self?.overlayWindow.catView.refreshCodexQuota()
            self?.syncWindowTopmost()
        }
        timer.tolerance = 0.4
        RunLoop.main.add(timer, forMode: .common)
        windowWatchdogTimer = timer
    }

    @objc private func handleWorkspaceStateChanged() {
        syncWindowTopmost()
    }

    private func syncWindowTopmost() {
        guard let overlayWindow, isPetVisible, !hiddenByFullscreen, !screensAsleep, !isPresentingModalAlert else { return }
        let s = CatSettings.shared
        let obsBg = (s.obsCaptureMode > 0 && s.obsHideDesktop)
        if obsBg { return }
        if s.fullScreenOverlay {
            overlayWindow.orderFrontRegardless()
        }
    }

    /// Presents a modal NSAlert strictly above the overlay window (whose .popUpMenuWindow level 101
    /// would otherwise obscure and intercept clicks on a standard .modalPanel level-8 alert).
    @discardableResult
    private func runModalAlert(_ alert: NSAlert) -> NSApplication.ModalResponse {
        runWithOverlayYielding {
            alert.window.level = NSWindow.Level(rawValue: max(
                Int(CGWindowLevelForKey(.screenSaverWindow)),
                Int(CGWindowLevelForKey(.popUpMenuWindow)) + 2
            ))
            // Note: .canJoinAllSpaces and .moveToActiveSpace are mutually exclusive in AppKit
            // and combining them throws NSInternalInconsistencyException (bypassing Swift defer).
            alert.window.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
            NSApp.activate(ignoringOtherApps: true)
            alert.window.orderFrontRegardless()
            return alert.runModal()
        }
    }

    private func runWithOverlayYielding<T>(_ body: () -> T) -> T {
        let wasPresenting = modalAlertDepth > 0
        modalAlertDepth += 1
        if !wasPresenting {
            overlayWindow?.catView.forceClickThroughForModal = true
            let obsBg = (CatSettings.shared.obsCaptureMode > 0 && CatSettings.shared.obsHideDesktop)
            if let overlayWindow, !obsBg {
                overlayWindow.level = .floating
                overlayWindow.ignoresMouseEvents = true
            }
        }
        defer {
            modalAlertDepth = max(0, modalAlertDepth - 1)
            if modalAlertDepth == 0 {
                overlayWindow?.catView.forceClickThroughForModal = false
                let obsBg = (CatSettings.shared.obsCaptureMode > 0 && CatSettings.shared.obsHideDesktop)
                if let overlayWindow, !obsBg {
                    overlayWindow.applyWindowLevelAndBehavior()
                    syncWindowTopmost()
                }
            }
        }
        return body()
    }

    // MARK: - Launch at Login (macOS LaunchAgent — works reliably for signed & ad-hoc builds)

    private var launchAgentURL: URL {
        let dir = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/LaunchAgents", isDirectory: true)
        return dir.appendingPathComponent("com.chanke.kurocat.plist")
    }

    private func isAutoStartEnabled() -> Bool {
        FileManager.default.fileExists(atPath: launchAgentURL.path)
    }

    @discardableResult
    private func setAutoStartEnabled(_ enable: Bool) -> Bool {
        let fm = FileManager.default
        let url = launchAgentURL
        if enable {
            do {
                try fm.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
                let appPath = Bundle.main.bundlePath
                let plist: [String: Any] = [
                    "Label": "com.chanke.kurocat",
                    "ProgramArguments": ["/usr/bin/open", "-a", appPath],
                    "RunAtLoad": true,
                    "KeepAlive": false
                ]
                let data = try PropertyListSerialization.data(fromPropertyList: plist, format: .xml, options: 0)
                try data.write(to: url, options: .atomic)
                return true
            } catch {
                return false
            }
        } else {
            do {
                if fm.fileExists(atPath: url.path) {
                    try fm.removeItem(at: url)
                }
                return true
            } catch {
                return false
            }
        }
    }

    @objc private func toggleAutoStart() {
        _ = setAutoStartEnabled(!isAutoStartEnabled())
    }

    @objc private func toggleKeyBadges() {
        CatSettings.shared.showKeyBadges.toggle()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleMouseBadges() {
        CatSettings.shared.showMouseBadges.toggle()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleKeyLegends() {
        CatSettings.shared.showKeyLegends.toggle()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleFootEgg() {
        CatSettings.shared.footEasterEgg.toggle()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleTailEgg() {
        CatSettings.shared.tailEasterEgg.toggle()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleKeyboardMarquee() {
        CatSettings.shared.keyboardMarquee.toggle()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleLevelKeyboard() {
        CatSettings.shared.levelKeyboard.toggle()
        wakeToActive(immediateRedraw: true)
        settingsWindow?.refresh()
    }

    @objc private func togglePetInteraction() {
        CatSettings.shared.petInteraction.toggle()
    }

    @objc private func selectOBSCaptureMode(_ sender: NSMenuItem) {
        guard let num = sender.representedObject as? NSNumber else { return }
        CatSettings.shared.obsCaptureMode = num.intValue
        if num.intValue == 0 {
            CatSettings.shared.obsHideDesktop = false
        }
        overlayWindow.applyOBSMode()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleOBSHideDesktop() {
        CatSettings.shared.obsHideDesktop.toggle()
        overlayWindow.applyOBSMode()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func toggleAutoHideFullscreen() {
        CatSettings.shared.autoHideFullscreen.toggle()
        if !CatSettings.shared.autoHideFullscreen && hiddenByFullscreen {
            hiddenByFullscreen = false
            overlayWindow.alphaValue = 1.0
            wakeToActive(immediateRedraw: true)
        }
    }

    private static func isOtherAppFullscreen() -> Bool {
        guard let front = NSWorkspace.shared.frontmostApplication,
              front.processIdentifier != ProcessInfo.processInfo.processIdentifier,
              front.bundleIdentifier != "com.apple.finder" else {
            return false
        }
        guard let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID) as? [[String: Any]] else {
            return false
        }
        // Window and display bounds both use Quartz global coordinates.
        var displayCount: UInt32 = 0
        guard CGGetActiveDisplayList(0, nil, &displayCount) == .success, displayCount > 0 else {
            return false
        }
        var displayIDs = [CGDirectDisplayID](repeating: 0, count: Int(displayCount))
        guard CGGetActiveDisplayList(displayCount, &displayIDs, &displayCount) == .success else {
            return false
        }
        let displays = displayIDs.prefix(Int(displayCount)).map(CGDisplayBounds)
        let pid = front.processIdentifier
        for window in list {
            // Native fullscreen and browser video can use an elevated window layer.
            guard let ownerPID = window[kCGWindowOwnerPID as String] as? pid_t, ownerPID == pid,
                  let layer = window[kCGWindowLayer as String] as? Int, layer >= 0,
                  (window[kCGWindowAlpha as String] as? Double ?? 1) > 0,
                  let bounds = window[kCGWindowBounds as String] as? [String: Any],
                  let rect = CGRect(dictionaryRepresentation: bounds as CFDictionary) else { continue }
            if coversFullscreenDisplay(rect, displays: displays) { return true }
        }
        return false
    }

    private static func coversFullscreenDisplay(_ window: CGRect, displays: [CGRect]) -> Bool {
        var bestDisplay: CGRect?
        var bestOverlap: CGFloat = 0
        for display in displays {
            let intersection = window.intersection(display)
            guard !intersection.isEmpty else { continue }
            let overlap = intersection.width * intersection.height
            if overlap > bestOverlap {
                bestOverlap = overlap
                bestDisplay = display
            }
        }
        guard let display = bestDisplay else { return false }
        let tolerance: CGFloat = 2
        return window.minX <= display.minX + tolerance && window.minY <= display.minY + tolerance
            && window.maxX >= display.maxX - tolerance && window.maxY >= display.maxY - tolerance
    }

    @objc private func selectLanguage(_ sender: NSMenuItem) {
        guard let code = sender.representedObject as? String else { return }
        CatSettings.shared.language = code
        updateStatusItemToolTip()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func selectScale(_ sender: NSMenuItem) {
        guard let num = sender.representedObject as? NSNumber else { return }
        overlayWindow.applyScale(CGFloat(num.doubleValue))
        wakeToActive()
    }

    @objc private func selectCoatTheme(_ sender: NSMenuItem) {
        guard let raw = sender.representedObject as? String,
              let coat = CatCoatTheme(rawValue: raw) else { return }
        CatSettings.shared.overrideSkinIris = false
        CatSettings.shared.customSkin = ""
        CatSettings.shared.coatTheme = coat
        // Auto-pair signature eye color (still freely overridable via 瞳色切换!)
        switch coat {
        case .classicBlack:
            CatSettings.shared.eyeTheme = .neonChartreuse
        case .siamese:
            CatSettings.shared.eyeTheme = .siameseBlue
        case .shorthair:
            CatSettings.shared.eyeTheme = .referenceHazel
        case .orangeWhite:
            CatSettings.shared.eyeTheme = .warmAmber
        }
        purgeSkinCachesIfNeeded()
        wakeToActive(immediateRedraw: true)
        dressingRoom?.refresh()
        settingsWindow?.refresh()
    }

    // MARK: - Imported skins (换装间)

    private static let skinWorkshopURLString = "https://chanke17.github.io/KuroCat-Workshop/"
    private static let keyboardPlazaURLString = "https://chanke17.github.io/KuroCat-Workshop/#keyboards"
    private static let websiteURLString = "https://kurocat.cc"

    func application(_ application: NSApplication, open urls: [URL]) {
        for url in urls {
            importDroppedFile(from: url)
        }
    }

    private func importDroppedFile(from url: URL) {
        if KeyboardSkinSpec.looksLikeKeyboardJSON(url) {
            importKeyboardSkin(from: url)
        } else if url.pathExtension.lowercased() == "kurocat" {
            importSkin(from: url)
        }
    }

    @objc private func openSkinWorkshop() {
        if let url = URL(string: Self.skinWorkshopURLString) {
            NSWorkspace.shared.open(url)
        }
    }

    @objc private func openWebsite() {
        if let url = URL(string: Self.websiteURLString) {
            NSWorkspace.shared.open(url)
        }
    }

    @objc private func openSkinsFolder() {
        let dir = SkinLibrary.directory
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        NSWorkspace.shared.open(dir)
    }

    @objc private func showDressingRoom() {
        if dressingRoom == nil {
            let controller = DressingRoomWindowController()
            controller.onImport = { [weak self] url in self?.importSkin(from: url) }
            releaseOnClose(controller.window) { [weak self] in self?.dressingRoom = nil }
            dressingRoom = controller
        }
        dressingRoom?.present()
    }

    /// Validates and stores a `.kurocat`, then wears it. Invalid files get a Chinese explanation.
    private func importSkin(from url: URL) {
        do {
            let id = try SkinLibrary.shared.importFile(url)
            CatSettings.shared.overrideSkinIris = false
            CatSettings.shared.customSkin = id
            let skin = SkinLibrary.shared.skin(id: id)
            let skinName = skin?.name ?? L("新皮肤", "new skin", "новый скин")
            var message = L("已换上「\(skinName)」", "Now wearing “\(skinName)”", "Надет скин «\(skinName)»")
            if let author = skin?.author, !author.isEmpty { message += L("（作者：\(author)）", " (by \(author))", " (автор: \(author))") }
            if let sk = skin, SkinLibrary.shared.skins.filter({ $0.name == sk.name }).count > 1 {
                message += L(" · 存在同名皮肤，已附加短编号区分", " · A skin with the same name exists, so a short ID was added", " · Скин с таким именем уже есть, добавлен короткий номер")
            }
            dressingRoom?.setStatus("✓ " + message, kind: 1)
            wakeToActive(immediateRedraw: true)
            dressingRoom?.refresh()
            settingsWindow?.refresh()
            skinManagerWindow?.refresh()
        } catch {
            let reason = error.localizedDescription
            // With 换装间 open the red status line explains it in place; an alert is only for drops onto the cat.
            if let room = dressingRoom, room.isVisible {
                room.setStatus(L("没能导入「\(url.lastPathComponent)」：\(reason)", "Couldn't import “\(url.lastPathComponent)”: \(reason)", "Не удалось импортировать «\(url.lastPathComponent)»: \(reason)"), kind: 2)
                return
            }
            let alert = NSAlert()
            alert.alertStyle = .warning
            alert.messageText = L("无法导入这个皮肤", "Couldn't import this skin", "Не удалось импортировать скин")
            alert.informativeText = L("「\(url.lastPathComponent)」：\(reason)", "“\(url.lastPathComponent)”: \(reason)", "«\(url.lastPathComponent)»: \(reason)")
            alert.addButton(withTitle: L("知道了", "OK", "Понятно"))
            runModalAlert(alert)
        }
    }

    @objc private func selectCustomSkin(_ sender: NSMenuItem) {
        guard let id = sender.representedObject as? String else { return }
        CatSettings.shared.overrideSkinIris = false
        CatSettings.shared.customSkin = id
        purgeSkinCachesIfNeeded()
        wakeToActive(immediateRedraw: true)
        dressingRoom?.refresh()
        settingsWindow?.refresh()
    }

    @objc private func renameCustomSkin(_ sender: NSMenuItem) {
        guard let id = sender.representedObject as? String else { return }
        performRenameSkin(id: id)
    }

    private func performRenameSkin(id: String) {
        guard let skin = SkinLibrary.shared.skin(id: id) else { return }
        let alert = NSAlert()
        alert.messageText = L("重命名皮肤", "Rename Skin", "Переименовать скин")
        alert.informativeText = L("为「\(skin.name)」输入新的名称（最多 40 字）：", "Enter a new name for “\(skin.name)” (up to 40 characters):", "Новое название для «\(skin.name)» (не больше 40 символов):")
        alert.addButton(withTitle: L("保存", "Rename", "Сохранить"))
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))

        let input = NSTextField(frame: NSRect(x: 0, y: 0, width: 260, height: 24))
        input.stringValue = skin.name
        alert.accessoryView = input
        alert.window.initialFirstResponder = input
        guard runModalAlert(alert) == .alertFirstButtonReturn else { return }

        let newName = input.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        if newName.isEmpty || newName == skin.name { return }
        do {
            let newId = try SkinLibrary.shared.rename(id: id, newName: newName)
            if CatSettings.shared.customSkin == id {
                CatSettings.shared.customSkin = newId
            }
            dressingRoom?.refresh()
            settingsWindow?.refresh()
            skinManagerWindow?.refresh()
        } catch {
            let failed = NSAlert()
            failed.alertStyle = .warning
            failed.messageText = L("重命名失败", "Rename Failed", "Не удалось переименовать")
            failed.informativeText = error.localizedDescription
            runModalAlert(failed)
        }
    }

    @objc private func deleteCustomSkin(_ sender: NSMenuItem) {
        guard let id = sender.representedObject as? String else { return }
        performDeleteSkin(id: id)
    }

    private func performDeleteSkin(id: String) {
        guard let skin = SkinLibrary.shared.skin(id: id) else { return }
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = L("删除皮肤「\(skin.name)」？", "Delete skin “\(skin.name)”?", "Удалить скин «\(skin.name)»?")
        alert.informativeText = L("会从皮肤文件夹里删除这个文件，删除后需要重新导入。", "The file will be removed from your skins folder. You'll need to import it again to use it.", "Файл будет удалён из папки скинов. Чтобы снова его использовать, придётся импортировать заново.")
        let delBtn = alert.addButton(withTitle: L("🗑 删除", "🗑 Delete", "🗑 Удалить"))
        if #available(macOS 11.0, *) { delBtn.hasDestructiveAction = true }
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
        guard runModalAlert(alert) == .alertFirstButtonReturn else { return }
        if !SkinLibrary.shared.remove(id: id) {
            let failed = NSAlert()
            let path = SkinLibrary.directory.appendingPathComponent("\(id).kurocat").path
            failed.messageText = L("删除失败", "Delete Failed", "Не удалось удалить")
            failed.informativeText = L("无法删除 \(path)", "Couldn't delete \(path)", "Не удалось удалить \(path)")
            runModalAlert(failed)
            return
        }
        if CatSettings.shared.customSkin == id { CatSettings.shared.customSkin = "" }
        wakeToActive(immediateRedraw: true)
        dressingRoom?.refresh()
        settingsWindow?.refresh()
        skinManagerWindow?.refresh()
    }

    @objc private func openSkinManagerWindow() {
        if skinManagerWindow == nil {
            let ctrl = SkinBatchDeleteWindowController()
            ctrl.onBatchDelete = { [weak self] ids in
                self?.performBatchDeleteSkins(ids: ids) ?? false
            }
            releaseOnClose(ctrl.window) { [weak self] in self?.skinManagerWindow = nil }
            skinManagerWindow = ctrl
        }
        skinManagerWindow?.present()
    }

    @discardableResult
    private func performBatchDeleteSkins(ids: [String]) -> Bool {
        let targets = ids.compactMap { SkinLibrary.shared.skin(id: $0) }
        guard !targets.isEmpty else { return false }
        let previewNames = targets.prefix(6).map { "• " + SkinLibrary.shared.displayName(for: $0) }.joined(separator: "\n")
        let extra = targets.count > 6
            ? L("\n……等共 \(targets.count) 款皮肤", "\n...and \(targets.count - 6) more", "\n...и ещё \(targets.count - 6)")
            : ""

        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = L("确认批量删除这 \(targets.count) 款皮肤？", "Delete \(targets.count) selected skin(s)?", "Удалить выбранные скины (\(targets.count))?")
        alert.informativeText = L(
            "以下 .kurocat 文件会从皮肤文件夹中删除，删除后需重新导入：\n\n",
            "These .kurocat files will be permanently removed from your skins folder:\n\n",
            "Эти файлы .kurocat будут удалены из папки скинов без возможности восстановления:\n\n") + previewNames + extra
        let delBtn = alert.addButton(withTitle: L("🗑 全部删除 (\(targets.count))", "🗑 Delete \(targets.count)", "🗑 Удалить (\(targets.count))"))
        if #available(macOS 11.0, *) { delBtn.hasDestructiveAction = true }
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
        guard runModalAlert(alert) == .alertFirstButtonReturn else { return false }

        let targetIDs = targets.map { $0.id }
        let result = SkinLibrary.shared.removeMany(ids: targetIDs)
        if result.removed.contains(CatSettings.shared.customSkin) {
            CatSettings.shared.customSkin = ""
        }
        if !result.failed.isEmpty {
            let failedAlert = NSAlert()
            failedAlert.alertStyle = .warning
            failedAlert.messageText = L("部分皮肤未能删除", "Some skins could not be deleted", "Не все скины удалось удалить")
            failedAlert.informativeText = L(
                "已删除 \(result.removed.count) 款，有 \(result.failed.count) 款文件无法删除。",
                "Deleted \(result.removed.count), failed \(result.failed.count).",
                "Удалено: \(result.removed.count), не удалось: \(result.failed.count).")
            runModalAlert(failedAlert)
        }
        wakeToActive(immediateRedraw: true)
        dressingRoom?.refresh()
        settingsWindow?.refresh()
        skinManagerWindow?.refresh()
        return !result.removed.isEmpty
    }

    @objc private func selectKeyboardTheme(_ sender: NSMenuItem) {
        guard let raw = sender.representedObject as? String,
              let theme = KeyboardTheme(rawValue: raw) else { return }
        CatSettings.shared.customKeyboard = ""
        CatSettings.shared.keyboardTheme = theme
        wakeToActive(immediateRedraw: true)
    }

    @objc private func selectCustomKeyboard(_ sender: NSMenuItem) {
        guard let id = sender.representedObject as? String else { return }
        CatSettings.shared.customKeyboard = id
        wakeToActive(immediateRedraw: true)
    }

    @objc private func openKeyboardPlaza() {
        if let url = URL(string: Self.keyboardPlazaURLString) {
            NSWorkspace.shared.open(url)
        }
    }

    @objc private func openKeyboardsFolder() {
        let dir = KeyboardSkinLibrary.directory
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        NSWorkspace.shared.open(dir)
    }

    @objc private func promptImportKeyboardSkin() {
        let panel = NSOpenPanel()
        panel.title = L("选择键盘皮肤文件 (.kurokb / .json)", "Choose Keyboard Skin (.kurokb / .json)", "Выберите скин клавиатуры (.kurokb / .json)")
        panel.canChooseFiles = true
        panel.canChooseDirectories = false
        panel.allowsMultipleSelection = false
        panel.allowedFileTypes = ["kurokb", "json"]
        let resp = runWithOverlayYielding {
            panel.level = NSWindow.Level(rawValue: max(
                Int(CGWindowLevelForKey(.screenSaverWindow)),
                Int(CGWindowLevelForKey(.popUpMenuWindow)) + 2
            ))
            NSApp.activate(ignoringOtherApps: true)
            return panel.runModal()
        }
        if resp == .OK, let url = panel.url {
            importKeyboardSkin(from: url)
        }
    }

    private func importKeyboardSkin(from url: URL) {
        do {
            let id = try KeyboardSkinLibrary.shared.importFile(url)
            CatSettings.shared.customKeyboard = id
            let kb = KeyboardSkinLibrary.shared.skin(id: id)
            let kbName = kb?.name ?? L("新键盘", "new keyboard", "новая клавиатура")
            var message = L("已换上键盘皮肤「\(kbName)」", "Now using keyboard skin “\(kbName)”", "Установлен скин клавиатуры «\(kbName)»")
            if let author = kb?.author, !author.isEmpty { message += L("（作者：\(author)）", " (by \(author))", " (автор: \(author))") }
            dressingRoom?.setStatus("✓ " + message, kind: 1)
            wakeToActive(immediateRedraw: true)
            settingsWindow?.refresh()
        } catch {
            let alert = NSAlert()
            alert.alertStyle = .warning
            alert.messageText = L("无法导入这个键盘皮肤", "Failed to Import Keyboard Skin", "Не удалось импортировать скин клавиатуры")
            alert.informativeText = L("「\(url.lastPathComponent)」：\(error.localizedDescription)", "“\(url.lastPathComponent)”: \(error.localizedDescription)", "«\(url.lastPathComponent)»: \(error.localizedDescription)")
            alert.addButton(withTitle: L("知道了", "OK", "Понятно"))
            runModalAlert(alert)
        }
    }

    @objc private func deleteCustomKeyboard(_ sender: NSMenuItem) {
        guard let id = sender.representedObject as? String, let kb = KeyboardSkinLibrary.shared.skin(id: id) else { return }
        let alert = NSAlert()
        alert.messageText = L("删除键盘皮肤「\(kb.name)」？", "Delete keyboard skin “\(kb.name)”?", "Удалить скин клавиатуры «\(kb.name)»?")
        alert.informativeText = L("会从键盘皮肤文件夹里删除这个文件，删除后需要重新导入。", "The file will be removed from your keyboard skins folder. You'll need to import it again to use it.", "Файл будет удалён из папки скинов клавиатуры. Чтобы снова его использовать, придётся импортировать заново.")
        alert.addButton(withTitle: L("删除", "Delete", "Удалить"))
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
        guard runModalAlert(alert) == .alertFirstButtonReturn else { return }
        if !KeyboardSkinLibrary.shared.remove(id: id) {
            let failed = NSAlert()
            let path = KeyboardSkinLibrary.directory.appendingPathComponent("\(id).kurokb").path
            failed.messageText = L("删除失败", "Delete Failed", "Не удалось удалить")
            failed.informativeText = L("无法删除 \(path)", "Couldn't delete \(path)", "Не удалось удалить \(path)")
            runModalAlert(failed)
            return
        }
        if CatSettings.shared.customKeyboard == id { CatSettings.shared.customKeyboard = "" }
        wakeToActive(immediateRedraw: true)
        settingsWindow?.refresh()
    }

    @objc private func selectEyeTheme(_ sender: NSMenuItem) {
        guard let raw = sender.representedObject as? String,
              let theme = EyeColorTheme(rawValue: raw) else { return }
        CatSettings.shared.overrideSkinIris = true
        CatSettings.shared.eyeTheme = theme
        dressingRoom?.refresh()
        settingsWindow?.refresh()
        wakeToActive(immediateRedraw: true)
    }

    @objc private func resetPosition() {
        overlayWindow.resetPosition()
    }

    @objc private func runDemoBurst() {
        let keys: [PhysicalKey] = [.w, .a, .s, .d, .f, .j, .o, .e, .space, .leftShift]
        wakeToActive()
        for (idx, k) in keys.enumerated() {
            DispatchQueue.main.asyncAfter(deadline: .now() + Double(idx) * 0.13) { [weak self] in
                guard let self else { return }
                let now = CACurrentMediaTime()
                self.lastDemoKeyTime = now
                self.overlayWindow.catView.physics.triggerKeyDown(k, at: now)
                self.wakeToActive()
            }
        }
    }

    @objc private func testHourlyToast() {
        let cal = Calendar.current
        let now = Date()
        let hour = cal.component(.hour, from: now)
        showHourlyToast(hour: hour)
    }

    @objc private func relaunchApp() {
        let bundleURL = Bundle.main.bundleURL
        let config = NSWorkspace.OpenConfiguration()
        config.createsNewApplicationInstance = true
        NSWorkspace.shared.openApplication(at: bundleURL, configuration: config) { _, _ in
            DispatchQueue.main.async {
                NSApp.terminate(nil)
            }
        }
    }

    @objc private func quitApp() {
        NSApp.terminate(nil)
    }

    // MARK: - Auto Update Checker & In-App Self-Updater
    //
    // Trust model (same as shared/UpdateVerify.hpp on Windows/Linux):
    // * The GitHub Release of chanke17/KuroCat is the only source of truth. The REST API reports a
    //   SHA-256 digest ("digest": "sha256:<hex>") for every release asset.
    // * The zip may be fetched from GitHub or from the WorkBuddy mirror (faster in mainland China),
    //   but it is only installed when its SHA-256 matches GitHub's digest AND the extracted app passes
    //   code-signature validation (and, for a signed build, matches this app's designated requirement).
    // * Download locations are rebuilt from constants + the validated tag; URLs inside JSON are ignored.
    // * If GitHub is unreachable, the mirror may still announce a new version, but then the app only
    //   opens the download page. It never asks for an administrator password.

    private static let updatePageURLString = "https://github.com/chanke17/KuroCat/releases/latest"
    private static let updateMirrorPageURLString = "https://kurocat-download.app.workbuddy.host/?sharecode=JVAABIVZ7L"
    private static let updateMirrorVersionJSONURLString = "https://kurocat-download.app.workbuddy.host/version.json?sharecode=JVAABIVZ7L"
    private static let githubLatestReleaseAPIURLString = "https://api.github.com/repos/chanke17/KuroCat/releases/latest"
    private static let macAssetName = "KuroCat-macOS-universal.zip"
    private static let maxUpdateDownloadBytes = 256 * 1024 * 1024


    @objc private func manualCheckForUpdates() {
        checkForUpdates(manual: true)
    }

    @objc private func openChangelog() {
        showChangelog()
    }

    private func showChangelog() {
        CatSettings.shared.lastSeenChangelogVersion = currentAppVersion
        let title = L("KuroCat v\(currentAppVersion) 更新日志", "What's New in KuroCat v\(currentAppVersion)", "Что нового в KuroCat v\(currentAppVersion)")
        let message = L(
            "• 专属音乐软件耳机识别：不再被小猫呼噜声、键盘声或系统提示音误触发戴耳机；macOS / Windows / Linux 改为仅在网易云、Apple Music、QQ 音乐、Spotify、汽水音乐等专用音乐播放器实际播放时戴上耳机。\n\n• 键盘音效升级 + 新增「麻将音」：红/茶/青轴改用腔体共振合成并大幅减少吵闹与沙沙白噪感，拉开红轴沉稳与茶轴木质段落差异，设置 → 互动新增「麻将音（厚润 · 咯哒）」。\n\n• 稳定性与显示修复：修复熟睡开跑马灯切皮肤跳过换肤动画、呼噜音量为 0 仍占声卡、音频引擎空闲定时释放失效、音乐通知缓存跨重启残留等细节问题。",
            "• Dedicated Music-Player Headphone Detection: KuroCat's own purr, key sounds, and notification dings no longer trigger headphones; macOS, Windows, and Linux now only equip headphones when a dedicated music player (Apple Music, Spotify, NetEase Cloud Music, QQ Music, etc.) is actively playing.\n\n• Refined Switch Sounds + New \"Mahjong\" Profile: Rebuilt Linear / Tactile / Clicky synthesis with damped cavity resonance and no harsh broadband hiss, distinctly separating Linear thock from woody Tactile, plus a new \"Mahjong (Marbly Thock)\" switch option.\n\n• Reliability & Rendering Fixes: Fixed skin-swap animation skipped under sleep+marquee, zero-volume purr holding the audio device, stale AVAudioEngine stop timers, and music state cache persistence across player restarts.",
            "• Определение музыкальных плееров: собственное мурлыканье, звук клавиш и системные уведомления больше не включают наушники — они надеваются только при воспроизведении в музыкальных плеерах (Apple Music, Spotify, NetEase, QQ Music и др.).\n\n• Улучшенный звук клавиш + «Маджонг»: переработан синтез красных, коричневых и синих свитчей (меньше белого шума и чётче различия) и добавлен профиль «Маджонг (гулкий клик)».\n\n• Исправления: анимация смены скина во сне, корректное освобождение аудиоустройства и сброс состояния плеера при перезапуске."
        )
        presentNonModalUpdatePrompt(
            title: title,
            message: message,
            primaryTitle: L("打开设置", "Open Settings", "Открыть настройки"),
            cancelTitle: L("知道了", "Got It", "Понятно"),
            onPrimary: { [weak self] in self?.openSettingsWindow() },
            onCancel: {}
        )
    }

    @objc private func openUpdateDownload() {
        performInAppUpdate()
    }

    private struct UpdateInfo {
        let tag: String
        let pageURL: URL?
        /// Lowercase hex SHA-256 published by GitHub for `macAssetName`; nil = notify only.
        var sha256: String? = nil
        var githubAssetURL: URL? = nil
        var mirrorAssetURL: URL? = nil
        /// Display-only release notes from the mirror's version.json.
        var notesZh: String? = nil
        var notesEn: String? = nil
        var notes: String? = nil
    }

    private func extractNotes(from json: [String: Any], keys: [String]) -> String? {
        for key in keys {
            guard let rawVal = json[key] else { continue }
            var text = ""
            if let s = rawVal as? String {
                text = s
            } else if let arr = rawVal as? [Any] {
                let items = arr.compactMap { ($0 as? String)?.trimmingCharacters(in: .whitespacesAndNewlines) }
                    .filter { !$0.isEmpty }
                if !items.isEmpty {
                    text = items.map { item in
                        if item.hasPrefix("•") || item.hasPrefix("-") || item.hasPrefix("*") {
                            return item
                        }
                        return "• " + item
                    }.joined(separator: "\n")
                }
            }
            let normalized = text
                .replacingOccurrences(of: "\r\n", with: "\n")
                .replacingOccurrences(of: "\r", with: "\n")
                .trimmingCharacters(in: .whitespacesAndNewlines)
            if !normalized.isEmpty {
                return normalized
            }
        }
        return nil
    }

    private func clampReleaseNotes(_ raw: String) -> String? {
        let normalized = raw
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")
            .trimmingCharacters(in: .whitespacesAndNewlines)
        guard !normalized.isEmpty else { return nil }

        let maxLines = 16
        let maxChars = 1200
        var lines = normalized.components(separatedBy: "\n")
        var truncated = false
        if lines.count > maxLines {
            lines = Array(lines.prefix(maxLines))
            truncated = true
        }
        var joined = lines.joined(separator: "\n")
        if joined.count > maxChars {
            joined = String(joined.prefix(maxChars)).trimmingCharacters(in: .whitespacesAndNewlines)
            truncated = true
        }
        return truncated ? (joined + "…") : joined
    }

    private func resolvedReleaseNotes(from info: UpdateInfo) -> String? {
        // No Russian notes are published; Russian falls back to the English notes.
        let picked = CatSettings.shared.appLanguage == .zh
            ? (info.notesZh ?? info.notes ?? info.notesEn)
            : (info.notesEn ?? info.notes ?? info.notesZh)
        guard let picked else { return nil }
        return clampReleaseNotes(picked)
    }

    /// "v1.5.4" / "1.5.4" — digits and dots only, so it is safe to splice into a URL path.
    private static func isSafeVersionTag(_ tag: String) -> Bool {
        guard tag.count <= 24 else { return false }
        return tag.range(of: #"^[vV]?[0-9]+(\.[0-9]+){1,3}$"#, options: .regularExpression) != nil
    }

    private static func isLowerHex64(_ s: String) -> Bool {
        s.range(of: #"^[0-9a-f]{64}$"#, options: .regularExpression) != nil
    }

    private func parseGitHubRelease(from data: Data) -> UpdateInfo? {
        guard let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let tag = json["tag_name"] as? String, Self.isSafeVersionTag(tag) else { return nil }
        let pageURL = URL(string: "https://github.com/chanke17/KuroCat/releases/tag/\(tag)")
        var sha: String?
        if let assets = json["assets"] as? [[String: Any]],
           let asset = assets.first(where: { ($0["name"] as? String) == Self.macAssetName }),
           let digest = (asset["digest"] as? String)?.lowercased(), digest.hasPrefix("sha256:") {
            let hex = String(digest.dropFirst("sha256:".count))
            if Self.isLowerHex64(hex) { sha = hex }
        }
        guard let sha else { return UpdateInfo(tag: tag, pageURL: pageURL) }
        return UpdateInfo(
            tag: tag,
            pageURL: pageURL,
            sha256: sha,
            githubAssetURL: URL(string: "https://github.com/chanke17/KuroCat/releases/download/\(tag)/\(Self.macAssetName)"),
            mirrorAssetURL: URL(string: "https://kurocat-download.app.workbuddy.host/downloads/\(Self.macAssetName)?sharecode=JVAABIVZ7L")
        )
    }

    /// Mirror version.json / HTML page: version only, never a download location or checksum.
    private func parseMirrorVersion(from data: Data) -> UpdateInfo? {
        var tag: String?
        var notesZh: String?, notesEn: String?, notes: String?
        if let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
            tag = json["tag_name"] as? String
            notesZh = extractNotes(from: json, keys: ["changelog_zh", "notes_zh"])
            notesEn = extractNotes(from: json, keys: ["changelog_en", "notes_en"])
            notes = extractNotes(from: json, keys: ["changelog", "notes", "release_notes", "body"])
        } else if let html = String(data: data, encoding: .utf8) {
            let patterns = [
                #"v(\d+\.\d+\.\d+)\s*已发布"#,
                #"版本\s*v(\d+\.\d+\.\d+)"#
            ]
            for pattern in patterns {
                if let regex = try? NSRegularExpression(pattern: pattern),
                   let match = regex.firstMatch(in: html, range: NSRange(html.startIndex..., in: html)),
                   let r = Range(match.range(at: 1), in: html) {
                    tag = "v" + String(html[r])
                    break
                }
            }
        }
        guard let tag, Self.isSafeVersionTag(tag) else { return nil }
        return UpdateInfo(tag: tag, pageURL: URL(string: Self.updateMirrorPageURLString),
                          notesZh: notesZh, notesEn: notesEn, notes: notes)
    }

    private func fetchUpdateEndpoint(_ urlString: String, githubJSON: Bool = false, parse: @escaping (Data) -> UpdateInfo?, completion: @escaping (UpdateInfo?) -> Void) {
        guard let url = URL(string: urlString) else {
            completion(nil)
            return
        }
        var req = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 10)
        req.setValue("KuroCat/\(currentAppVersion)", forHTTPHeaderField: "User-Agent")
        if githubJSON { req.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept") }

        URLSession.shared.dataTask(with: req) { data, response, error in
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            guard error == nil, (200..<300).contains(status), let data else {
                completion(nil)
                return
            }
            completion(parse(data))
        }.resume()
    }

    private func checkForUpdates(manual: Bool) {
        if isCheckingUpdates {
            if manual { pendingManualUpdateCheck = true }
            return
        }
        isCheckingUpdates = true
        pendingManualUpdateCheck = manual

        func finish(_ info: UpdateInfo?) {
            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                let effectiveManual = manual || self.pendingManualUpdateCheck
                self.isCheckingUpdates = false
                self.pendingManualUpdateCheck = false
                if let info {
                    self.handleUpdateResult(info, manual: effectiveManual)
                } else if effectiveManual {
                    self.showInfoAlert(
                        title: L("检查更新失败", "Unable to Check for Updates", "Не удалось проверить обновления"),
                        message: L("无法连接到更新服务器，请稍后重试或检查网络连接。", "Could not reach the update server. Please check your network connection and try again later.", "Не удалось связаться с сервером обновлений. Проверьте подключение к сети и попробуйте позже."))
                }
            }
        }

        // 1) GitHub Releases (version + checksum). 2) Mirror version.json, then mirror page (notify only).
        // The mirror's version.json is always read too, but only for display-only release notes.
        fetchUpdateEndpoint(Self.githubLatestReleaseAPIURLString, githubJSON: true, parse: parseGitHubRelease) { [weak self] github in
            guard let self else { return }
            self.fetchUpdateEndpoint(Self.updateMirrorVersionJSONURLString, parse: self.parseMirrorVersion) { [weak self] mirror in
                guard let self else { return }
                if var github {
                    // Notes in the mirror may describe a different release than GitHub's latest.
                    if let mirror, mirror.tag == github.tag {
                        github.notesZh = mirror.notesZh
                        github.notesEn = mirror.notesEn
                        github.notes = mirror.notes
                    }
                    finish(github)
                    return
                }
                if let mirror {
                    finish(mirror)
                    return
                }
                self.fetchUpdateEndpoint(Self.updateMirrorPageURLString, parse: self.parseMirrorVersion) { page in
                    finish(page)
                }
            }
        }
    }

    private func presentNonModalUpdatePrompt(
        title: String,
        message: String,
        primaryTitle: String,
        secondaryTitle: String? = nil,
        cancelTitle: String,
        onPrimary: @escaping () -> Void,
        onSecondary: (() -> Void)? = nil,
        onCancel: @escaping () -> Void
    ) {
        let ctrl = updatePromptController ?? UpdatePromptWindowController()
        if updatePromptController == nil {
            releaseOnClose(ctrl.window) { [weak self, weak ctrl] in
                if let ctrl, self?.updatePromptController === ctrl {
                    self?.updatePromptController = nil
                }
            }
        }
        updatePromptController = ctrl
        ctrl.configure(
            title: title,
            message: message,
            primaryTitle: primaryTitle,
            secondaryTitle: secondaryTitle,
            cancelTitle: cancelTitle,
            onPrimary: onPrimary,
            onSecondary: onSecondary,
            onCancel: onCancel
        )
        ctrl.present()
    }

    private func rememberAvailableUpdate(_ info: UpdateInfo) {
        availableUpdateVersion = info.tag
        availableUpdateURL = info.pageURL
        availableAssetSHA256 = info.sha256
        availableAssetGitHubURL = info.githubAssetURL
        availableAssetMirrorURL = info.mirrorAssetURL
    }

    private func handleUpdateResult(_ info: UpdateInfo, manual: Bool) {
        let notes = resolvedReleaseNotes(from: info)
        if isVersion(info.tag, newerThan: currentAppVersion),
           let local = newestDownloadedCopy(), !isVersion(info.tag, newerThan: local.version) {
            rememberAvailableUpdate(info)
            availableUpdateNotes = notes
            if !manual && CatSettings.shared.suppressAutoUpdatePrompt { return }
            let notesBlock = notes.map { L("\n\n更新内容：\n\($0)", "\n\nWhat's New:\n\($0)", "\n\nЧто нового:\n\($0)") } ?? ""
            // Present non-modally above the overlay window so right-click menus and quitting remain responsive.
            presentNonModalUpdatePrompt(
                title: L("你已经下载了新版本 v\(local.version)", "New version v\(local.version) is already downloaded", "Версия v\(local.version) уже загружена"),
                message: L("但现在运行的还是旧版 v\(currentAppVersion)：\n\(Bundle.main.bundlePath)\n\n新版本位置：\n\(local.url.path)\(notesBlock)\n\n点击「切换到新版本」会关闭旧版并打开新版。点击「暂不更新」后续将不再自动弹窗提醒。",
                    "You are still running v\(currentAppVersion):\n\(Bundle.main.bundlePath)\n\nNew version location:\n\(local.url.path)\(notesBlock)\n\nClick \"Switch to New Version\" to close this copy and open the new one. Click \"Later\" to stop automatic prompts.",
                    "Но сейчас запущена старая v\(currentAppVersion):\n\(Bundle.main.bundlePath)\n\nНовая версия находится здесь:\n\(local.url.path)\(notesBlock)\n\nНажмите «Перейти на новую версию», чтобы закрыть эту копию и открыть новую. Нажмите «Не сейчас», чтобы больше не показывать автоматические напоминания."),
                primaryTitle: L("切换到新版本", "Switch to New Version", "Перейти на новую версию"),
                cancelTitle: L("暂不更新", "Later", "Не сейчас"),
                onPrimary: { [weak self] in
                    CatSettings.shared.suppressAutoUpdatePrompt = false
                    self?.switchToDownloadedCopy(local.url)
                },
                onCancel: {
                    CatSettings.shared.suppressAutoUpdatePrompt = true
                }
            )
            return
        }
        if isVersion(info.tag, newerThan: currentAppVersion) {
            rememberAvailableUpdate(info)
            availableUpdateNotes = notes
            if !manual && CatSettings.shared.suppressAutoUpdatePrompt { return }
            promptUpdateAvailable(latestTag: info.tag, releaseNotes: notes)
        } else if manual {
            showInfoAlert(
                title: L("已是最新版本", "You Are Up to Date", "У вас последняя версия"),
                message: L("当前版本 v\(currentAppVersion) 已是最新版本。", "Current version v\(currentAppVersion) is already the latest version.", "v\(currentAppVersion) — это последняя версия.")
            )
        }
    }

    private func isVersion(_ lhs: String, newerThan rhs: String) -> Bool {
        func parse(_ v: String) -> [Int] {
            let trimmed = v.trimmingCharacters(in: CharacterSet(charactersIn: "vV "))
            return trimmed.split(separator: ".").map { Int($0.prefix(while: { $0.isNumber })) ?? 0 }
        }
        let a = parse(lhs)
        let b = parse(rhs)
        let count = max(a.count, b.count)
        for i in 0..<count {
            let va = i < a.count ? a[i] : 0
            let vb = i < b.count ? b[i] : 0
            if va != vb { return va > vb }
        }
        return false
    }

    private func promptUpdateAvailable(latestTag: String, releaseNotes: String?) {
        let notesBlock = releaseNotes.flatMap { n -> String? in
            let trimmed = n.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !trimmed.isEmpty else { return nil }
            return L("\n\n更新内容：\n\(trimmed)", "\n\nWhat's New:\n\(trimmed)", "\n\nЧто нового:\n\(trimmed)")
        } ?? ""
        var message = L("当前版本：v\(currentAppVersion)\n最新版本：\(latestTag)\n当前运行位置：\(Bundle.main.bundlePath)\(notesBlock)\n\n点击「立即更新」将在后台自动下载安装包并重启应用。\n点击「暂不更新」后续将不再自动弹窗提醒（随时可在菜单栏点击「检查更新」）。",
                "Current version: v\(currentAppVersion)\nLatest version: \(latestTag)\nLocation: \(Bundle.main.bundlePath)\(notesBlock)\n\nClick \"Update Now\" to download and restart automatically.\nClick \"Later\" to stop automatic prompts (you can still check manually from the menu).",
                "Текущая версия: v\(currentAppVersion)\nНовая версия: \(latestTag)\nЗапущено из: \(Bundle.main.bundlePath)\(notesBlock)\n\nНажмите «Обновить сейчас», чтобы скачать обновление и автоматически перезапустить приложение.\nНажмите «Не сейчас», чтобы больше не показывать автоматические напоминания (проверить вручную можно из меню).")
        if availableAssetSHA256 == nil {
            message += L("\n\n暂时无法连接 GitHub 校验更新包，不能自动安装；点击「立即更新」将打开下载页。",
                "\n\nAutomatic install is unavailable right now because the update could not be verified against GitHub. \"Update Now\" will open the download page instead.",
                "\n\nСейчас не удаётся проверить обновление через GitHub, поэтому автоматическая установка недоступна. «Обновить сейчас» откроет страницу загрузки.")
        }
        presentNonModalUpdatePrompt(
            title: L("发现 KuroCat 新版本 \(latestTag)", "New KuroCat \(latestTag) Available", "Доступна новая версия KuroCat \(latestTag)"),
            message: message,
            primaryTitle: L("立即更新", "Update Now", "Обновить сейчас"),
            secondaryTitle: L("打开下载页", "Download Page", "Страница загрузки"),
            cancelTitle: L("暂不更新", "Later", "Не сейчас"),
            onPrimary: { [weak self] in
                CatSettings.shared.suppressAutoUpdatePrompt = false
                self?.performInAppUpdate()
            },
            onSecondary: { [weak self] in
                self?.openUpdatePage()
            },
            onCancel: {
                CatSettings.shared.suppressAutoUpdatePrompt = true
            }
        )
    }

    private func openUpdatePage() {
        let fallback = URL(string: Self.updatePageURLString)!
        NSWorkspace.shared.open(availableUpdateURL ?? fallback)
    }

    private func performInAppUpdate() {
        guard !isUpdating else { return }
        guard let expectedSHA = availableAssetSHA256, Self.isLowerHex64(expectedSHA),
              let githubURL = availableAssetGitHubURL else {
            // No GitHub-published checksum for this release: never install unverified bytes.
            openUpdatePage()
            return
        }
        let currentAppURL = Bundle.main.bundleURL
        guard FileManager.default.isWritableFile(atPath: currentAppURL.deletingLastPathComponent().path) else {
            // No admin-password escalation: let the user replace the app themselves.
            let folder = currentAppURL.deletingLastPathComponent().path
            handleUpdateDownloadFailure(message: L(
                "没有权限写入应用所在的文件夹：\n\(folder)\n\n是否打开下载页手动下载并替换？",
                "KuroCat can't write to the folder it's installed in:\n\(folder)\n\nOpen the download page to download and replace it manually?",
                "У KuroCat нет прав на запись в папку, где он установлен:\n\(folder)\n\nОткрыть страницу загрузки, чтобы скачать и заменить приложение вручную?"))
            return
        }
        isUpdating = true

        let fm = FileManager.default
        let workDir = fm.temporaryDirectory.appendingPathComponent("KuroCatUpdate-\(UUID().uuidString)")
        let zipURL = workDir.appendingPathComponent(Self.macAssetName)
        let extractDir = workDir.appendingPathComponent("extracted")
        let sources = [githubURL, availableAssetMirrorURL].compactMap { $0 }

        func fail() {
            try? fm.removeItem(at: workDir)
            DispatchQueue.main.async {
                self.isUpdating = false
                self.handleUpdateDownloadFailure()
            }
        }

        // Try GitHub first, then the mirror; accept whichever download matches GitHub's SHA-256.
        func attempt(_ index: Int) {
            guard index < sources.count else { fail(); return }
            var req = URLRequest(url: sources[index], cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 60)
            req.setValue("KuroCat/\(currentAppVersion)", forHTTPHeaderField: "User-Agent")
            URLSession.shared.downloadTask(with: req) { tempURL, response, error in
                let httpStatus = (response as? HTTPURLResponse)?.statusCode ?? 0
                guard error == nil, let tempURL, httpStatus == 200 else { attempt(index + 1); return }
                do {
                    try? fm.removeItem(at: workDir)
                    try fm.createDirectory(at: extractDir, withIntermediateDirectories: true)
                    try fm.moveItem(at: tempURL, to: zipURL)
                    let data = try Data(contentsOf: zipURL, options: .mappedIfSafe)
                    guard data.count > 50_000, data.count <= Self.maxUpdateDownloadBytes else {
                        throw NSError(domain: "KuroCatUpdate", code: 1)
                    }
                    let actual = SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
                    guard actual == expectedSHA else {
                        NSLog("[KuroCat] Update from %@ rejected: SHA-256 mismatch", sources[index].host ?? "?")
                        attempt(index + 1)
                        return
                    }
                } catch {
                    attempt(index + 1)
                    return
                }
                // Verified bytes from here on.
                do {
                    let unzip = Process()
                    unzip.executableURL = URL(fileURLWithPath: "/usr/bin/ditto")
                    unzip.arguments = ["-x", "-k", zipURL.path, extractDir.path]
                    try unzip.run()
                    unzip.waitUntilExit()
                    guard unzip.terminationStatus == 0 else {
                        throw NSError(domain: "KuroCatUpdate", code: 2)
                    }

                    let newAppURL = extractDir.appendingPathComponent("KuroCat.app")
                    guard fm.fileExists(atPath: newAppURL.appendingPathComponent("Contents/MacOS/KuroCat").path) else {
                        throw NSError(domain: "KuroCatUpdate", code: 3)
                    }
                    guard Self.verifyCodeSignature(of: newAppURL) else {
                        NSLog("[KuroCat] Update rejected: code signature check failed")
                        throw NSError(domain: "KuroCatUpdate", code: 4)
                    }

                    DispatchQueue.main.async {
                        self.installDownloadedApp(newAppURL: newAppURL, currentAppURL: currentAppURL, workDir: workDir)
                    }
                } catch {
                    fail()
                }
            }.resume()
        }
        attempt(0)
    }

    private enum SelfRequirement {
        case adHoc            // local dev build: no stable identity to compare against
        case pinned(SecRequirement)
        case unavailable      // signed, but the requirement could not be read: fail closed
    }

    private static func runningAppRequirement() -> SelfRequirement {
        var code: SecCode?
        guard SecCodeCopySelf([], &code) == errSecSuccess, let code else { return .unavailable }
        var staticSelf: SecStaticCode?
        guard SecCodeCopyStaticCode(code, [], &staticSelf) == errSecSuccess, let staticSelf else { return .unavailable }
        var infoRef: CFDictionary?
        guard SecCodeCopySigningInformation(staticSelf, SecCSFlags(rawValue: kSecCSSigningInformation), &infoRef) == errSecSuccess,
              let info = infoRef as? [String: Any] else { return .unavailable }
        let flags = (info[kSecCodeInfoFlags as String] as? NSNumber)?.uint32Value ?? 0
        if flags & SecCodeSignatureFlags.adhoc.rawValue != 0 || info[kSecCodeInfoCertificates as String] == nil {
            return .adHoc
        }
        var req: SecRequirement?
        guard SecCodeCopyDesignatedRequirement(staticSelf, [], &req) == errSecSuccess, let req else { return .unavailable }
        return .pinned(req)
    }

    /// The extracted bundle must have a valid, intact signature. When this app is signed with a real
    /// identity (CI releases use a stable certificate), the new app must also satisfy this app's
    /// designated requirement, i.e. be signed by the same identity.
    private static func verifyCodeSignature(of appURL: URL) -> Bool {
        var staticCode: SecStaticCode?
        guard SecStaticCodeCreateWithPath(appURL as CFURL, [], &staticCode) == errSecSuccess, let staticCode else { return false }
        let flags = SecCSFlags(rawValue: kSecCSCheckAllArchitectures | kSecCSStrictValidate | kSecCSCheckNestedCode)
        switch runningAppRequirement() {
        case .adHoc:
            return SecStaticCodeCheckValidity(staticCode, flags, nil) == errSecSuccess
        case .pinned(let req):
            return SecStaticCodeCheckValidity(staticCode, flags, req) == errSecSuccess
        case .unavailable:
            return false
        }
    }

    private func installDownloadedApp(newAppURL: URL, currentAppURL: URL, workDir: URL) {
        func shQuote(_ s: String) -> String {
            "'" + s.replacingOccurrences(of: "'", with: "'\\''") + "'"
        }
        let pid = ProcessInfo.processInfo.processIdentifier
        let dst = shQuote(currentAppURL.path)
        let src = shQuote(newAppURL.path)
        let tmp = shQuote(workDir.path)

        let script = """
        while kill -0 \(pid) 2>/dev/null; do sleep 0.2; done
        rm -rf \(dst).bak
        if mv \(dst) \(dst).bak && cp -R \(src) \(dst); then
            rm -rf \(dst).bak
            open -n \(dst)
        else
            mv \(dst).bak \(dst) 2>/dev/null
            open -n \(dst) 2>/dev/null
        fi
        rm -rf \(tmp)
        """
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/bin/sh")
        proc.arguments = ["-c", script]
        do {
            InputEngine.shared.flushStats()
            try proc.run()
            NSApp.terminate(nil)
        } catch {
            try? FileManager.default.removeItem(at: workDir)
            isUpdating = false
            handleUpdateDownloadFailure()
        }
    }

    private func handleUpdateDownloadFailure(message: String? = nil) {
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = L("自动更新失败", "Automatic Update Failed", "Не удалось обновить автоматически")
        alert.informativeText = message ?? L(
            "下载、校验或替换安装包时出错，是否打开下载页手动下载？",
            "Something went wrong while downloading, verifying or replacing the app. Open the download page to update manually?",
            "Не удалось скачать, проверить или заменить приложение. Открыть страницу загрузки, чтобы обновить вручную?")
        alert.addButton(withTitle: L("打开下载页", "Open Download Page", "Открыть страницу загрузки"))
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
        if runModalAlert(alert) == .alertFirstButtonReturn {
            openUpdatePage()
        }
    }

    private func showInfoAlert(title: String, message: String) {
        let alert = NSAlert()
        alert.alertStyle = .informational
        alert.messageText = title
        alert.informativeText = message
        alert.addButton(withTitle: L("好", "OK", "ОК"))
        runModalAlert(alert)
    }

    // MARK: - Crisp Vector Menu Bar Cat Silhouette Icon

    private func makeMenuBarCatIcon() -> NSImage {
        let size = NSSize(width: 18, height: 18)
        let img = NSImage(size: size, flipped: true) { _ in
            guard let ctx = NSGraphicsContext.current?.cgContext else { return false }
            ctx.setFillColor(NSColor.black.cgColor)

            // Cute cat head silhouette with ears
            let path = CGMutablePath()
            path.move(to: CGPoint(x: 3.0, y: 8.5))
            path.addLine(to: CGPoint(x: 3.5, y: 2.5))
            path.addLine(to: CGPoint(x: 7.2, y: 6.0))
            path.addQuadCurve(to: CGPoint(x: 10.8, y: 6.0), control: CGPoint(x: 9.0, y: 5.5))
            path.addLine(to: CGPoint(x: 14.5, y: 2.5))
            path.addLine(to: CGPoint(x: 15.0, y: 8.5))
            path.addCurve(to: CGPoint(x: 9.0, y: 15.5), control1: CGPoint(x: 16.0, y: 12.8), control2: CGPoint(x: 13.0, y: 15.5))
            path.addCurve(to: CGPoint(x: 3.0, y: 8.5), control1: CGPoint(x: 5.0, y: 15.5), control2: CGPoint(x: 2.0, y: 12.8))
            path.closeSubpath()

            // Punch out cute cat eyes
            path.addEllipse(in: CGRect(x: 5.4, y: 8.8, width: 2.4, height: 2.2))
            path.addEllipse(in: CGRect(x: 10.2, y: 8.8, width: 2.4, height: 2.2))

            ctx.addPath(path)
            ctx.fillPath(using: .evenOdd)
            return true
        }
        img.isTemplate = true
        return img
    }

    // MARK: - Hourly Announcement

    private func startHourlyAnnouncement() {
        let calendar = Calendar.current
        let now = Date()
        let components = calendar.dateComponents([.second], from: now)
        let secondsUntilNextMinute = Double(60 - (components.second ?? 0))
        DispatchQueue.main.asyncAfter(deadline: .now() + secondsUntilNextMinute) { [weak self] in
            guard let self else { return }
            self.checkAndAnnounceHourly()
            self.minuteTimer = Timer.scheduledTimer(withTimeInterval: 60, repeats: true) { [weak self] _ in
                self?.checkAndAnnounceHourly()
            }
            RunLoop.main.add(self.minuteTimer!, forMode: .common)
        }
    }

    private func checkAndAnnounceHourly() {
        guard CatSettings.shared.hourlyAnnouncement else { return }
        let cal = Calendar.current
        let now = Date()
        let hour = cal.component(.hour, from: now)
        let minute = cal.component(.minute, from: now)
        let second = cal.component(.second, from: now)
        if minute == 0 && second < 5 && hour != lastAnnouncedHour {
            lastAnnouncedHour = hour
            showHourlyToast(hour: hour)
        }
    }

    private func showHourlyToast(hour: Int) {
        let period: String
        let displayHour: Int
        if hour == 0 {
            period = "凌晨"; displayHour = 12
        } else if hour < 6 {
            period = "凌晨"; displayHour = hour
        } else if hour == 12 {
            period = "中午"; displayHour = 12
        } else if hour < 12 {
            period = "上午"; displayHour = hour
        } else {
            period = hour < 18 ? "下午" : "晚上"
            displayHour = hour - 12
        }
        let text: String
        switch CatSettings.shared.appLanguage {
        case .zh: text = "🕐 \(period) \(displayHour) 点整"
        case .en: text = "🕐 \(displayHour) \(hour < 12 ? "AM" : "PM")"
        case .ru: text = String(format: "🕐 %02d:00", hour)
        }
        overlayWindow.catView.showToast(text: text)
        wakeToActive(immediateRedraw: true)
    }
}

/// Non-modal update prompt kept strictly above the overlay window so buttons stay clickable
/// and right-click context menus / quitting remain completely responsive.
private final class UpdatePromptWindowController: NSWindowController, NSWindowDelegate {
    private var primaryAction: (() -> Void)?
    private var secondaryAction: (() -> Void)?
    private var cancelAction: (() -> Void)?

    private final class FlippedContentView: NSView {
        override var isFlipped: Bool { true }
    }

    init() {
        let win = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 440, height: 220),
            styleMask: [.titled, .closable],
            backing: .buffered,
            defer: false
        )
        win.title = L("KuroCat 更新提醒", "KuroCat Update", "Обновление KuroCat")
        win.isReleasedWhenClosed = false
        super.init(window: win)
        win.delegate = self
        syncWindowLevel()
    }

    required init?(coder: NSCoder) {
        fatalError("init(coder:) has not been implemented")
    }

    func syncWindowLevel() {
        guard let window else { return }
        window.level = CatSettings.shared.fullScreenOverlay
            ? NSWindow.Level(rawValue: Int(CGWindowLevelForKey(.popUpMenuWindow)) + 2)
            : .modalPanel
        window.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
    }

    func configure(
        title: String,
        message: String,
        primaryTitle: String,
        secondaryTitle: String?,
        cancelTitle: String,
        onPrimary: @escaping () -> Void,
        onSecondary: (() -> Void)?,
        onCancel: @escaping () -> Void
    ) {
        primaryAction = onPrimary
        secondaryAction = onSecondary
        cancelAction = onCancel

        guard let window else { return }
        let width: CGFloat = 480
        let textX: CGFloat = 86
        let textW: CGFloat = width - textX - 22

        let content = FlippedContentView(frame: NSRect(x: 0, y: 0, width: width, height: 220))

        let iconView = NSImageView(frame: NSRect(x: 20, y: 20, width: 52, height: 52))
        iconView.image = NSApp.applicationIconImage
        iconView.imageScaling = .scaleProportionallyUpOrDown
        content.addSubview(iconView)

        let titleField = NSTextField(wrappingLabelWithString: title)
        titleField.font = .systemFont(ofSize: 14, weight: .bold)
        titleField.textColor = .labelColor
        let titleH = ceil(titleField.sizeThatFits(NSSize(width: textW, height: 200)).height)
        titleField.frame = NSRect(x: textX, y: 20, width: textW, height: titleH)
        content.addSubview(titleField)

        let msgField = NSTextField(wrappingLabelWithString: message)
        msgField.font = .systemFont(ofSize: 12.5)
        msgField.textColor = .labelColor
        msgField.isSelectable = true
        let scrollMaxH: CGFloat = 340
        let rawMsgH = ceil(msgField.sizeThatFits(NSSize(width: textW, height: 2400)).height)
        let msgH = min(rawMsgH, scrollMaxH)
        let msgY = 20 + titleH + 8
        if rawMsgH > scrollMaxH {
            let scrollView = NSScrollView(frame: NSRect(x: textX, y: msgY, width: textW, height: msgH))
            scrollView.hasVerticalScroller = true
            scrollView.hasHorizontalScroller = false
            scrollView.borderType = .noBorder
            scrollView.drawsBackground = false
            scrollView.autohidesScrollers = true

            let tvWidth = max(120, textW - 14)
            let tv = NSTextView(frame: NSRect(x: 0, y: 0, width: tvWidth, height: rawMsgH))
            tv.isEditable = false
            tv.isSelectable = true
            tv.drawsBackground = false
            tv.font = .systemFont(ofSize: 12.5)
            tv.textColor = .labelColor
            tv.textContainerInset = .zero
            tv.textContainer?.lineFragmentPadding = 0
            tv.textContainer?.widthTracksTextView = true
            tv.isVerticallyResizable = true
            tv.isHorizontallyResizable = false
            tv.autoresizingMask = [.width]
            tv.string = message
            tv.sizeToFit()
            scrollView.documentView = tv
            content.addSubview(scrollView)
        } else {
            msgField.frame = NSRect(x: textX, y: msgY, width: textW, height: msgH)
            content.addSubview(msgField)
        }

        let btnY = max(88, msgY + msgH + 18)
        var rightEdge = width - 20

        func addButton(title: String, keyEquivalent: String, action: Selector) {
            let btn = NSButton(title: title, target: self, action: action)
            btn.bezelStyle = .rounded
            btn.keyEquivalent = keyEquivalent
            btn.sizeToFit()
            let bw = max(90, ceil(btn.frame.width) + 18)
            rightEdge -= bw
            btn.frame = NSRect(x: rightEdge, y: btnY, width: bw, height: 28)
            content.addSubview(btn)
            rightEdge -= 8
        }

        addButton(title: primaryTitle, keyEquivalent: "\r", action: #selector(handlePrimary))
        if let secondaryTitle {
            addButton(title: secondaryTitle, keyEquivalent: "", action: #selector(handleSecondary))
        }
        addButton(title: cancelTitle, keyEquivalent: "\u{1b}", action: #selector(handleCancel))

        let totalH = btnY + 28 + 18
        content.frame = NSRect(x: 0, y: 0, width: width, height: totalH)
        window.contentView = content
        window.setContentSize(NSSize(width: width, height: totalH))
    }

    func present() {
        syncWindowLevel()
        window?.center()
        NSApp.activate(ignoringOtherApps: true)
        showWindow(nil)
        window?.makeKeyAndOrderFront(nil)
        window?.orderFrontRegardless()
    }

    private func clearActions() {
        primaryAction = nil
        secondaryAction = nil
        cancelAction = nil
    }

    func windowWillClose(_ notification: Notification) {
        clearActions()
    }

    @objc private func handlePrimary() {
        let action = primaryAction
        clearActions()
        window?.close()
        action?()
    }

    @objc private func handleSecondary() {
        let action = secondaryAction
        clearActions()
        window?.close()
        action?()
    }

    @objc private func handleCancel() {
        let action = cancelAction
        clearActions()
        window?.close()
        action?()
    }
}
