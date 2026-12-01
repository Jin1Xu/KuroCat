import Foundation
import AVFoundation
import os

// Optional mechanical-keyboard sounds — macOS port of shared/KeySound.hpp (Windows / Linux).
// Keep the synthesis recipe in sync with that header.

/// Persisted as an Int ("KuroCat.KeySoundProfile"); keep the raw values stable.
enum KeySoundProfile: Int, CaseIterable {
    case off = 0, linear, tactile, clicky, mahjong
}

/// Persisted as an Int ("KuroCat.PurrMode"); keep the raw values stable.
enum PurrMode: Int, CaseIterable {
    case off = 0, petOrSleep = 1, always = 2
}

private struct KeySoundRng {
    var state: UInt32
    init(_ seed: UInt32) { state = seed &* 2654435761 &+ 1 }
    mutating func uniform() -> Float {
        state = state &* 1664525 &+ 1013904223
        return Float((state >> 8) & 0xFFFFFF) / Float(0xFFFFFF)
    }
    mutating func bipolar() -> Float { uniform() * 2 - 1 }
}

/// Damped modal resonance oscillator with smooth attack:
///   y(t) = amp * (1 - exp(-t / attack)) * exp(-t / tau) * sin(2*pi*freq*t)
private struct KeySoundMode {
    let at, freq, amp, tau, attack: Float
    init(_ at: Float, _ freq: Float, _ amp: Float, _ tau: Float, _ attack: Float) {
        self.at = at; self.freq = freq; self.amp = amp; self.tau = tau; self.attack = attack
    }
}

/// Short band-limited impact micro-transient (0.3-0.8 ms, not full-tail white noise).
private struct KeySoundImpact {
    let at, amp, lowHz, highHz, tau: Float
    init(_ at: Float, _ amp: Float, _ lowHz: Float, _ highHz: Float, _ tau: Float) {
        self.at = at; self.amp = amp; self.lowHz = lowHz; self.highHz = highHz; self.tau = tau
    }
}

enum KeySoundSynth {
    static let sampleRate = 48000

    private static func addMode(_ out: inout [Float], _ m: KeySoundMode) {
        guard m.amp > 0, m.freq > 0, m.tau > 0 else { return }
        let sr = Float(sampleRate)
        let start = Int(m.at * sr)
        guard start < out.count else { return }
        let invTau = 1 / m.tau
        let invAtk: Float = m.attack > 1e-6 ? (1 / m.attack) : 0
        let omega = 2 * Float.pi * m.freq
        for i in start..<out.count {
            let t = Float(i - start) / sr
            let decay = exp(-t * invTau)
            if decay < 1e-4 { break }
            let atk: Float = invAtk > 0 ? (1 - exp(-t * invAtk)) : 1
            out[i] += m.amp * atk * decay * sin(omega * t)
        }
    }

    private static func addImpact(_ out: inout [Float], _ imp: KeySoundImpact, _ rng: inout KeySoundRng) {
        guard imp.amp > 0, imp.tau > 0 else { return }
        let sr = Float(sampleRate)
        let start = Int(imp.at * sr)
        guard start < out.count else { return }
        let aLow = 1 - exp(-2 * Float.pi * imp.lowHz / sr)
        let aHigh: Float = imp.highHz > 0 ? (1 - exp(-2 * Float.pi * imp.highHz / sr)) : 0
        let invTau = 1 / imp.tau
        var lp: Float = 0
        var hpState: Float = 0
        for i in start..<out.count {
            let t = Float(i - start) / sr
            let env = exp(-t * invTau)
            if env < 1e-4 { break }
            lp += aLow * (rng.bipolar() - lp)
            var x = lp
            if aHigh > 0 {
                hpState += aHigh * (x - hpState)
                x -= hpState
            }
            out[i] += imp.amp * env * x
        }
    }

