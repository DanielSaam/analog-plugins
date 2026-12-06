#pragma once

// Analog-style synthesizer voice and engine for SubVolt.
//
// One voice:
//   OSC 1 + OSC 2 (saw, square, triangle, sine; band-limited with PolyBLEP) + SUB (one octave
//   below OSC 1, sine or square) + white noise
//     -> 4-pole transistor-ladder lowpass (24 dB/oct, zero-delay feedback, tanh drive at the
//        input of the ladder, so resonance and drive saturate like the circuit and the filter
//        self-oscillates cleanly at full resonance; part of the bass that resonance takes away
//        is given back, so 808s stay heavy)
//     -> VCA with an amp envelope and velocity.
//
// Both envelopes are RC-shaped like analog ones: the attack charges towards an overshoot target
// and stops at full level (so it reaches 1 at exactly the attack time), decay and release fall
// exponentially (the time is to 1 % = -40 dB). A new note starts the envelope from where it is,
// so retriggering never clicks.
//
// Drift: every voice has slow random movement of each oscillator's pitch and of its filter
// cutoff, plus a small fixed tuning offset of its own, like voice cards that are never quite
// matched. At 0 it is off and the synth is exactly in tune.
//
// The engine handles MIDI (sample accurate: call the note functions between samples), mono
// (last-note priority, legato glide without retrigger, notes held underneath come back) and
// poly (8 voices, same note reuses its voice, then free voices, then the quietest released
// one, then the oldest), pitch bend, mod wheel (adds vibrato), sustain pedal, glide and one
// global LFO (free or set to a phase by the host's tempo).
//
// The engine renders a mono signal at whatever rate it is prepared with. The plugin runs it
// at 2x and downsamples, which takes care of what PolyBLEP and the filter drive leave above
// the audio band. Plain C++ without JUCE, so it can be measured in tests/.

#include "Doubler.h" // DriftNoise
#include "Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace analog::dsp
{

/** tanh, Pade approximation (max error about 1e-4 below |x| = 5, exactly +-1 beyond). */
inline float fastTanh (float x) noexcept
{
    if (x > 4.97f)
        return 1.0f;
    if (x < -4.97f)
        return -1.0f;
    const float x2 = x * x;
    const float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return a / b;
}

/** Frequency of a (fractional) MIDI note, A4 = 69 = 440 Hz. */
inline float noteToHz (float note) noexcept
{
    return 440.0f * std::exp2 ((note - 69.0f) / 12.0f);
}

//==============================================================================
/** Band-limited oscillator: saw and square with PolyBLEP, triangle and sine. */
class SynthOscillator
{
public:
    enum class Wave
    {
        saw,
        square,
        triangle,
        sine
    };

    /** Sets the phase where this wave crosses zero (rising), so a note starts without a step. */
    void resetPhase (Wave w) noexcept
    {
        switch (w)
        {
            case Wave::saw: phase = 0.5; break;
            case Wave::triangle: phase = 0.25; break;
            case Wave::square:
            case Wave::sine: phase = 0.0; break;
        }
    }

    void setPhase (double p) noexcept { phase = p - std::floor (p); }
    double getPhase() const noexcept { return phase; }

    /** One sample of the wave at increment dt (frequency / sample rate, below 0.5), then advances. */
    float next (Wave w, double dt) noexcept
    {
        const double p = phase;
        float y = 0.0f;
        switch (w)
        {
            case Wave::saw:
                y = static_cast<float> (2.0 * p - 1.0 - blep (p, dt));
                break;
            case Wave::square:
            {
                double q = p + 0.5;
                q -= std::floor (q);
                y = static_cast<float> ((p < 0.5 ? 1.0 : -1.0) + blep (p, dt) - blep (q, dt));
                break;
            }
            case Wave::triangle:
                // Its harmonics fall at 12 dB/octave: aliasing is far below the saw's even naive.
                y = static_cast<float> (1.0 - 4.0 * std::abs (p - 0.5));
                break;
            case Wave::sine:
                y = static_cast<float> (std::sin (2.0 * pi * p));
                break;
        }
        phase += dt;
        if (phase >= 1.0)
            phase -= std::floor (phase);
        return y;
    }

    /** PolyBLEP residual for a unit step at phase 0 (two samples wide). */
    static double blep (double t, double dt) noexcept
    {
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0;
        }
        if (t > 1.0 - dt)
        {
            t = (t - 1.0) / dt;
            return t * t + t + t + 1.0;
        }
        return 0.0;
    }

private:
    double phase = 0.0;
};

