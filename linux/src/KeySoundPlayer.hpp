// KeySoundPlayer.hpp — Linux audio output for the optional keyboard sounds.
//
// PulseAudio (which PipeWire also provides) is loaded at runtime with dlopen, with ALSA as
// a fallback, so the app keeps no new build or install dependency and still runs on
// systems without either library (the sounds are then simply silent).
// The device is opened on the first sound and closed again after a short idle period.
#pragma once

#include "../../shared/KeySound.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <dlfcn.h>
#include <mutex>
#include <thread>
#include <vector>

class KeySoundPlayer {
public:
    ~KeySoundPlayer() { shutdown(); }

    // Switch type / volume from settings. Cheap when nothing changed.
    void configure(int profile, int volume) {
        std::lock_guard<std::mutex> lock(cfgMutex_);
        bank_.setProfile(keysound::profileFromInt(profile));
        gain_ = keysound::volumeGain(volume);
    }

    // Purring mode / volume from settings.
    void configurePurr(int mode, int volume) {
        float target, gain;
        {
            std::lock_guard<std::mutex> lock(cfgMutex_);
            purrMode_ = keysound::purrModeFromInt(mode);
            purrGain_ = keysound::volumeGain(volume);
            if (purrMode_ == keysound::PurrMode::Off) lastPurrTarget_ = 0.0f;
            target = (purrMode_ == keysound::PurrMode::Off) ? 0.0f : lastPurrTarget_;
            gain = purrGain_;
        }
        mixer_.setPurr(target, gain);
        if (target > 1e-4f && gain > 1e-5f) wakeAudio();
    }

    // Drive continuous purr envelope from cat mood values.
    void updatePurrMood(float petIntensity, float sleepiness, float lieIntensity,
                        float angerIntensity, float dizzyIntensity, float scruffDizzyIntensity) {
        float target, gain;
        {
            std::lock_guard<std::mutex> lock(cfgMutex_);
            target = keysound::purrTargetLevel(purrMode_, petIntensity, sleepiness, lieIntensity,
                                               angerIntensity, dizzyIntensity, scruffDizzyIntensity);
            lastPurrTarget_ = target;
            gain = purrGain_;
        }
        mixer_.setPurr(target, gain);
        if (target > 1e-4f && gain > 1e-5f) wakeAudio();
    }

    void previewPurr() {
        float gain;
        {
            std::lock_guard<std::mutex> lock(cfgMutex_);
            if (purrMode_ == keysound::PurrMode::Off) return;
            gain = purrGain_;
        }
        if (gain <= 1e-5f) return;
        mixer_.triggerPurrPreview(gain);
        wakeAudio();
    }

    void keyDown(bool wide) { play(true, wide); }
    void keyUp(bool wide) { play(false, wide); }

    // Short press + release, used when the user picks a switch type in settings.
    // Release is driven by the owned audio worker thread (no detached thread / UAF risk).
    void preview() {
        play(true, false);
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            hasPreviewRelease_ = true;
            previewReleaseAt_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(90);
        }
        wakeAudio();
    }

    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            stop_ = true;
            hasPreviewRelease_ = false;
        }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
    }