    /// One press (down) or release (up) clip using damped modal cavity synthesis and
    /// ceiling-only gain (no upward peak normalization that would boost noise floor).
    /// `wide` = space / enter / shift / backspace / caps lock.
    static func synthesize(_ profile: KeySoundProfile, down: Bool, wide: Bool, seed: UInt32) -> [Float] {
        if profile == .off { return [] }
        let rngSeed = seed &* 4 &+ (down ? 0 : 1) &+ (wide ? 2 : 0) &+ UInt32(profile.rawValue) &* 977
        var rng = KeySoundRng(rngSeed)
        let pitchJitter: Float = (profile == .mahjong) ? 0.028 : 0.035
        let pitch = (1 + pitchJitter * rng.bipolar()) * (wide ? 0.88 : 1.0)
        let level = (1 + 0.06 * rng.bipolar()) * (wide ? 0.95 : 1.0)
        let duration: Float = down ? (wide ? 0.085 : 0.075) : (wide ? 0.065 : 0.055)
        var out = [Float](repeating: 0, count: Int(duration * Float(sampleRate)))

        let relAmp: Float = down ? 1.0 : 0.45
        let relFreq: Float = down ? 1.0 : 1.08
        let relTau: Float = down ? 1.0 : 0.55
        let fScale = pitch * relFreq

        var modes: [KeySoundMode] = []
        var impacts: [KeySoundImpact] = []

        switch profile {
        case .linear:   // muted, warm low-mid thud
            modes.append(KeySoundMode(0.000, 190 * fScale, 0.30 * relAmp, 0.018 * relTau, 0.00030))
            modes.append(KeySoundMode(0.000, 420 * fScale, 0.10 * relAmp, 0.009 * relTau, 0.00030))
            modes.append(KeySoundMode(0.000, 900 * fScale, 0.025 * relAmp, 0.003 * relTau, 0.00030))
            impacts.append(KeySoundImpact(0.000, 0.015 * (down ? 1.0 : 0.45), 1200 * pitch, 0, 0.0008 * relTau))
        case .tactile:  // distinct woody mid-frequency bump, then clean bottom-out
            if down {
                modes.append(KeySoundMode(0.000, 720 * fScale, 0.18, 0.005, 0.00015))
                modes.append(KeySoundMode(0.000, 1250 * fScale, 0.07, 0.003, 0.00015))
                impacts.append(KeySoundImpact(0.000, 0.020, 2600 * pitch, 500, 0.0006))
                modes.append(KeySoundMode(0.006, 310 * fScale, 0.24, 0.012, 0.00020))
                modes.append(KeySoundMode(0.006, 950 * fScale, 0.09, 0.006, 0.00020))
                impacts.append(KeySoundImpact(0.006, 0.012, 1800 * pitch, 200, 0.0005))
            } else {
                modes.append(KeySoundMode(0.000, 310 * fScale, 0.24 * relAmp, 0.012 * relTau, 0.00020))
                modes.append(KeySoundMode(0.000, 780 * fScale, 0.12 * relAmp, 0.005 * relTau, 0.00018))
                impacts.append(KeySoundImpact(0.000, 0.009, 2200 * pitch, 400, 0.0005))
            }
        case .clicky:   // crisp metallic click modes, no harsh 9 kHz broadband hiss
            if down {
                modes.append(KeySoundMode(0.000, 2900 * fScale, 0.22, 0.0020, 0.00008))
                modes.append(KeySoundMode(0.000, 4700 * fScale, 0.11, 0.0012, 0.00008))
                impacts.append(KeySoundImpact(0.000, 0.028, 6500 * pitch, 1800, 0.0004))
                modes.append(KeySoundMode(0.008, 260 * fScale, 0.24, 0.010, 0.00018))
                modes.append(KeySoundMode(0.008, 760 * fScale, 0.08, 0.004, 0.00018))
                impacts.append(KeySoundImpact(0.008, 0.014, 2200 * pitch, 0, 0.0005))
            } else {
                modes.append(KeySoundMode(0.000, 2900 * fScale, 0.22 * relAmp, 0.0020 * relTau, 0.00008))
                modes.append(KeySoundMode(0.000, 4700 * fScale, 0.11 * relAmp, 0.0012 * relTau, 0.00008))
                modes.append(KeySoundMode(0.004, 260 * fScale, 0.18 * relAmp, 0.010 * relTau, 0.00018))
                impacts.append(KeySoundImpact(0.000, 0.012, 5800 * pitch, 1800, 0.00035))
            }
        case .mahjong:  // hollow resonant PBT/POM marbly tile clack, near-zero broadband noise
            let cavityShift = 1 + 0.04 * rng.bipolar()
            let mainHz = max(650, min(950, 780 * cavityShift)) * fScale
            let warmHz = max(280, min(360, 320 * cavityShift)) * fScale
            modes.append(KeySoundMode(0.000, mainHz, 0.28 * relAmp, 0.012 * relTau, 0.00015))
            modes.append(KeySoundMode(0.000, warmHz, 0.18 * relAmp, 0.018 * relTau, 0.00015))
            modes.append(KeySoundMode(0.000, 1450 * fScale, 0.055 * relAmp, 0.004 * relTau, 0.00015))
            impacts.append(KeySoundImpact(0.000, 0.0025 * (down ? 1.0 : 0.45), 2400 * pitch, 400, 0.0003))
        case .off:
            break
        }

        for m in modes { addMode(&out, m) }
        for imp in impacts { addImpact(&out, imp, &rng) }

        var rawPeak: Float = 1e-6
        for s in out { rawPeak = max(rawPeak, abs(s)) }
        let baseGain: Float = 0.95 * level
        let ceiling: Float = down ? 0.36 : 0.18
        let gain = baseGain * min(1, ceiling / max(1e-6, baseGain * rawPeak))
        // Short ~4 ms fade-out so clips never end on a click.
        let fade = min(out.count, sampleRate / 250)
        for i in 0..<out.count {
            var g = gain
            let left = out.count - i
            if left < fade { g *= Float(left) / Float(fade) }
            out[i] *= g
        }
        return out
    }