//==============================================================================
/** 4-pole transistor-ladder lowpass, zero-delay feedback (Zavalishin's linear solution with a
    tanh at the ladder input). k = 0..4 is the feedback (4 = edge of self-oscillation). */
class LadderFilter
{
public:
    static constexpr float maxFeedback = 4.2f;      // resonance 100 % (just past self-oscillation)
    static constexpr float bassCompensation = 0.5f; // input gain 1 + 0.5 k: half of the lost bass back

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset() noexcept { s.fill (0.0f); }

    /** drive: gain into the tanh (1 = clean for small signals, the curve still rounds loud ones). */
    float process (float x, float cutoffHz, float k, float drive) noexcept
    {
        const float fc = std::clamp (cutoffHz, 8.0f, static_cast<float> (0.45 * sampleRate));
        const float g = std::tan (static_cast<float> (pi) * fc / static_cast<float> (sampleRate));
        const float G = g / (1.0f + g);
        const float G2 = G * G, G4 = G2 * G2;
        const float b = 1.0f / (1.0f + g); // state contribution of one stage

        // Linear estimate of the ladder output for this sample (all states, input x), then the
        // feedback through the nonlinearity.
        const float S = G * G2 * s[0] * b + G2 * s[1] * b + G * s[2] * b + s[3] * b;
        const float in = x * (1.0f + bassCompensation * k);
        const float y4 = (G4 * in + S) / (1.0f + k * G4);
        const float u = fastTanh (drive * (in - k * y4)) / drive;

        float v = u;
        for (auto& state : s)
        {
            const float w = (v - state) * G;
            const float y = w + state;
            state = y + w;
            v = y;
        }
        return v;
    }

    /** Magnitude of the linear filter (small signals, drive irrelevant), for tests. */
    double magnitudeAt (double hz, float cutoffHz, float k) const noexcept
    {
        const double g = std::tan (pi * std::min (static_cast<double> (cutoffHz), 0.45 * sampleRate) / sampleRate);
        const double w = std::tan (pi * hz / sampleRate) / g; // bilinear: prototype at the warped frequency
        // One pole 1/(1+s), s = jw; four in series with feedback k.
        const double re1 = 1.0 / (1.0 + w * w), im1 = -w / (1.0 + w * w);
        // (re1 + j im1)^4
        double re = 1.0, im = 0.0;
        for (int i = 0; i < 4; ++i)
        {
            const double r = re * re1 - im * im1;
            im = re * im1 + im * re1;
            re = r;
        }
        const double kk = static_cast<double> (k);
        const double dre = 1.0 + kk * re, dim = kk * im;
        const double num = (1.0 + static_cast<double> (bassCompensation) * kk) * std::sqrt (re * re + im * im);
        return num / std::sqrt (dre * dre + dim * dim);
    }

private:
    double sampleRate = 96000.0;
    std::array<float, 4> s {};
};

//==============================================================================
/** ADSR with RC-shaped segments. Times in ms: attack to full level, decay and release to 1 %. */
class AnalogEnvelope
{
public:
    static constexpr float attackTarget = 1.3f; // the attack charges towards this and stops at 1
    static constexpr float idleLevel = 1.0e-4f; // -80 dB: release ends here

    enum class Stage
    {
        idle,
        attack,
        decay,
        release
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        setTimes (attackMs, decayMs, sustain, releaseMs);
        reset();
    }

    void reset() noexcept
    {
        stage = Stage::idle;
        level = 0.0f;
    }

