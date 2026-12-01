// KeySoundPlayer.hpp — Windows audio output for the optional keyboard sounds.
//
// Uses the classic waveOut API (winmm, present on Windows 7+) with three 10 ms buffers.
// The device is opened on the first sound and closed again after a short idle period,
// so nothing holds the audio endpoint while the sounds are off or the user isn't typing.
#pragma once

#include "../../shared/KeySound.hpp"

#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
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
    static constexpr int kChunk = 480;    // 10 ms at 48 kHz
    static constexpr int kBuffers = 3;

    void wakeAudio() {
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            if (stop_) return;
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

    void run() {
        HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        std::vector<int16_t> pcm(static_cast<size_t>(kChunk) * kBuffers);
        WAVEHDR hdr[kBuffers] = {};
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(threadMutex_);
                wake_.wait(lock, [this] { return stop_ || !mixer_.idle() || hasPreviewRelease_; });
                if (stop_) break;
            }
            triggerPendingPreviewReleaseIfDue();
            WAVEFORMATEX fmt = {};
            fmt.wFormatTag = WAVE_FORMAT_PCM;
            fmt.nChannels = 1;
            fmt.nSamplesPerSec = keysound::kSampleRate;
            fmt.wBitsPerSample = 16;
            fmt.nBlockAlign = 2;
            fmt.nAvgBytesPerSec = keysound::kSampleRate * 2;
            HWAVEOUT wo = nullptr;
            if (!done || waveOutOpen(&wo, WAVE_MAPPER, &fmt, reinterpret_cast<DWORD_PTR>(done), 0,
                                     CALLBACK_EVENT) != MMSYSERR_NOERROR) {
                // Transient device failure (e.g. audio device switch / unplugged headphones):
                // drop stale keystrokes and retry after a short backoff instead of silencing forever.
                mixer_.clearVoices();
                std::unique_lock<std::mutex> lock(threadMutex_);
                hasPreviewRelease_ = false;
                wake_.wait_for(lock, std::chrono::milliseconds(1500), [this] { return stop_; });
                if (stop_) break;
                continue;
            }
            bool prepOk = true;
            int preparedCount = 0;
            for (int i = 0; i < kBuffers; ++i) {
                hdr[i] = {};
                hdr[i].lpData = reinterpret_cast<LPSTR>(pcm.data() + static_cast<size_t>(i) * kChunk);
                hdr[i].dwBufferLength = kChunk * sizeof(int16_t);
                if (waveOutPrepareHeader(wo, &hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                    prepOk = false;
                    break;
                }
                ++preparedCount;
                hdr[i].dwFlags |= WHDR_DONE;  // all free to fill
            }
            // Stream while keys/purr sound, then keep the device ~1.5 s for the next burst.
            int silentChunks = 0;
            bool stopping = false;
            bool writeFailed = !prepOk;
            while (!writeFailed && silentChunks < 150 && !stopping) {
                triggerPendingPreviewReleaseIfDue();
                bool wrote = false;
                for (int i = 0; i < kBuffers; ++i) {
                    if (!(hdr[i].dwFlags & WHDR_DONE)) continue;
                    silentChunks = mixer_.idle() ? silentChunks + 1 : 0;
                    mixer_.renderS16(pcm.data() + static_cast<size_t>(i) * kChunk, kChunk);
                    hdr[i].dwFlags &= ~WHDR_DONE;
                    if (waveOutWrite(wo, &hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                        writeFailed = true;
                        break;
                    }
                    wrote = true;
                }
                if (!writeFailed && !wrote) WaitForSingleObject(done, 50);
                std::lock_guard<std::mutex> lock(threadMutex_);
                stopping = stop_;
            }
            waveOutReset(wo);
            for (int i = 0; i < preparedCount; ++i) waveOutUnprepareHeader(wo, &hdr[i], sizeof(WAVEHDR));
            waveOutClose(wo);
            if (writeFailed) {
                mixer_.clearVoices();
                std::unique_lock<std::mutex> lock(threadMutex_);
                hasPreviewRelease_ = false;
                wake_.wait_for(lock, std::chrono::milliseconds(500), [this] { return stop_; });
                if (stop_) break;
            }
        }
        if (done) CloseHandle(done);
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
    bool hasPreviewRelease_ = false;
    std::chrono::steady_clock::time_point previewReleaseAt_{};
};
