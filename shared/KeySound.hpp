// KeySound.hpp — optional mechanical-keyboard sounds (Windows / Linux).
//
// Sounds are synthesised in code (no audio assets) so the binaries stay small.
// Sources/KeySound.swift is the macOS port of the same recipe; keep the two in sync.
//
//   KeySoundBank  — pre-renders a few randomised press / release clips per switch type
//   KeySoundMixer — thread-safe voice list; the platform audio thread pulls PCM from it
//
// Platform backends (waveOut on Windows, PulseAudio / ALSA via dlopen on Linux) live
// next to each app's main.cpp and only call KeySoundMixer::render().
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace keysound {

constexpr int kSampleRate = 48000;

// Persisted as an int in every platform's settings: keep the values stable.
enum class Profile : int { Off = 0, Linear = 1, Tactile = 2, Clicky = 3, Mahjong = 4 };

inline Profile profileFromInt(int v) {
    return (v >= 1 && v <= 4) ? static_cast<Profile>(v) : Profile::Off;
}

// Cat purring mode persisted as an int in every platform's settings.
enum class PurrMode : int { Off = 0, PetOrSleep = 1, Ambient = 2 };

inline PurrMode purrModeFromInt(int v) {
    return (v >= 0 && v <= 2) ? static_cast<PurrMode>(v) : PurrMode::PetOrSleep;
}

// Unified mood -> normalized purr intensity [0, 1] shared across platforms.
// Petting or sleeping drives cozy purring; anger or dizziness always stops it.
inline float purrTargetLevel(PurrMode mode, float petIntensity, float sleepiness,
                             float lieIntensity, float angerIntensity,
                             float dizzyIntensity, float scruffDizzyIntensity) {
    if (mode == PurrMode::Off) return 0.0f;
    if (angerIntensity > 0.08f || std::max(dizzyIntensity, scruffDizzyIntensity) > 0.08f) {
        return 0.0f;
    }
    const float pet = std::clamp((petIntensity - 0.10f) / 0.55f, 0.0f, 1.0f);
    const float sleep = std::max(
        std::clamp((sleepiness - 0.50f) / 0.40f, 0.0f, 1.0f) * 0.85f,
        std::clamp(lieIntensity, 0.0f, 1.0f));
    const float cozy = std::max(pet, sleep);
    if (mode == PurrMode::PetOrSleep) return cozy;
    return 0.58f + 0.42f * cozy;
}

struct Clip {
    std::vector<float> samples;  // mono, kSampleRate, roughly -1..1
};
using ClipPtr = std::shared_ptr<const Clip>;

namespace detail {

// Small deterministic LCG so every platform renders the same variants.
struct Rng {
    uint32_t state;
    explicit Rng(uint32_t seed) : state(seed * 2654435761u + 1u) {}
    float uniform() {  // 0..1
        state = state * 1664525u + 1013904223u;
        return static_cast<float>((state >> 8) & 0xFFFFFFu) / static_cast<float>(0xFFFFFF);
    }
    float bipolar() { return uniform() * 2.0f - 1.0f; }  // -1..1
};

// Damped modal resonance oscillator with smooth attack:
//   y(t) = amp * (1 - exp(-t / attack)) * exp(-t / tau) * sin(2*pi*freq*t)
struct Mode {
    float at;      // onset (s)
    float freq;    // resonance frequency (Hz)
    float amp;     // relative amplitude
    float tau;     // decay time constant (s)
    float attack;  // attack time constant (s)
};

// Short band-limited impact micro-transient (0.3-0.8 ms, not full-tail white noise).
struct Impact {
    float at;         // onset (s)
    float amp;        // noise amplitude
    float lowHz;      // low-pass corner (Hz)
    float highHz;     // high-pass corner (Hz), 0 = none
    float tau;        // noise decay (s)
};

inline void addMode(std::vector<float>& out, const Mode& m) {
    if (m.amp <= 0.0f || m.freq <= 0.0f || m.tau <= 0.0f) return;
    const float sr = static_cast<float>(kSampleRate);
    const int start = static_cast<int>(m.at * sr);
    const int n = static_cast<int>(out.size());
    if (start >= n) return;
    const float invTau = 1.0f / m.tau;
    const float invAtk = m.attack > 1e-6f ? (1.0f / m.attack) : 0.0f;
    const float omega = 2.0f * 3.14159265f * m.freq;
    for (int i = start; i < n; ++i) {
        const float t = static_cast<float>(i - start) / sr;
        const float decay = std::exp(-t * invTau);
        if (decay < 1e-4f) break;
        const float atk = invAtk > 0.0f ? (1.0f - std::exp(-t * invAtk)) : 1.0f;
        out[i] += m.amp * atk * decay * std::sin(omega * t);
    }
}

inline void addImpact(std::vector<float>& out, const Impact& imp, Rng& rng) {
    if (imp.amp <= 0.0f || imp.tau <= 0.0f) return;
    const float sr = static_cast<float>(kSampleRate);
    const int start = static_cast<int>(imp.at * sr);
    const int n = static_cast<int>(out.size());
    if (start >= n) return;
    const float aLow = 1.0f - std::exp(-2.0f * 3.14159265f * imp.lowHz / sr);
    const float aHigh = imp.highHz > 0.0f ? (1.0f - std::exp(-2.0f * 3.14159265f * imp.highHz / sr)) : 0.0f;
    const float invTau = 1.0f / imp.tau;
    float lp = 0.0f, hpState = 0.0f;
    for (int i = start; i < n; ++i) {
        const float t = static_cast<float>(i - start) / sr;
        const float env = std::exp(-t * invTau);
        if (env < 1e-4f) break;
        lp += aLow * (rng.bipolar() - lp);
        float x = lp;
        if (aHigh > 0.0f) {
            hpState += aHigh * (x - hpState);
            x -= hpState;
        }
        out[i] += imp.amp * env * x;
    }
}

}  // namespace detail

// Render one press (down) or release (up) clip using damped modal cavity synthesis and
// ceiling-only gain (no upward peak normalization that would boost noise floor).
// `wide` = space / enter / shift / backspace / caps lock.
inline Clip synthesize(Profile profile, bool down, bool wide, uint32_t seed) {
    using detail::Impact;
    using detail::Mode;
    Clip clip;
    if (profile == Profile::Off) return clip;
    detail::Rng rng(seed * 4u + (down ? 0u : 1u) + (wide ? 2u : 0u) + static_cast<uint32_t>(profile) * 977u);
    const float pitchJitter = (profile == Profile::Mahjong) ? 0.028f : 0.035f;
    const float pitch = (1.0f + pitchJitter * rng.bipolar()) * (wide ? 0.88f : 1.0f);
    const float level = (1.0f + 0.06f * rng.bipolar()) * (wide ? 0.95f : 1.0f);
    const float duration = down ? (wide ? 0.085f : 0.075f) : (wide ? 0.065f : 0.055f);
    clip.samples.assign(static_cast<size_t>(duration * kSampleRate), 0.0f);

    const float relAmp = down ? 1.0f : 0.45f;
    const float relFreq = down ? 1.0f : 1.08f;
    const float relTau = down ? 1.0f : 0.55f;
    const float fScale = pitch * relFreq;

    std::vector<Mode> modes;
    std::vector<Impact> impacts;

    switch (profile) {
    case Profile::Linear:  // muted, warm low-mid thud
        modes.push_back({0.000f, 190.0f * fScale, 0.30f * relAmp, 0.018f * relTau, 0.00030f});
        modes.push_back({0.000f, 420.0f * fScale, 0.10f * relAmp, 0.009f * relTau, 0.00030f});
        modes.push_back({0.000f, 900.0f * fScale, 0.025f * relAmp, 0.003f * relTau, 0.00030f});
        impacts.push_back({0.000f, 0.015f * (down ? 1.0f : 0.45f), 1200.0f * pitch, 0.0f, 0.0008f * relTau});
        break;
    case Profile::Tactile:  // distinct woody mid-frequency bump, then clean bottom-out
        if (down) {
            modes.push_back({0.000f, 720.0f * fScale, 0.18f, 0.005f, 0.00015f});
            modes.push_back({0.000f, 1250.0f * fScale, 0.07f, 0.003f, 0.00015f});
            impacts.push_back({0.000f, 0.020f, 2600.0f * pitch, 500.0f, 0.0006f});
            modes.push_back({0.006f, 310.0f * fScale, 0.24f, 0.012f, 0.00020f});
            modes.push_back({0.006f, 950.0f * fScale, 0.09f, 0.006f, 0.00020f});
            impacts.push_back({0.006f, 0.012f, 1800.0f * pitch, 200.0f, 0.0005f});
        } else {
            modes.push_back({0.000f, 310.0f * fScale, 0.24f * relAmp, 0.012f * relTau, 0.00020f});
            modes.push_back({0.000f, 780.0f * fScale, 0.12f * relAmp, 0.005f * relTau, 0.00018f});
            impacts.push_back({0.000f, 0.009f, 2200.0f * pitch, 400.0f, 0.0005f});
        }
        break;
    case Profile::Clicky:  // crisp metallic click modes, no harsh 9 kHz broadband hiss
        if (down) {
            modes.push_back({0.000f, 2900.0f * fScale, 0.22f, 0.0020f, 0.00008f});
            modes.push_back({0.000f, 4700.0f * fScale, 0.11f, 0.0012f, 0.00008f});
            impacts.push_back({0.000f, 0.028f, 6500.0f * pitch, 1800.0f, 0.0004f});
            modes.push_back({0.008f, 260.0f * fScale, 0.24f, 0.010f, 0.00018f});
            modes.push_back({0.008f, 760.0f * fScale, 0.08f, 0.004f, 0.00018f});
            impacts.push_back({0.008f, 0.014f, 2200.0f * pitch, 0.0f, 0.0005f});
        } else {
            modes.push_back({0.000f, 2900.0f * fScale, 0.22f * relAmp, 0.0020f * relTau, 0.00008f});
            modes.push_back({0.000f, 4700.0f * fScale, 0.11f * relAmp, 0.0012f * relTau, 0.00008f});
            modes.push_back({0.004f, 260.0f * fScale, 0.18f * relAmp, 0.010f * relTau, 0.00018f});
            impacts.push_back({0.000f, 0.012f, 5800.0f * pitch, 1800.0f, 0.00035f});
        }
        break;
    case Profile::Mahjong: {  // hollow resonant PBT/POM marbly tile clack, near-zero broadband noise
        const float cavityShift = 1.0f + 0.04f * rng.bipolar();  // keeps primary near 750-810 Hz
        const float mainHz = std::clamp(780.0f * cavityShift, 650.0f, 950.0f) * fScale;
        const float warmHz = std::clamp(320.0f * cavityShift, 280.0f, 360.0f) * fScale;
        modes.push_back({0.000f, mainHz, 0.28f * relAmp, 0.012f * relTau, 0.00015f});
        modes.push_back({0.000f, warmHz, 0.18f * relAmp, 0.018f * relTau, 0.00015f});
        modes.push_back({0.000f, 1450.0f * fScale, 0.055f * relAmp, 0.004f * relTau, 0.00015f});
        impacts.push_back({0.000f, 0.0025f * (down ? 1.0f : 0.45f), 2400.0f * pitch, 400.0f, 0.0003f});
        break;
    }
    case Profile::Off:
        break;
    }

    for (const auto& m : modes) detail::addMode(clip.samples, m);
    for (const auto& imp : impacts) detail::addImpact(clip.samples, imp, rng);

    float rawPeak = 1e-6f;
    for (float s : clip.samples) rawPeak = std::max(rawPeak, std::fabs(s));
    const float baseGain = 0.95f * level;
    const float ceiling = down ? 0.36f : 0.18f;
    const float gain = baseGain * std::min(1.0f, ceiling / std::max(1e-6f, baseGain * rawPeak));
    // Short ~4 ms fade-out so clips never end on a click.
    const size_t fade = std::min<size_t>(clip.samples.size(), kSampleRate / 250);
    for (size_t i = 0; i < clip.samples.size(); ++i) {
        float g = gain;
        const size_t left = clip.samples.size() - i;
        if (left < fade) g *= static_cast<float>(left) / static_cast<float>(fade);
        clip.samples[i] *= g;
    }
    return clip;
}

// Pre-rendered variants for the current switch type.
class KeySoundBank {
public:
    static constexpr int kVariants = 6;

    void setProfile(Profile p) {
        if (p == profile_ && built_) return;
        profile_ = p;
        built_ = true;
        for (int kind = 0; kind < 4; ++kind) {
            const bool down = (kind & 1) == 0;
            const bool wide = (kind & 2) != 0;
            for (int v = 0; v < kVariants; ++v) {
                clips_[kind * kVariants + v] = p == Profile::Off
                    ? nullptr
                    : std::make_shared<const Clip>(synthesize(p, down, wide, static_cast<uint32_t>(v + 1)));
            }
        }
    }
    Profile profile() const { return profile_; }

    // Variants rotate (with a little skip) rather than repeat back to back.
    ClipPtr pick(bool down, bool wide) {
        if (profile_ == Profile::Off) return nullptr;
        counter_ = counter_ * 1103515245u + 12345u;
        const int kind = (down ? 0 : 1) + (wide ? 2 : 0);
        return clips_[kind * kVariants + static_cast<int>((counter_ >> 16) % kVariants)];
    }

private:
    Profile profile_ = Profile::Off;
    bool built_ = false;
    uint32_t counter_ = 1;
    std::array<ClipPtr, 4 * kVariants> clips_{};
};

// Continuous procedural cat purr generator (velvety low-passed noise + ~25 Hz laryngeal rumble
// shaped by a natural ~2.45 s inhale/exhale breathing cycle). Audio-thread safe when called
// under the owning mixer mutex.
class PurrSynth {
public:
    void setState(float targetLevel, float volumeGain) {
        target_ = std::clamp(targetLevel, 0.0f, 1.0f);
        gain_ = std::max(0.0f, volumeGain);
        if (gain_ <= 1e-5f) previewRemaining_ = 0;
    }

    void triggerPreview(float volumeGain) {
        gain_ = std::max(0.0f, volumeGain);
        if (gain_ > 1e-5f) previewRemaining_ = kSampleRate * 18 / 10;
        else previewRemaining_ = 0;
    }

    bool isActive() const {
        const bool wantOutput = (target_ * gain_ > 1e-5f) || (previewRemaining_ > 0 && gain_ > 1e-5f);
        return wantOutput || env_ > 1e-4f;
    }

    bool renderAdd(float* out, int frames) {
        if (!isActive()) {
            if (previewRemaining_ > 0) {
                previewRemaining_ = std::max(0, previewRemaining_ - frames);
            }
            return false;
        }
        constexpr float kPi = 3.14159265f;
        constexpr float kTwoPi = 6.28318530f;
        constexpr float kSr = static_cast<float>(kSampleRate);
        constexpr float kAttack = 1.0f / (0.28f * kSr);
        constexpr float kRelease = 1.0f / (0.22f * kSr);
        constexpr float kBreathInc = 1.0f / (2.45f * kSr);
        constexpr float kAlphaHp = 1.0f - 0.9950f;  // ~38 Hz DC blocker on airway noise
        constexpr float kAlphaLpExhale = 0.030f;    // ~235 Hz soft airway warmth
        constexpr float kAlphaLpInhale = 0.048f;    // ~375 Hz gentle breathiness

        bool wrote = false;
        for (int i = 0; i < frames; ++i) {
            float desired = target_;
            if (previewRemaining_ > 0) {
                const float fade = std::min(1.0f, static_cast<float>(previewRemaining_) / (0.25f * kSr));
                desired = std::max(desired, 0.92f * fade);
                --previewRemaining_;
            }
            const float step = desired * gain_;
            if (step > env_) env_ = std::min(step, env_ + kAttack);
            else env_ = std::max(step, env_ - kRelease);

            if (env_ <= 1e-5f) continue;

            breathPhase_ += kBreathInc;
            if (breathPhase_ >= 1.0f) breathPhase_ -= 1.0f;

            // Asymmetric breathing cycle: inhale (0..0.46), brief turn, deeper exhale (0.52..0.95).
            float breathEnv = 0.14f;
            float purrHz = 25.5f;
            float lpAlpha = kAlphaLpInhale;
            float noiseWeight = 0.72f;
            if (breathPhase_ < 0.46f) {
                const float u = breathPhase_ / 0.46f;
                const float s = std::sin(kPi * u);
                breathEnv = 0.16f + 0.74f * std::pow(s, 0.85f);
                purrHz = 26.2f + 0.8f * std::sin(kTwoPi * u);
                lpAlpha = kAlphaLpInhale;
                noiseWeight = 0.76f;
            } else if (breathPhase_ < 0.52f) {
                breathEnv = 0.16f;
                purrHz = 24.5f;
            } else if (breathPhase_ < 0.95f) {
                const float u = (breathPhase_ - 0.52f) / 0.43f;
                const float s = std::sin(kPi * u);
                breathEnv = 0.18f + 0.82f * std::pow(s, 0.75f);
                purrHz = 23.6f - 0.6f * u;
                lpAlpha = kAlphaLpExhale;
                noiseWeight = 0.64f;
            }

            // Subtle pitch drift keeps continuous white noise from sounding mechanical.
            lfoPhase_ += 0.37f / kSr;
            if (lfoPhase_ >= 1.0f) lfoPhase_ -= 1.0f;
            purrHz += 0.45f * std::sin(kTwoPi * lfoPhase_);

            purrPhase_ += purrHz / kSr;
            if (purrPhase_ >= 1.0f) purrPhase_ -= 1.0f;

            const float th = kTwoPi * purrPhase_;
            const float harmonic = 0.48f * std::sin(th) + 0.32f * std::sin(2.0f * th + 0.2f)
                                 + 0.14f * std::sin(3.0f * th + 0.4f);
            const float pulseMod = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(th));

            // Two-stage low-passed white noise -> smooth velvety chest / throat air noise.
            const float white = rng_.bipolar();
            lp1_ += lpAlpha * (white - lp1_);
            lp2_ += lpAlpha * (lp1_ - lp2_);
            hp_ += kAlphaHp * (lp2_ - hp_);
            const float airwayNoise = (lp2_ - hp_) * 3.8f;

            const float sample = (harmonic * 0.14f + airwayNoise * noiseWeight * pulseMod * 0.18f)
                               * breathEnv * env_;
            out[i] += sample;
            wrote = true;
        }
        return wrote;
    }

private:
    detail::Rng rng_{0x50555252u};
    float target_ = 0.0f;
    float gain_ = 0.0f;
    float env_ = 0.0f;
    float breathPhase_ = 0.08f;
    float purrPhase_ = 0.0f;
    float lfoPhase_ = 0.0f;
    float lp1_ = 0.0f;
    float lp2_ = 0.0f;
    float hp_ = 0.0f;
    int previewRemaining_ = 0;
};