    void setTimes (float attack, float decay, float sustainLevel, float release) noexcept
    {
        attackMs = attack;
        decayMs = decay;
        sustain = std::clamp (sustainLevel, 0.0f, 1.0f);
        releaseMs = release;
        // Charging from 0 towards attackTarget reaches 1 after exactly attackMs.
        attackCoeff = coeffFor (attackMs, std::log (attackTarget / (attackTarget - 1.0f)));
        decayCoeff = coeffFor (decayMs, std::log (100.0f));
        releaseCoeff = coeffFor (releaseMs, std::log (100.0f));
    }

    /** Starts the attack from the current level (no reset to zero: no click when retriggered). */
    void noteOn() noexcept { stage = Stage::attack; }
    void noteOff() noexcept
    {
        if (stage != Stage::idle)
            stage = Stage::release;
    }

    float next() noexcept
    {
        switch (stage)
        {
            case Stage::idle:
                break;
            case Stage::attack:
                level = attackTarget + attackCoeff * (level - attackTarget);
                if (level >= 1.0f)
                {
                    level = 1.0f;
                    stage = Stage::decay;
                }
                break;
            case Stage::decay:
                level = sustain + decayCoeff * (level - sustain);
                break;
            case Stage::release:
                level *= releaseCoeff;
                if (level < idleLevel)
                {
                    level = 0.0f;
                    stage = Stage::idle;
                }
                break;
        }
        return level;
    }

    bool isActive() const noexcept { return stage != Stage::idle; }
    bool isReleasing() const noexcept { return stage == Stage::release; }
    Stage getStage() const noexcept { return stage; }
    float getLevel() const noexcept { return level; }

private:
    /** One-pole coefficient that covers `nats` of exponential distance in timeMs. */
    float coeffFor (float timeMs, float nats) const noexcept
    {
        const double samples = std::max (1.0, static_cast<double> (timeMs) * 0.001 * sampleRate);
        return static_cast<float> (std::exp (-static_cast<double> (nats) / samples));
    }

    double sampleRate = 48000.0;
    Stage stage = Stage::idle;
    float level = 0.0f;
    float attackMs = 1.0f, decayMs = 300.0f, sustain = 1.0f, releaseMs = 200.0f;
    float attackCoeff = 0.0f, decayCoeff = 0.0f, releaseCoeff = 0.0f;
};

//==============================================================================
/** The modulation LFO: sine, triangle, saw (falling), square, sample & hold; output -1..+1. */
class SynthLfo
{
public:
    enum class Wave
    {
        sine,
        triangle,
        saw,
        square,
        sampleHold
    };

    void prepare (double newSampleRate) noexcept { sampleRate = newSampleRate; reset(); }

    void reset() noexcept
    {
        phase = 0.0;
        rng = 0x2545f491u;
        held = 0.0f;
    }

    void setRate (float hz) noexcept { increment = static_cast<double> (std::max (0.0f, hz)) / sampleRate; }
    void setWave (Wave w) noexcept { wave = w; }

    /** Jumps to a phase (0..1), e.g. one derived from the host's song position. */
    void setPhase (double p) noexcept
    {
        const double q = p - std::floor (p);
        if (q < phase && wave == Wave::sampleHold)
            held = random();
        phase = q;
    }
    double getPhase() const noexcept { return phase; }

    float next() noexcept
    {
        const double p = phase;
        float y = 0.0f;
        switch (wave)
        {
            case Wave::sine: y = static_cast<float> (std::sin (2.0 * pi * p)); break;
            case Wave::triangle: y = static_cast<float> (p < 0.25 ? 4.0 * p : p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); break;
            case Wave::saw: y = static_cast<float> (1.0 - 2.0 * p); break;
            case Wave::square: y = p < 0.5 ? 1.0f : -1.0f; break;
            case Wave::sampleHold: y = held; break;
        }
        phase += increment;
        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            held = random();
        }
        return y;
    }

private:
    float random() noexcept
    {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return static_cast<float> (rng) * (2.0f / 4294967296.0f) - 1.0f;
    }

    double sampleRate = 48000.0, phase = 0.0, increment = 0.0;
    Wave wave = Wave::triangle;
    std::uint32_t rng = 0x2545f491u;
    float held = 0.0f;
};

