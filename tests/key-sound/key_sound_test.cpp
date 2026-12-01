// Build & run:
//   c++ -std=c++17 -O2 -I shared tests/key-sound/key_sound_test.cpp -o /tmp/key_sound_test && /tmp/key_sound_test [wav_dir]
// With a directory argument the test also writes one sample WAV per switch type there.
#include "KeySound.hpp"
#include "MusicPlayers.hpp"

#include <cstdio>
#include <cstring>
#include <string>

using namespace keysound;

static int failures = 0;
#define CHECK(cond, ...)                                  \
    do {                                                  \
        if (!(cond)) {                                    \
            std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            std::printf(__VA_ARGS__);                     \
            std::printf("\n");                            \
            ++failures;                                   \
        }                                                 \
    } while (0)

static float peakOf(const std::vector<float>& s) {
    float p = 0;
    for (float v : s) p = std::max(p, std::fabs(v));
    return p;
}

static void writeWav(const std::string& path, const std::vector<int16_t>& pcm) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * 2);
    const uint32_t riff = 36 + dataBytes, fmtLen = 16, rate = kSampleRate, byteRate = kSampleRate * 2;
    const uint16_t pcmFmt = 1, ch = 1, align = 2, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmtLen, 4, 1, f); std::fwrite(&pcmFmt, 2, 1, f); std::fwrite(&ch, 2, 1, f);
    std::fwrite(&rate, 4, 1, f); std::fwrite(&byteRate, 4, 1, f); std::fwrite(&align, 2, 1, f);
    std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&dataBytes, 4, 1, f);
    std::fwrite(pcm.data(), 2, pcm.size(), f);
    std::fclose(f);
}