    /// Volume slider (0...100) to linear gain; perceptual curve so 50 is clearly "half".
    static func volumeGain(_ volume: Int) -> Float {
        let v = Float(max(0, min(100, volume))) / 100
        return v * v
    }

    /// Unified mood -> normalized purr intensity [0, 1] shared across platforms.
    /// Petting or sleeping drives cozy purring; anger or dizziness always stops it.
    static func purrTargetLevel(mode: PurrMode, petIntensity: Float, sleepiness: Float,
                                lieIntensity: Float, angerIntensity: Float,
                                dizzyIntensity: Float, scruffDizzyIntensity: Float) -> Float {
        if mode == .off { return 0 }
        if angerIntensity > 0.08 || max(dizzyIntensity, scruffDizzyIntensity) > 0.08 {
            return 0
        }
        let pet = max(0, min(1, (petIntensity - 0.10) / 0.55))
        let sleep = max(max(0, min(1, (sleepiness - 0.50) / 0.40)) * 0.85,
                        max(0, min(1, lieIntensity)))
        let cozy = max(pet, sleep)
        if mode == .petOrSleep { return cozy }
        return 0.58 + 0.42 * cozy
    }
}

/// Continuous procedural cat purr generator (matching shared/KeySound.hpp PurrSynth).
private struct PurrSynth {
    private var rng = KeySoundRng(0x50555252)
    private var target: Float = 0
    private var gain: Float = 0
    private var env: Float = 0
    private var breathPhase: Float = 0.08
    private var purrPhase: Float = 0
    private var lfoPhase: Float = 0
    private var lp1: Float = 0
    private var lp2: Float = 0
    private var hp: Float = 0
    private var previewRemaining: Int = 0

    mutating func setState(targetLevel: Float, volumeGain: Float) {
        target = max(0, min(1, targetLevel))
        gain = max(0, volumeGain)
        if gain <= 1e-5 { previewRemaining = 0 }
    }

    mutating func triggerPreview(volumeGain: Float) {
        gain = max(0, volumeGain)
        if gain > 1e-5 { previewRemaining = KeySoundSynth.sampleRate * 18 / 10 }
        else { previewRemaining = 0 }
    }

    var isActive: Bool {
        let wantOutput = (target * gain > 1e-5) || (previewRemaining > 0 && gain > 1e-5)
        return wantOutput || env > 1e-4
    }