//==============================================================================
struct SynthSettings
{
    bool mono = false;
    float glideMs = 0.0f;         // time to 99 % of the way to the new note
    float bendRange = 2.0f;       // semitones

    SynthOscillator::Wave osc1Wave = SynthOscillator::Wave::saw;
    int osc1Octave = 0;           // -2 .. +2
    float osc1Level = 1.0f;       // 0 .. 1
    SynthOscillator::Wave osc2Wave = SynthOscillator::Wave::saw;
    int osc2Octave = 0;
    int osc2Semi = 0;             // -12 .. +12
    float osc2DetuneCents = 7.0f; // -50 .. +50
    float osc2Level = 0.0f;
    bool subSquare = false;       // sub: sine (false) or square
    float subLevel = 0.0f;
    float noiseLevel = 0.0f;

    float cutoffHz = 6000.0f;
    float resonance = 0.1f;       // 0 .. 1
    float drive = 0.2f;           // 0 .. 1 (0 .. +24 dB into the ladder)
    float keyTrack = 0.5f;        // 0 .. 1 (1 = cutoff follows the keyboard 1:1)
    float envAmount = 0.3f;       // -1 .. +1 (+-6 octaves)
    float envPitch = 0.0f;        // semitones the filter envelope adds to the pitch (808 punch)

    float filterAttackMs = 1.0f, filterDecayMs = 400.0f, filterSustain = 0.3f, filterReleaseMs = 300.0f;
    float ampAttackMs = 1.0f, ampDecayMs = 300.0f, ampSustain = 1.0f, ampReleaseMs = 200.0f;

    float velocityToFilter = 0.3f; // 0 .. 1 (soft notes up to 3 octaves darker)
    float velocityToAmp = 0.5f;    // 0 .. 1 (1: level follows velocity linearly)

    SynthLfo::Wave lfoWave = SynthLfo::Wave::triangle;
    float lfoRateHz = 4.0f;
    float lfoPitch = 0.0f;         // semitones
    float lfoFilter = 0.0f;        // 0 .. 1 (+-2 octaves)

    float drift = 0.25f;           // 0 .. 1
};

//==============================================================================
class SynthVoice
{
public:
    static constexpr float maxEnvOctaves = 6.0f;
    static constexpr float maxVelocityOctaves = 3.0f;
    static constexpr float maxLfoOctaves = 2.0f;
    static constexpr float maxDriveDb = 24.0f;
    static constexpr float driftCents = 6.0f;       // slow random pitch movement at drift 1
    static constexpr float driftTuneCents = 3.0f;   // fixed tuning offset of each voice at drift 1
    static constexpr float driftOctaves = 0.12f;    // cutoff movement at drift 1
    static constexpr float mixGain = 0.5f;          // oscillator mix into the filter
    static constexpr float outputGain = 0.5f;

    void prepare (double newSampleRate, int voiceIndex) noexcept
    {
        sampleRate = newSampleRate;
        index = voiceIndex;
        const auto seed = static_cast<std::uint32_t> (voiceIndex) * 7919u;
        driftOsc1.prepare (sampleRate, 0.43f + 0.05f * static_cast<float> (voiceIndex), 101u + seed);
        driftOsc2.prepare (sampleRate, 0.57f + 0.04f * static_cast<float> (voiceIndex), 211u + seed);
        driftCutoff.prepare (sampleRate, 0.31f + 0.03f * static_cast<float> (voiceIndex), 307u + seed);
        // A voice card's own tuning: fixed, spread over -1..+1.
        tuneOffset = std::sin (static_cast<float> (voiceIndex) * 2.39996f + 0.7f);
        filter.prepare (sampleRate);
        ampEnv.prepare (sampleRate);
        filterEnv.prepare (sampleRate);
        noise = 0x1234567u + seed;
        reset();
    }

    void reset() noexcept
    {
        filter.reset();
        ampEnv.reset();
        filterEnv.reset();
        driftOsc1.reset();
        driftOsc2.reset();
        driftCutoff.reset();
        note = -1;
        gate = false;
        sustained = false;
        age = 0;
    }

