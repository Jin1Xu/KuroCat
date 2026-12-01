// MusicPlayers.hpp — Trusted music player identity matching (Windows / Linux).
//
// Keeps headphone auto-detection strictly tied to dedicated music players rather than
// whole-device audio occupancy (so KuroCat's own purr/key sounds, notifications, and
// voice calls never trigger headphones).
// Keep in sync with trustedMusicBundleIDs in Sources/AppDelegate.swift.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <string_view>

namespace kuro_music {

inline std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

// Exact lowercase match against dedicated Windows music player executables.
// Generic browsers (chrome.exe, msedge.exe, firefox.exe) are intentionally excluded
// because browser tabs share one process across music, notifications, and meetings.
inline bool isTrustedWindowsMusicExe(std::string_view exeBasename) {
    const std::string lower = toLowerAscii(exeBasename);
    static constexpr const char* kTrustedExes[] = {
        // NetEase Cloud Music & popular clients
        "cloudmusic.exe",
        "neteasecloudmusic.exe",
        "orpheus.exe",
        "yesplaymusic.exe",
        "splayer.exe",
        // Apple Music / iTunes
        "applemusic.exe",
        "itunes.exe",
        // QQ Music
        "qqmusic.exe",
        "qqmusicexternal.exe",
        // Spotify
        "spotify.exe",
        // KuGou / KuWo / Soda Music (汽水音乐)
        "kugou.exe",
        "kugoumusic.exe",
        "kwmusic.exe",
        "kuwomusic.exe",
        "sodamusic.exe",
        "qishuimusic.exe",
        "luna.exe",
        // YouTube Music Desktop / Tidal / Deezer / Qobuz / Amazon Music
        "youtube music.exe",
        "youtubemusic.exe",
        "ytmdesktop.exe",
        "tidal.exe",
        "deezer.exe",
        "qobuz.exe",
        "amazon music.exe",
        // Open-source & local players
        "lx-music-desktop.exe",
        "musicfree.exe",
        "listen1.exe",
        "cider.exe",
        "foobar2000.exe",
        "aimp.exe",
        "musicbee.exe",
        "winamp.exe",
        "dopamine.exe",
        "mediamonkey.exe",
        "mediamonkeyengine.exe",
        "potplayermini64.exe",
        "potplayermini.exe",
        "vlc.exe",
        "mpv.exe",
        "feishin.exe",
        "roon.exe",
        "audirvana.exe",
        "strawberry.exe",
        "clementine.exe",
        "audacious.exe",
    };
    for (const char* entry : kTrustedExes) {
        if (lower == entry) return true;
    }
    return false;
}

inline bool isTrustedLinuxPlayerToken(std::string_view rawToken) {
    if (rawToken.empty()) return false;
    std::string token = toLowerAscii(rawToken);
    // Strip trailing ".desktop" if coming from DesktopEntry.
    constexpr std::string_view kDesktopSuffix = ".desktop";
    if (token.size() > kDesktopSuffix.size() &&
        token.compare(token.size() - kDesktopSuffix.size(), kDesktopSuffix.size(), kDesktopSuffix) == 0) {
        token.resize(token.size() - kDesktopSuffix.size());
    }
    // Strip MPRIS ".instance<pid>" suffix if present.
    const size_t instPos = token.find(".instance");
    if (instPos != std::string::npos) {
        token.resize(instPos);
    }
    // For reverse-DNS desktop entries (e.g. "com.spotify.Client", "io.bassi.Amberol"),
    // also inspect the final dot-separated segment.
    std::string lastSeg;
    const size_t dotPos = token.rfind('.');
    if (dotPos != std::string::npos && dotPos + 1 < token.size()) {
        lastSeg = token.substr(dotPos + 1);
    }

    static constexpr const char* kTrustedLinuxPlayers[] = {
        // Reverse-DNS Flatpak / desktop entries whose final segment may be generic (e.g. ".client")
        "com.spotify.client",
        "com.netease.163music",
        "com.netease.cloudmusic",
        "com.qq.qqmusic",
        "org.videolan.vlc",
        "io.mpv.mpv",
        "org.gnome.rhythmbox3",
        "org.gnome.lollypop",
        "org.kde.elisa",
        "io.bassi.amberol",
        "com.github.neithern.g4music",
        "org.strawberrymusicplayer.strawberry",
        "org.clementine_player.clementine",
        "org.audacious_media_player.audacious",
        // NetEase Cloud Music & clients
        "netease-cloud-music",
        "netease-cloud-music-gtk",
        "netease-cloud-music-gtk4",
        "cloudmusic",
        "yesplaymusic",
        "splayer",
        "go-musicfox",
        "musicfox",
        // QQ Music / KuGou / KuWo / Soda
        "qqmusic",
        "qq-music",
        "kugou",
        "kuwo",
        "sodamusic",
        "qishuimusic",
        // Spotify & TUI/daemon clients
        "spotify",
        "spotifyd",
        "ncspot",
        "spotify-player",
        "spotify_player",
        "psst",
        // Streaming desktop clients
        "youtube-music",
        "ytmdesktop",
        "tidal",
        "tidal-hifi",
        "deezer",
        "cider",
        "lx-music-desktop",
        "musicfree",
        "listen1",
        "feishin",
        "nuclear",
        "harmonoid",
        // Native Linux music / media players
        "rhythmbox",
        "audacious",
        "clementine",
        "strawberry",
        "elisa",
        "lollypop",
        "amberol",
        "gapless",
        "g4music",
        "deadbeef",
        "mpd",
        "mpdris2",
        "cmus",
        "moc",
        "quodlibet",
        "sayonara",
        "pragha",
        "cantata",
        "vlc",
        "mpv",
        "celluloid",
        "haruna",
        "smplayer",
        "kew",
    };

    for (const char* entry : kTrustedLinuxPlayers) {
        if (token == entry) return true;
        if (!lastSeg.empty() && lastSeg == entry) return true;
    }
    return false;
}

// Match an MPRIS D-Bus service name ("org.mpris.MediaPlayer2.<player>[.instance...]"),
// optional DesktopEntry property, and optional process basename against trusted music players.
inline bool isTrustedLinuxMprisPlayer(std::string_view busName,
                                      std::string_view desktopEntry,
                                      std::string_view processBasename) {
    constexpr std::string_view kPrefix = "org.mpris.MediaPlayer2.";
    if (busName.size() <= kPrefix.size() || busName.compare(0, kPrefix.size(), kPrefix) != 0) {
        return false;
    }
    const std::string_view playerPart = busName.substr(kPrefix.size());
    return isTrustedLinuxPlayerToken(playerPart) ||
           isTrustedLinuxPlayerToken(desktopEntry) ||
           isTrustedLinuxPlayerToken(processBasename);
}

}  // namespace kuro_music