    mutating func renderAdd(into out: UnsafeMutablePointer<Float>, frames: Int) -> Bool {
        if !isActive {
            if previewRemaining > 0 { previewRemaining = max(0, previewRemaining - frames) }
            return false
        }
        let pi = Float.pi
        let twoPi = Float.pi * 2
        let sr = Float(KeySoundSynth.sampleRate)
        let attack = 1 / (0.28 * sr)
        let release = 1 / (0.22 * sr)
        let breathInc = 1 / (2.45 * sr)
        let alphaHp: Float = 1 - 0.9950
        let alphaLpExhale: Float = 0.030
        let alphaLpInhale: Float = 0.048

        var wrote = false
        for i in 0..<frames {
            var desired = target
            if previewRemaining > 0 {
                let fade = min(1, Float(previewRemaining) / (0.25 * sr))
                desired = max(desired, 0.92 * fade)
                previewRemaining -= 1
            }
            let step = desired * gain
            if step > env { env = min(step, env + attack) }
            else { env = max(step, env - release) }

            if env <= 1e-5 { continue }

            breathPhase += breathInc
            if breathPhase >= 1 { breathPhase -= 1 }

            var breathEnv: Float = 0.14
            var purrHz: Float = 25.5
            var lpAlpha = alphaLpInhale
            var noiseWeight: Float = 0.72
            if breathPhase < 0.46 {
                let u = breathPhase / 0.46
                let s = sin(pi * u)
                breathEnv = 0.16 + 0.74 * pow(s, 0.85)
                purrHz = 26.2 + 0.8 * sin(twoPi * u)
                lpAlpha = alphaLpInhale
                noiseWeight = 0.76
            } else if breathPhase < 0.52 {
                breathEnv = 0.16
                purrHz = 24.5
            } else if breathPhase < 0.95 {
                let u = (breathPhase - 0.52) / 0.43
                let s = sin(pi * u)
                breathEnv = 0.18 + 0.82 * pow(s, 0.75)
                purrHz = 23.6 - 0.6 * u
                lpAlpha = alphaLpExhale
                noiseWeight = 0.64
            }

            lfoPhase += 0.37 / sr
            if lfoPhase >= 1 { lfoPhase -= 1 }
            purrHz += 0.45 * sin(twoPi * lfoPhase)

            purrPhase += purrHz / sr
            if purrPhase >= 1 { purrPhase -= 1 }

            let th = twoPi * purrPhase
            let harmonic = 0.48 * sin(th) + 0.32 * sin(2 * th + 0.2) + 0.14 * sin(3 * th + 0.4)
            let pulseMod = 0.45 + 0.55 * (0.5 + 0.5 * sin(th))

            let white = rng.bipolar()
            lp1 += lpAlpha * (white - lp1)
            lp2 += lpAlpha * (lp1 - lp2)
            hp += alphaHp * (lp2 - hp)
            let airwayNoise = (lp2 - hp) * 3.8

            out[i] += (harmonic * 0.14 + airwayNoise * noiseWeight * pulseMod * 0.18) * breathEnv * env
            wrote = true
        }
        return wrote
    }
}

/// Plays the key sounds and optional cat purr through AVAudioEngine. Call from the main thread;
/// the render block runs on the audio thread and only touches `voices` / `purr` under `lock`.
final class KeySoundEngine {
    static let shared = KeySoundEngine()

    private static let variants = 6
    private static let maxVoices = 24

    private struct Voice {
        let samples: [Float]
        var pos: Int
        let gain: Float
    }

    private var profile: KeySoundProfile = .off
    private var gain: Float = 0
    private var clips: [[Float]] = []
    private var counter: UInt32 = 1

    private var purrMode: PurrMode = .petOrSleep
    private var purrGain: Float = KeySoundSynth.volumeGain(55)
    private var lastPurrTarget: Float = 0

    private let lock: UnsafeMutablePointer<os_unfair_lock> = {
        let p = UnsafeMutablePointer<os_unfair_lock>.allocate(capacity: 1)
        p.initialize(to: os_unfair_lock())
        return p
    }()
    private var voices: [Voice] = []
    private var purr = PurrSynth()