    void setSettings (const SynthSettings& s) noexcept
    {
        settings = &s;
        ampEnv.setTimes (s.ampAttackMs, s.ampDecayMs, s.ampSustain, s.ampReleaseMs);
        filterEnv.setTimes (s.filterAttackMs, s.filterDecayMs, s.filterSustain, s.filterReleaseMs);
        const double glideSamples = static_cast<double> (s.glideMs) * 0.001 * sampleRate;
        glideCoeff = glideSamples < 1.0 ? 0.0f : static_cast<float> (std::exp (-std::log (100.0) / glideSamples));
    }

    /** Starts a note. glideFrom < 0: start on the note; otherwise glide from that (fractional) note.
        retrigger: restart the envelopes (false = legato). */
    void start (int newNote, float newVelocity, float glideFrom, bool retrigger, std::uint32_t newAge) noexcept
    {
        const bool silent = ! ampEnv.isActive();
        note = newNote;
        gate = true;
        sustained = false;
        age = newAge;
        pitch = glideFrom >= 0.0f && glideCoeff > 0.0f ? glideFrom : static_cast<float> (newNote);

        if (retrigger)
        {
            velocity = newVelocity;
            if (silent && settings != nullptr)
            {
                // A note out of silence starts every wave at its zero crossing (punchy, repeatable
                // 808s); a retriggered sounding voice keeps running, so nothing clicks.
                osc1.resetPhase (settings->osc1Wave);
                osc2.resetPhase (settings->osc2Wave);
                sub.resetPhase (settings->subSquare ? SynthOscillator::Wave::square : SynthOscillator::Wave::sine);
                filter.reset();
            }
            ampEnv.noteOn();
            filterEnv.noteOn();
        }
    }

    /** Moves a held (mono) voice to a new note without restarting it, gliding if glide is set. */
    void legatoTo (int newNote) noexcept
    {
        note = newNote;
        if (glideCoeff <= 0.0f)
            pitch = static_cast<float> (newNote);
    }

    void release() noexcept
    {
        gate = false;
        sustained = false;
        ampEnv.noteOff();
        filterEnv.noteOff();
    }

    /** One sample. pitchMod: semitones (bend + LFO vibrato); lfo: the LFO value -1..1. */
    float render (float pitchMod, float lfo) noexcept
    {
        if (! ampEnv.isActive())
            return 0.0f;

        const auto& s = *settings;
        const float target = static_cast<float> (note);
        pitch = target + glideCoeff * (pitch - target);

        const float amp = ampEnv.next();
        const float fenv = filterEnv.next();

        const float driftTune = s.drift * driftTuneCents * tuneOffset * 0.01f;
        const float basePitch = pitch + pitchMod + s.envPitch * fenv + driftTune;
        const float p1 = basePitch + 12.0f * static_cast<float> (s.osc1Octave) + s.drift * driftCents * 0.01f * driftOsc1.next();
        const float p2 = basePitch + 12.0f * static_cast<float> (s.osc2Octave) + static_cast<float> (s.osc2Semi)
                         + 0.01f * s.osc2DetuneCents + s.drift * driftCents * 0.01f * driftOsc2.next();

        const double inv = 1.0 / sampleRate;
        const double dt1 = std::min (0.45, static_cast<double> (noteToHz (p1)) * inv);
        const double dt2 = std::min (0.45, static_cast<double> (noteToHz (p2)) * inv);

        float mix = 0.0f;
        if (s.osc1Level > 0.0f)
            mix += s.osc1Level * osc1.next (s.osc1Wave, dt1);
        else
            osc1.next (SynthOscillator::Wave::sine, dt1);
        if (s.osc2Level > 0.0f)
            mix += s.osc2Level * osc2.next (s.osc2Wave, dt2);
        else
            osc2.next (SynthOscillator::Wave::sine, dt2);
        const auto subWave = s.subSquare ? SynthOscillator::Wave::square : SynthOscillator::Wave::sine;
        mix += s.subLevel * sub.next (subWave, 0.5 * dt1);
        if (s.noiseLevel > 0.0f)
            mix += s.noiseLevel * nextNoise();

        const float cutoff = cutoffFor (s, pitch, fenv, velocity, lfo) * std::exp2 (s.drift * driftOctaves * driftCutoff.next());
        const float k = s.resonance * LadderFilter::maxFeedback;
        const float drive = dbToGain (maxDriveDb * s.drive);
        // Partial make-up: a driven filter is louder, but not by the whole drive.
        const float makeup = 1.0f / std::sqrt (std::sqrt (drive));
        const float y = filter.process (mixGain * mix, cutoff, k, drive) * drive * makeup;

        const float velGain = 1.0f - s.velocityToAmp * (1.0f - velocity);
        return outputGain * y * amp * velGain;
    }