private:
    // Minimal PulseAudio simple API / ALSA declarations (no dev headers needed).
    struct PaSampleSpec { int format; uint32_t rate; uint8_t channels; };
    struct PaBufferAttr { uint32_t maxlength, tlength, prebuf, minreq, fragsize; };
    using PaNew = void* (*)(const char*, const char*, int, const char*, const char*,
                            const PaSampleSpec*, const void*, const PaBufferAttr*, int*);
    using PaWrite = int (*)(void*, const void*, size_t, int*);
    using PaDrain = int (*)(void*, int*);
    using PaFree = void (*)(void*);
    using SndOpen = int (*)(void**, const char*, int, int);
    using SndSetParams = int (*)(void*, int, int, unsigned, unsigned, int, unsigned);
    using SndWritei = long (*)(void*, const void*, unsigned long);
    using SndRecover = int (*)(void*, int, int);
    using SndClose = int (*)(void*);
    using SndDrain = int (*)(void*);

    static constexpr int kChunk = 480;  // 10 ms at 48 kHz

    void wakeAudio() {
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            if (stop_ || noAudioLibraries_) return;
            if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
        }
        wake_.notify_all();
    }

    void triggerPendingPreviewReleaseIfDue() {
        bool due = false;
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            if (hasPreviewRelease_ && std::chrono::steady_clock::now() >= previewReleaseAt_) {
                hasPreviewRelease_ = false;
                due = true;
            }
        }
        if (due) play(false, false);
    }

    void play(bool down, bool wide) {
        keysound::ClipPtr clip;
        float gain;
        {
            std::lock_guard<std::mutex> lock(cfgMutex_);
            if (bank_.profile() == keysound::Profile::Off) return;
            clip = bank_.pick(down, wide);
            gain = gain_;
        }
        if (!clip || gain <= 0.0f) return;
        mixer_.trigger(std::move(clip), gain);
        wakeAudio();
    }

    bool loadPulse() {
        if (pulseLib_) return true;
        void* lib = dlopen("libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        paNew_ = reinterpret_cast<PaNew>(dlsym(lib, "pa_simple_new"));
        paWrite_ = reinterpret_cast<PaWrite>(dlsym(lib, "pa_simple_write"));
        paDrain_ = reinterpret_cast<PaDrain>(dlsym(lib, "pa_simple_drain"));
        paFree_ = reinterpret_cast<PaFree>(dlsym(lib, "pa_simple_free"));
        if (!paNew_ || !paWrite_ || !paFree_) { dlclose(lib); return false; }
        pulseLib_ = lib;
        return true;
    }

    bool loadAlsa() {
        if (alsaLib_) return true;
        void* lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        sndOpen_ = reinterpret_cast<SndOpen>(dlsym(lib, "snd_pcm_open"));
        sndSetParams_ = reinterpret_cast<SndSetParams>(dlsym(lib, "snd_pcm_set_params"));
        sndWritei_ = reinterpret_cast<SndWritei>(dlsym(lib, "snd_pcm_writei"));
        sndRecover_ = reinterpret_cast<SndRecover>(dlsym(lib, "snd_pcm_recover"));
        sndClose_ = reinterpret_cast<SndClose>(dlsym(lib, "snd_pcm_close"));
        sndDrain_ = reinterpret_cast<SndDrain>(dlsym(lib, "snd_pcm_drain"));
        if (!sndOpen_ || !sndSetParams_ || !sndWritei_ || !sndRecover_ || !sndClose_) { dlclose(lib); return false; }
        alsaLib_ = lib;
        return true;
    }

    // Open an output stream: PulseAudio first, then ALSA "default".
    bool openDevice() {
        if (loadPulse()) {
            PaSampleSpec ss{3 /* PA_SAMPLE_S16LE */, keysound::kSampleRate, 1};
            const uint32_t bytes10ms = kChunk * 2;
            PaBufferAttr attr{UINT32_MAX, bytes10ms * 3, UINT32_MAX, UINT32_MAX, UINT32_MAX};
            int err = 0;
            pa_ = paNew_(nullptr, "KuroCat", 1 /* PA_STREAM_PLAYBACK */, nullptr, "Keyboard sounds",
                         &ss, nullptr, &attr, &err);
            if (pa_) return true;
        }
        if (loadAlsa()) {
            void* pcm = nullptr;
            if (sndOpen_(&pcm, "default", 0 /* SND_PCM_STREAM_PLAYBACK */, 0) == 0) {
                // SND_PCM_FORMAT_S16_LE = 2, SND_PCM_ACCESS_RW_INTERLEAVED = 3, 30 ms latency.
                if (sndSetParams_(pcm, 2, 3, 1, keysound::kSampleRate, 1, 30000) == 0) {
                    alsa_ = pcm;
                    return true;
                }
                sndClose_(pcm);
            }
        }
        return false;
    }

    void closeDevice() {
        if (pa_) {
            int err = 0;
            if (paDrain_) paDrain_(pa_, &err);
            paFree_(pa_);
            pa_ = nullptr;
        }
        if (alsa_) {
            if (sndDrain_) sndDrain_(alsa_);
            sndClose_(alsa_);
            alsa_ = nullptr;
        }
    }

    bool writeChunk(const int16_t* pcm) {
        if (pa_) {
            int err = 0;
            return paWrite_(pa_, pcm, kChunk * sizeof(int16_t), &err) >= 0;
        }
        if (alsa_) {
            int offset = 0;
            while (offset < kChunk) {
                const long n = sndWritei_(alsa_, pcm + offset, static_cast<unsigned long>(kChunk - offset));
                if (n < 0) {
                    const int rec = sndRecover_(alsa_, static_cast<int>(n), 1);
                    if (rec < 0) return false;
                    // snd_pcm_recover only restores the stream; retry writing the same frames.
                    continue;
                }
                if (n == 0) return false;
                offset += static_cast<int>(n);
            }
            return true;
        }
        return false;
    }

    void run() {
        std::vector<int16_t> pcm(kChunk);
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(threadMutex_);
                wake_.wait(lock, [this] { return stop_ || !mixer_.idle() || hasPreviewRelease_; });
                if (stop_) break;
            }
            triggerPendingPreviewReleaseIfDue();
            if (!openDevice()) {
                mixer_.clearVoices();
                if (!pulseLib_ && !alsaLib_) {
                    // Neither libpulse-simple nor libasound exists on this machine: stay silent.
                    std::lock_guard<std::mutex> lock(threadMutex_);
                    noAudioLibraries_ = true;
                    hasPreviewRelease_ = false;
                    break;
                }
                // Libraries exist but audio daemon/device was temporarily unavailable: back off and retry.
                std::unique_lock<std::mutex> lock(threadMutex_);
                hasPreviewRelease_ = false;
                wake_.wait_for(lock, std::chrono::milliseconds(1500), [this] { return stop_; });
                if (stop_) break;
                continue;
            }
            // Stream while keys/purr sound, then keep the device ~1.5 s for the next burst.
            int silentChunks = 0;
            bool writeFailed = false;
            while (silentChunks < 150) {
                {
                    std::lock_guard<std::mutex> lock(threadMutex_);
                    if (stop_) break;
                }
                triggerPendingPreviewReleaseIfDue();
                silentChunks = mixer_.idle() ? silentChunks + 1 : 0;
                mixer_.renderS16(pcm.data(), kChunk);
                if (!writeChunk(pcm.data())) {
                    writeFailed = true;
                    break;
                }
            }
            closeDevice();
            if (writeFailed) {
                mixer_.clearVoices();
                std::unique_lock<std::mutex> lock(threadMutex_);
                hasPreviewRelease_ = false;
                wake_.wait_for(lock, std::chrono::milliseconds(500), [this] { return stop_; });
                if (stop_) break;
            }
        }
        closeDevice();
    }

    std::mutex cfgMutex_;
    keysound::KeySoundBank bank_;
    float gain_ = 0.0f;
    keysound::PurrMode purrMode_ = keysound::PurrMode::PetOrSleep;
    float purrGain_ = keysound::volumeGain(55);
    float lastPurrTarget_ = 0.0f;
    keysound::KeySoundMixer mixer_;

    std::mutex threadMutex_;
    std::condition_variable wake_;
    std::thread thread_;
    bool stop_ = false;
    bool noAudioLibraries_ = false;
    bool hasPreviewRelease_ = false;
    std::chrono::steady_clock::time_point previewReleaseAt_{};

    void* pulseLib_ = nullptr;
    PaNew paNew_ = nullptr;
    PaWrite paWrite_ = nullptr;
    PaDrain paDrain_ = nullptr;
    PaFree paFree_ = nullptr;
    void* pa_ = nullptr;

    void* alsaLib_ = nullptr;
    SndOpen sndOpen_ = nullptr;
    SndSetParams sndSetParams_ = nullptr;
    SndWritei sndWritei_ = nullptr;
    SndRecover sndRecover_ = nullptr;
    SndClose sndClose_ = nullptr;
    SndDrain sndDrain_ = nullptr;
    void* alsa_ = nullptr;
};