int main(int argc, char** argv) {
    // Off renders nothing.
    CHECK(synthesize(Profile::Off, true, false, 1).samples.empty(), "Off must be silent");
    CHECK(profileFromInt(7) == Profile::Off && profileFromInt(-1) == Profile::Off, "out-of-range -> Off");
    CHECK(profileFromInt(3) == Profile::Clicky, "3 -> Clicky");
    CHECK(profileFromInt(4) == Profile::Mahjong, "4 -> Mahjong");

    for (int p = 1; p <= 4; ++p) {
        for (int kind = 0; kind < 4; ++kind) {
            const bool down = (kind & 1) == 0, wide = (kind & 2) != 0;
            Clip a = synthesize(static_cast<Profile>(p), down, wide, 3);
            Clip b = synthesize(static_cast<Profile>(p), down, wide, 3);
            Clip c = synthesize(static_cast<Profile>(p), down, wide, 4);
            CHECK(!a.samples.empty(), "profile %d kind %d empty", p, kind);
            CHECK(a.samples.size() < static_cast<size_t>(kSampleRate / 5), "clip too long");
            CHECK(a.samples == b.samples, "profile %d kind %d not deterministic", p, kind);
            CHECK(a.samples != c.samples, "profile %d kind %d variants identical", p, kind);
            const float peak = peakOf(a.samples);
            const float maxAllowed = down ? 0.365f : 0.185f;
            const float minExpected = down ? 0.10f : 0.04f;
            CHECK(peak >= minExpected && peak <= maxAllowed, "profile %d kind %d peak %.3f", p, kind, peak);
            CHECK(std::fabs(a.samples.back()) < 0.01f, "profile %d kind %d ends on a click", p, kind);
            for (float v : a.samples) {
                if (!std::isfinite(v)) { CHECK(false, "non-finite sample"); break; }
            }
        }
        // Release is quieter than press.
        CHECK(peakOf(synthesize(static_cast<Profile>(p), false, false, 1).samples)
                  < peakOf(synthesize(static_cast<Profile>(p), true, false, 1).samples),
              "profile %d release not quieter", p);
    }

    // Bank: Off returns no clip, a real profile always does.
    KeySoundBank bank;
    bank.setProfile(Profile::Off);
    CHECK(bank.pick(true, false) == nullptr, "Off bank picked a clip");
    bank.setProfile(Profile::Clicky);
    for (int i = 0; i < 50; ++i) CHECK(bank.pick(i % 2 == 0, i % 3 == 0) != nullptr, "bank missing clip");

    // Mixer: a burst of 40 keys stays bounded and drains back to idle.
    KeySoundMixer mixer;
    CHECK(mixer.idle(), "new mixer not idle");
    for (int i = 0; i < 40; ++i) mixer.trigger(bank.pick(true, false), 1.0f);
    std::vector<float> buf(480);
    bool sounded = mixer.render(buf.data(), 480);
    CHECK(sounded, "mixer silent after trigger");
    CHECK(peakOf(buf) <= 1.0f, "limiter let a 40-key burst past full scale");
    for (int i = 0; i < 100 && !mixer.idle(); ++i) mixer.render(buf.data(), 480);
    CHECK(mixer.idle(), "mixer never drained");
    CHECK(!mixer.render(buf.data(), 480) && peakOf(buf) == 0.0f, "idle mixer not silent");
    mixer.trigger(nullptr, 1.0f);
    mixer.trigger(bank.pick(true, false), 0.0f);
    CHECK(mixer.idle(), "null clip / zero gain should not add voices");

    CHECK(volumeGain(0) == 0.0f && volumeGain(100) == 1.0f && volumeGain(150) == 1.0f, "volume curve ends");
    CHECK(volumeGain(50) > 0.2f && volumeGain(50) < 0.3f, "volume curve midpoint");

    // Cat purr mood state rules & continuous procedural synthesis.
    CHECK(purrModeFromInt(1) == PurrMode::PetOrSleep && purrModeFromInt(-1) == PurrMode::PetOrSleep,
          "invalid purrMode should default to PetOrSleep");
    CHECK(purrTargetLevel(PurrMode::Off, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f) == 0.0f, "Off purr must be 0");
    CHECK(purrTargetLevel(PurrMode::PetOrSleep, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f) == 0.0f,
          "PetOrSleep idle must be 0");
    CHECK(purrTargetLevel(PurrMode::PetOrSleep, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f) > 0.7f,
          "PetOrSleep petting should purr");
    CHECK(purrTargetLevel(PurrMode::PetOrSleep, 0.0f, 0.9f, 0.8f, 0.0f, 0.0f, 0.0f) > 0.7f,
          "PetOrSleep sleeping should purr");
    CHECK(purrTargetLevel(PurrMode::Ambient, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f) > 0.5f,
          "Ambient mode should purr gently while calm");
    CHECK(purrTargetLevel(PurrMode::Ambient, 0.9f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f) > 0.9f,
          "Ambient mode boosts when petting");
    CHECK(purrTargetLevel(PurrMode::Ambient, 0.9f, 1.0f, 1.0f, 0.25f, 0.0f, 0.0f) == 0.0f,
          "Anger must stop purring");
    CHECK(purrTargetLevel(PurrMode::Ambient, 0.9f, 1.0f, 1.0f, 0.0f, 0.25f, 0.0f) == 0.0f,
          "Dizzy must stop purring");
    CHECK(purrTargetLevel(PurrMode::PetOrSleep, 0.9f, 1.0f, 1.0f, 0.0f, 0.0f, 0.25f) == 0.0f,
          "Scruff dizzy must stop purring");

    KeySoundMixer purrMixer;
    purrMixer.setPurr(1.0f, volumeGain(70));
    CHECK(!purrMixer.idle(), "mixer must become active when purr starts");
    float purrPeak = 0.0f;
    for (int i = 0; i < 60; ++i) {
        CHECK(purrMixer.render(buf.data(), 480), "purr must render audio");
        purrPeak = std::max(purrPeak, peakOf(buf));
    }
    CHECK(purrPeak > 0.01f && purrPeak <= 1.0f, "purr peak out of expected bounds %.4f", purrPeak);
    purrMixer.setPurr(0.0f, volumeGain(70));
    for (int i = 0; i < 100 && !purrMixer.idle(); ++i) purrMixer.render(buf.data(), 480);
    CHECK(purrMixer.idle(), "purr never faded back to idle after stop");
    purrMixer.triggerPurrPreview(volumeGain(60));
    CHECK(!purrMixer.idle(), "purr preview should activate mixer");
    for (int i = 0; i < 250 && !purrMixer.idle(); ++i) purrMixer.render(buf.data(), 480);
    CHECK(purrMixer.idle(), "purr preview did not drain");

    // Zero purr volume must fade out and release the audio device (idle == true) even with active target.
    purrMixer.setPurr(1.0f, volumeGain(70));
    for (int i = 0; i < 20; ++i) purrMixer.render(buf.data(), 480);
    CHECK(!purrMixer.idle(), "purr must be active before muting volume");
    purrMixer.setPurr(1.0f, volumeGain(0));
    for (int i = 0; i < 100 && !purrMixer.idle(); ++i) purrMixer.render(buf.data(), 480);
    CHECK(purrMixer.idle(), "zero purr volume must drain back to idle instead of holding device open");

    // Music player identity matching (Windows exe + Linux MPRIS).
    CHECK(kuro_music::isTrustedWindowsMusicExe("cloudmusic.exe"), "NetEase Cloud Music exe should match");
    CHECK(kuro_music::isTrustedWindowsMusicExe("AppleMusic.EXE"), "Apple Music exe should match case-insensitively");
    CHECK(kuro_music::isTrustedWindowsMusicExe("QQMusic.exe"), "QQ Music exe should match");
    CHECK(kuro_music::isTrustedWindowsMusicExe("Spotify.exe"), "Spotify exe should match");
    CHECK(kuro_music::isTrustedWindowsMusicExe("SodaMusic.exe"), "Soda Music exe should match");
    CHECK(!kuro_music::isTrustedWindowsMusicExe("KuroCat.exe"), "KuroCat itself must never match");
    CHECK(!kuro_music::isTrustedWindowsMusicExe("chrome.exe"), "generic browser must not match");
    CHECK(!kuro_music::isTrustedWindowsMusicExe("WeChat.exe"), "chat app must not match");
    CHECK(!kuro_music::isTrustedWindowsMusicExe(""), "empty exe must not match");

    CHECK(kuro_music::isTrustedLinuxMprisPlayer("org.mpris.MediaPlayer2.spotify", "", ""), "Spotify MPRIS should match");
    CHECK(kuro_music::isTrustedLinuxMprisPlayer("org.mpris.MediaPlayer2.netease-cloud-music.instance1234", "", ""),
          "NetEase MPRIS with instance suffix should match");
    CHECK(kuro_music::isTrustedLinuxMprisPlayer("org.mpris.MediaPlayer2.player", "com.spotify.Client.desktop", ""),
          "Flatpak DesktopEntry should match");
    CHECK(!kuro_music::isTrustedLinuxMprisPlayer("org.mpris.MediaPlayer2.chromium.instance99", "chromium", "chrome"),
          "Browser MPRIS must not match");
    CHECK(!kuro_music::isTrustedLinuxMprisPlayer("org.mpris.MediaPlayer2.kurocat", "kurocat", "kurocat"),
          "KuroCat must not match");

    // Optional listening samples: "hello world" typed at ~9 keys/s, release 70 ms after press.
    if (argc > 1) {
        const char* names[] = {"", "linear", "tactile", "clicky", "mahjong"};
        const char* text = "hello world";
        for (int p = 1; p <= 4; ++p) {
            KeySoundBank b;
            b.setProfile(static_cast<Profile>(p));
            KeySoundMixer m;
            std::vector<int16_t> pcm;
            const int step = kSampleRate / 9, chunk = 240;
            const int total = step * static_cast<int>(std::strlen(text)) + kSampleRate / 2;
            for (int pos = 0; pos < total; pos += chunk) {
                for (size_t k = 0; k < std::strlen(text); ++k) {
                    const int downAt = static_cast<int>(k) * step, upAt = downAt + kSampleRate * 7 / 100;
                    const bool wide = text[k] == ' ';
                    if (downAt >= pos && downAt < pos + chunk) m.trigger(b.pick(true, wide), volumeGain(70));
                    if (upAt >= pos && upAt < pos + chunk) m.trigger(b.pick(false, wide), volumeGain(70));
                }
                std::vector<int16_t> part(chunk);
                m.renderS16(part.data(), chunk);
                pcm.insert(pcm.end(), part.begin(), part.end());
            }
            writeWav(std::string(argv[1]) + "/keysound-" + names[p] + ".wav", pcm);
        }
        {
            KeySoundMixer m;
            m.setPurr(1.0f, volumeGain(70));
            std::vector<int16_t> pcm;
            const int chunk = 480, total = kSampleRate * 5;
            for (int pos = 0; pos < total; pos += chunk) {
                std::vector<int16_t> part(chunk);
                m.renderS16(part.data(), chunk);
                pcm.insert(pcm.end(), part.begin(), part.end());
            }
            writeWav(std::string(argv[1]) + "/cat-purr.wav", pcm);
        }
    }

    if (failures) {
        std::printf("FAIL: %d key sound check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: key sounds — 4 switch types (incl. mahjong) x press/release x normal/wide render, deterministic, bounded; mixer & purr drain cleanly\n");
    return 0;
}