    /** Cutoff in Hz for a note (fractional), filter envelope value, velocity and LFO value. */
    static float cutoffFor (const SynthSettings& s, float notePitch, float fenv, float vel, float lfo) noexcept
    {
        const float octaves = s.keyTrack * (notePitch - 60.0f) / 12.0f + s.envAmount * maxEnvOctaves * fenv
                              - s.velocityToFilter * maxVelocityOctaves * (1.0f - vel) + s.lfoFilter * maxLfoOctaves * lfo;
        return std::clamp (s.cutoffHz * std::exp2 (octaves), 10.0f, 30000.0f);
    }

    bool isActive() const noexcept { return ampEnv.isActive(); }
    bool isGateOn() const noexcept { return gate; }
    bool isReleasing() const noexcept { return ampEnv.isReleasing(); }
    bool isSustained() const noexcept { return sustained; }
    void setSustained() noexcept { sustained = true; gate = false; }
    int getNote() const noexcept { return note; }
    float getPitch() const noexcept { return pitch; }
    float getLevel() const noexcept { return ampEnv.getLevel(); }
    std::uint32_t getAge() const noexcept { return age; }
    const AnalogEnvelope& getAmpEnvelope() const noexcept { return ampEnv; }

private:
    float nextNoise() noexcept
    {
        noise ^= noise << 13;
        noise ^= noise >> 17;
        noise ^= noise << 5;
        return static_cast<float> (noise) * (2.0f / 4294967296.0f) - 1.0f;
    }

    const SynthSettings* settings = nullptr;
    double sampleRate = 96000.0;
    int index = 0;
    SynthOscillator osc1, osc2, sub;
    LadderFilter filter;
    AnalogEnvelope ampEnv, filterEnv;
    DriftNoise driftOsc1, driftOsc2, driftCutoff;
    float tuneOffset = 0.0f;
    std::uint32_t noise = 1u;

    int note = -1;
    bool gate = false, sustained = false;
    float velocity = 1.0f, pitch = 60.0f, glideCoeff = 0.0f;
    std::uint32_t age = 0;
};