// Voices currently sounding + optional continuous purr generator. trigger() / setPurr() run on
// the UI / input thread, render() on the audio thread.
class KeySoundMixer {
public:
    static constexpr size_t kMaxVoices = 24;

    void trigger(ClipPtr clip, float gain) {
        if (!clip || clip->samples.empty() || gain <= 0.0f) return;
        std::lock_guard<std::mutex> lock(mutex_);
        if (voices_.size() >= kMaxVoices) voices_.erase(voices_.begin());  // drop the oldest
        voices_.push_back({std::move(clip), 0, gain});
    }

    void setPurr(float targetLevel, float volumeGain) {
        std::lock_guard<std::mutex> lock(mutex_);
        purr_.setState(targetLevel, volumeGain);
    }

    void triggerPurrPreview(float volumeGain) {
        std::lock_guard<std::mutex> lock(mutex_);
        purr_.triggerPreview(volumeGain);
    }

    bool idle() {
        std::lock_guard<std::mutex> lock(mutex_);
        return voices_.empty() && !purr_.isActive();
    }

    void clearVoices() {
        std::lock_guard<std::mutex> lock(mutex_);
        voices_.clear();
    }

    // Mix `frames` mono samples into `out` (overwrites). Returns true if anything sounded.
    bool render(float* out, int frames) {
        std::fill(out, out + frames, 0.0f);
        std::lock_guard<std::mutex> lock(mutex_);
        const bool hadVoices = !voices_.empty();
        const bool hasPurr = purr_.isActive();
        if (!hadVoices && !hasPurr) return false;
        for (auto& v : voices_) {
            const auto& s = v.clip->samples;
            const size_t n = std::min<size_t>(static_cast<size_t>(frames), s.size() - v.pos);
            for (size_t i = 0; i < n; ++i) out[i] += s[v.pos + i] * v.gain;
            v.pos += n;
        }
        voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                                     [](const Voice& v) { return v.pos >= v.clip->samples.size(); }),
                      voices_.end());
        const bool purrWrote = hasPurr && purr_.renderAdd(out, frames);
        if (!hadVoices && !purrWrote) return false;
        // Soft limiter: transparent for a single key, never past full scale for a burst.
        for (int i = 0; i < frames; ++i) out[i] = std::tanh(out[i]);
        return true;
    }

    void renderS16(int16_t* out, int frames) {
        scratch_.resize(static_cast<size_t>(frames));
        render(scratch_.data(), frames);
        for (int i = 0; i < frames; ++i) {
            const float x = std::clamp(scratch_[static_cast<size_t>(i)], -1.0f, 1.0f);
            out[i] = static_cast<int16_t>(std::lround(x * 32767.0f));
        }
    }

private:
    struct Voice {
        ClipPtr clip;
        size_t pos;
        float gain;
    };
    std::mutex mutex_;
    std::vector<Voice> voices_;
    PurrSynth purr_;
    std::vector<float> scratch_;  // audio thread only
};

// Volume slider (0..100) to linear gain; perceptual curve so 50 is clearly "half".
inline float volumeGain(int volume) {
    const float v = std::clamp(volume, 0, 100) / 100.0f;
    return v * v;
}

}  // namespace keysound