    private var engine: AVAudioEngine?
    private var stopWork: DispatchWorkItem?

    private init() {}

    /// Switch type (KeySoundProfile raw value) and volume (0...100) from settings.
    func configure(profile rawProfile: Int, volume: Int) {
        let p = KeySoundProfile(rawValue: rawProfile) ?? .off
        gain = KeySoundSynth.volumeGain(volume)
        guard p != profile || (p != .off && clips.isEmpty) else { return }
        profile = p
        if p == .off {
            clips = []
            os_unfair_lock_lock(lock)
            voices.removeAll()
            let idle = !purr.isActive
            os_unfair_lock_unlock(lock)
            if idle { scheduleStop() }
            return
        }
        var built: [[Float]] = []
        for kind in 0..<4 {
            let down = (kind & 1) == 0
            let wide = (kind & 2) != 0
            for v in 0..<Self.variants {
                built.append(KeySoundSynth.synthesize(p, down: down, wide: wide, seed: UInt32(v + 1)))
            }
        }
        clips = built
    }

    /// Purring mode (PurrMode raw value) and volume (0...100) from settings.
    func configurePurr(mode rawMode: Int, volume: Int) {
        purrMode = PurrMode(rawValue: rawMode) ?? .petOrSleep
        purrGain = KeySoundSynth.volumeGain(volume)
        if purrMode == .off { lastPurrTarget = 0 }
        let target = (purrMode == .off) ? Float(0) : lastPurrTarget
        os_unfair_lock_lock(lock)
        purr.setState(targetLevel: target, volumeGain: purrGain)
        let active = purr.isActive || !voices.isEmpty
        os_unfair_lock_unlock(lock)
        if active && target * purrGain > 1e-5 {
            stopWork?.cancel()
            stopWork = nil
            startEngineIfNeeded()
        } else if engine?.isRunning == true && stopWork == nil {
            scheduleStop()
        }
    }

    /// Update continuous purr state from current cat mood values.
    func updatePurrMood(petIntensity: Float, sleepiness: Float, lieIntensity: Float,
                        angerIntensity: Float, dizzyIntensity: Float, scruffDizzyIntensity: Float) {
        let target = KeySoundSynth.purrTargetLevel(
            mode: purrMode, petIntensity: petIntensity, sleepiness: sleepiness,
            lieIntensity: lieIntensity, angerIntensity: angerIntensity,
            dizzyIntensity: dizzyIntensity, scruffDizzyIntensity: scruffDizzyIntensity
        )
        lastPurrTarget = target
        os_unfair_lock_lock(lock)
        purr.setState(targetLevel: target, volumeGain: purrGain)
        let active = purr.isActive || !voices.isEmpty
        os_unfair_lock_unlock(lock)
        let wantPurr = target * purrGain > 1e-5
        if wantPurr {
            stopWork?.cancel()
            stopWork = nil
            startEngineIfNeeded()
        } else if !active && engine?.isRunning == true && stopWork == nil {
            scheduleStop()
        } else if active && !wantPurr && engine?.isRunning == true && stopWork == nil {
            // Let fade-out finish (~220ms) before the 2.0s idle timer checks again.
            scheduleStop()
        }
    }

    /// Short ~1.8 s warm preview purr used when the user changes purr mode or volume in settings.
    func previewPurr() {
        guard purrMode != .off, purrGain > 1e-5 else { return }
        os_unfair_lock_lock(lock)
        purr.triggerPreview(volumeGain: purrGain)
        os_unfair_lock_unlock(lock)
        stopWork?.cancel()
        startEngineIfNeeded()
        scheduleStop()
    }

    func keyDown(wide: Bool) { play(down: true, wide: wide) }
    func keyUp(wide: Bool) { play(down: false, wide: wide) }