//==============================================================================
class SynthEngine
{
public:
    static constexpr int maxVoices = 8;
    static constexpr float modWheelVibrato = 0.5f; // semitones of LFO vibrato at full mod wheel

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        for (int i = 0; i < maxVoices; ++i)
            voices[static_cast<size_t> (i)].prepare (sampleRate, i);
        lfo.prepare (sampleRate);
        setSettings (settings);
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices)
            v.reset();
        lfo.reset();
        held.fill (false);
        stackSize = 0;
        sustainPedal = false;
        bend = 0.0f;
        modWheel = 0.0f;
        lastPitch = -1.0f;
        counter = 0;
    }

    void setSettings (const SynthSettings& s) noexcept
    {
        if (s.mono != settings.mono)
            releaseAll();
        settings = s;
        for (auto& v : voices)
            v.setSettings (settings);
        lfo.setWave (settings.lfoWave);
        lfo.setRate (settings.lfoRateHz);
    }

    const SynthSettings& getSettings() const noexcept { return settings; }
    SynthLfo& getLfo() noexcept { return lfo; }

    /** velocity 0..1 (a note-on with velocity 0 is a note-off, as in MIDI). */
    void noteOn (int note, float velocity) noexcept
    {
        if (note < 0 || note > 127)
            return;
        if (velocity <= 0.0f)
        {
            noteOff (note);
            return;
        }
        held[static_cast<size_t> (note)] = true;
        if (settings.mono)
            monoNoteOn (note, velocity);
        else
            polyNoteOn (note, velocity);
    }

    void noteOff (int note) noexcept
    {
        if (note < 0 || note > 127)
            return;
        held[static_cast<size_t> (note)] = false;
        if (sustainPedal)
        {
            if (! settings.mono)
                for (auto& v : voices)
                    if (v.isGateOn() && v.getNote() == note)
                        v.setSustained();
            return;
        }
        if (settings.mono)
            monoNoteOff (note);
        else
            for (auto& v : voices)
                if (v.isGateOn() && v.getNote() == note)
                    v.release();
    }

    void setSustainPedal (bool down) noexcept
    {
        if (down == sustainPedal)
            return;
        sustainPedal = down;
        if (down)
            return;

        if (settings.mono)
        {
            // Notes let go while the pedal was down leave the stack now.
            int top = stackSize > 0 ? stack[static_cast<size_t> (stackSize - 1)] : -1;
            int kept = 0;
            for (int i = 0; i < stackSize; ++i)
                if (held[static_cast<size_t> (stack[static_cast<size_t> (i)])])
                    stack[static_cast<size_t> (kept++)] = stack[static_cast<size_t> (i)];
            stackSize = kept;
            auto& v = voices[0];
            if (stackSize == 0)
                v.release();
            else if (stack[static_cast<size_t> (stackSize - 1)] != top)
                v.legatoTo (stack[static_cast<size_t> (stackSize - 1)]);
        }
        else
        {
            for (auto& v : voices)
                if (v.isSustained())
                    v.release();
        }
    }

    /** -1 .. +1 (scaled by the bend range). */
    void setPitchBend (float amount) noexcept { bend = std::clamp (amount, -1.0f, 1.0f); }
    void setModWheel (float amount) noexcept { modWheel = std::clamp (amount, 0.0f, 1.0f); }

    /** MIDI all notes off: releases every note (the pedal no longer holds them). */
    void allNotesOff() noexcept
    {
        sustainPedal = false;
        held.fill (false);
        releaseAll();
    }

    /** MIDI all sound off: silence now. */
    void allSoundOff() noexcept
    {
        for (auto& v : voices)
            v.reset();
        held.fill (false);
        stackSize = 0;
        sustainPedal = false;
    }

    float renderSample() noexcept
    {
        const float l = lfo.next();
        const float pitchMod = bend * settings.bendRange + l * (settings.lfoPitch + modWheel * modWheelVibrato);
        float out = 0.0f;
        for (auto& v : voices)
            out += v.render (pitchMod, l);
        return out;
    }

    int getNumActiveVoices() const noexcept
    {
        int n = 0;
        for (const auto& v : voices)
            n += v.isActive() ? 1 : 0;
        return n;
    }

    const SynthVoice& getVoice (int i) const noexcept { return voices[static_cast<size_t> (i)]; }

private:
    void releaseAll() noexcept
    {
        for (auto& v : voices)
            if (v.isActive())
                v.release();
        stackSize = 0;
    }

    void monoNoteOn (int note, float velocity) noexcept
    {
        // Move the note to the top of the stack.
        removeFromStack (note);
        if (stackSize < maxStack)
            stack[static_cast<size_t> (stackSize++)] = note;

        auto& v = voices[0];
        // Legato (another key still held, or the pedal holds it): glide, no new attack.
        if (v.isGateOn() || v.isSustained())
            v.legatoTo (note);
        else
            v.start (note, velocity, -1.0f, true, ++counter);
        lastPitch = static_cast<float> (note);
    }

    void monoNoteOff (int note) noexcept
    {
        const bool wasTop = stackSize > 0 && stack[static_cast<size_t> (stackSize - 1)] == note;
        removeFromStack (note);
        auto& v = voices[0];
        if (stackSize == 0)
        {
            if (v.isGateOn())
                v.release();
        }
        else if (wasTop)
        {
            v.legatoTo (stack[static_cast<size_t> (stackSize - 1)]); // back to the note still held
        }
    }

    void removeFromStack (int note) noexcept
    {
        int kept = 0;
        for (int i = 0; i < stackSize; ++i)
            if (stack[static_cast<size_t> (i)] != note)
                stack[static_cast<size_t> (kept++)] = stack[static_cast<size_t> (i)];
        stackSize = kept;
    }

    void polyNoteOn (int note, float velocity) noexcept
    {
        SynthVoice* chosen = nullptr;

        // The same note still sounding: retrigger its voice (no doubled notes).
        for (auto& v : voices)
            if (v.isActive() && v.getNote() == note)
                chosen = &v;

        if (chosen == nullptr)
            for (auto& v : voices)
                if (! v.isActive())
                {
                    chosen = &v;
                    break;
                }

        if (chosen == nullptr) // the quietest released voice
            for (auto& v : voices)
                if (v.isReleasing() && (chosen == nullptr || v.getLevel() < chosen->getLevel()))
                    chosen = &v;

        if (chosen == nullptr) // the oldest held one
            for (auto& v : voices)
                if (chosen == nullptr || v.getAge() < chosen->getAge())
                    chosen = &v;

        chosen->start (note, velocity, lastPitch, true, ++counter);
        lastPitch = static_cast<float> (note);
    }

    static constexpr int maxStack = 16;

    double sampleRate = 48000.0;
    SynthSettings settings;
    std::array<SynthVoice, maxVoices> voices;
    SynthLfo lfo;
    std::array<bool, 128> held {};
    std::array<int, maxStack> stack {};
    int stackSize = 0;
    bool sustainPedal = false;
    float bend = 0.0f, modWheel = 0.0f, lastPitch = -1.0f;
    std::uint32_t counter = 0;
};

//==============================================================================
/** Stereo chorus in the manner of a bucket-brigade ensemble: two short delays swept by one slow
    triangle in opposite directions, darkened like a BBD line, mixed with the dry signal.
    Amount 0 is bit-transparent (the dry signal only). Mono in, stereo out. */
class SynthChorus
{
public:
    static constexpr float centreMs = 7.0f;
    static constexpr float maxDepthMs = 3.0f;
    static constexpr float rateHz = 0.55f;
    static constexpr float darkenHz = 9000.0f;
    static constexpr float maxWet = 0.6f;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        line.prepare (static_cast<int> ((centreMs + maxDepthMs + 2.0f) * 0.001f * static_cast<float> (sampleRate)) + 8);
        tone.prepare (sampleRate);
        tone.setParameters (Svf::Type::lowPass, darkenHz, 0.6f);
        amount.prepare (sampleRate, 30.0f);
        reset();
    }

    void reset() noexcept
    {
        line.reset();
        tone.reset();
        phase = 0.0;
        amount.snapToTarget();
    }

    void setAmount (float a) noexcept { amount.setTarget (std::clamp (a, 0.0f, 1.0f)); }

    void process (float in, float& left, float& right) noexcept
    {
        line.push (in);
        const float a = amount.next();
        phase += static_cast<double> (rateHz) / sampleRate;
        phase -= std::floor (phase);
        if (a <= 0.0f)
        {
            left = right = in;
            return;
        }
        const float tri = static_cast<float> (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase);
        const float depth = (0.4f + 0.6f * a) * maxDepthMs;
        const float msToSamples = 0.001f * static_cast<float> (sampleRate);
        const float l = tone.processSample (0, line.read ((centreMs + depth * tri) * msToSamples));
        const float r = tone.processSample (1, line.read ((centreMs - depth * tri) * msToSamples));
        const float wet = maxWet * std::min (1.0f, a * 3.0f);
        // Equal-loudness-ish: the dry level drops a little as the wet comes in.
        const float dry = 1.0f - 0.3f * wet;
        left = dry * in + wet * l;
        right = dry * in + wet * r;
    }

private:
    double sampleRate = 48000.0, phase = 0.0;
    DoublerDelayLine line;
    Svf tone;
    Smoother amount;
};

} // namespace analog::dsp