    /// Short press + release, used when the user picks a switch type or volume in settings.
    func preview() {
        play(down: true, wide: false)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.09) { [weak self] in
            self?.play(down: false, wide: false)
        }
    }

    static func isWide(_ key: PhysicalKey) -> Bool {
        switch key {
        case .space, .enter, .backspace, .leftShift, .rightShift, .capsLock: return true
        default: return false
        }
    }

    private func play(down: Bool, wide: Bool) {
        guard profile != .off, !clips.isEmpty, gain > 0 else { return }
        counter = counter &* 1103515245 &+ 12345
        let kind = (down ? 0 : 1) + (wide ? 2 : 0)
        let clip = clips[kind * Self.variants + Int((counter >> 16) % UInt32(Self.variants))]
        os_unfair_lock_lock(lock)
        if voices.count >= Self.maxVoices { voices.removeFirst() }  // drop the oldest
        voices.append(Voice(samples: clip, pos: 0, gain: gain))
        os_unfair_lock_unlock(lock)
        stopWork?.cancel()
        startEngineIfNeeded()
        scheduleStop()
    }

    private func startEngineIfNeeded() {
        if let running = engine, running.isRunning { return }
        let audio = engine ?? makeEngine()
        engine = audio
        do {
            try audio.start()
        } catch {
            // No usable output device right now; try again on the next trigger.
            self.engine = nil
        }
    }

    private func makeEngine() -> AVAudioEngine {
        let engine = AVAudioEngine()
        let format = AVAudioFormat(standardFormatWithSampleRate: Double(KeySoundSynth.sampleRate), channels: 1)!
        let source = AVAudioSourceNode(format: format) { [weak self] isSilence, _, frameCount, bufferList -> OSStatus in
            let buffers = UnsafeMutableAudioBufferListPointer(bufferList)
            let frames = Int(frameCount)
            guard let self, let first = buffers.first, let data = first.mData else {
                isSilence.pointee = true
                return noErr
            }
            let out = data.assumingMemoryBound(to: Float.self)
            let sounded = self.render(into: out, frames: frames)
            // Mono format, but copy to any extra buffers the graph hands us.
            for b in buffers.dropFirst() {
                if let d = b.mData { d.copyMemory(from: data, byteCount: frames * MemoryLayout<Float>.size) }
            }
            isSilence.pointee = ObjCBool(!sounded)
            return noErr
        }
        engine.attach(source)
        engine.connect(source, to: engine.mainMixerNode, format: format)
        engine.prepare()
        return engine
    }

    /// Audio thread: mix the active voices + continuous purr into `out` (overwrites). True if anything sounded.
    private func render(into out: UnsafeMutablePointer<Float>, frames: Int) -> Bool {
        out.initialize(repeating: 0, count: frames)
        os_unfair_lock_lock(lock)
        defer { os_unfair_lock_unlock(lock) }
        let hadVoices = !voices.isEmpty
        let hasPurr = purr.isActive
        if !hadVoices && !hasPurr { return false }
        for i in voices.indices {
            let base = voices[i].pos
            let n = max(0, min(frames, voices[i].samples.count - base))
            let g = voices[i].gain
            let samples = voices[i].samples
            samples.withUnsafeBufferPointer { s in
                for j in 0..<n { out[j] += s[base + j] * g }
            }
            voices[i].pos = base + n
        }
        voices.removeAll { $0.pos >= $0.samples.count }
        let purrWrote = hasPurr && purr.renderAdd(into: out, frames: frames)
        if !hadVoices && !purrWrote { return false }
        // Soft limiter: transparent for a single key, never past full scale for a burst.
        for j in 0..<frames { out[j] = tanh(out[j]) }
        return true
    }

    /// Release the audio device ~2 s after the last sound so nothing stays open while idle.
    private func scheduleStop() {
        stopWork?.cancel()
        var work: DispatchWorkItem!
        work = DispatchWorkItem { [weak self] in
            guard let self, self.stopWork === work else { return }
            self.stopWork = nil
            os_unfair_lock_lock(self.lock)
            let busy = !self.voices.isEmpty || self.purr.isActive
            os_unfair_lock_unlock(self.lock)
            if busy {
                self.scheduleStop()
            } else {
                self.stopEngine()
            }
        }
        stopWork = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.0, execute: work)
    }

    private func stopEngine() {
        stopWork?.cancel()
        stopWork = nil
        engine?.stop()
        os_unfair_lock_lock(lock)
        voices.removeAll()
        os_unfair_lock_unlock(lock)
    }
}
