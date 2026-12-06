#pragma once

// Tape echo: a record head, a playback head on a moving tape loop, and the
// playback signal fed back to the record head.
//
// - The delay line is read with 4-point Hermite interpolation, so the delay can
//   be modulated smoothly: wow (slow, ~0.5 Hz plus a random drift, like a
//   stretched belt) and flutter (~6 and ~10 Hz, like the capstan and a pinch
//   roller). Both channels share the modulation, as they share the tape.
// - Delay time changes glide like a motor changing speed (the pitch bends
//   while the time settles), instead of jumping with a click.
// - The playback head runs through a low cut and a high cut (the "tone"), so
//   every repeat gets thinner and darker, as on a worn tape.
// - The record stage saturates (tanh, with a little bias for 2nd harmonic).
//   The feedback path has a soft limiter, so feedback above 100 % swells into
//   self-oscillation that stays bounded instead of blowing up.
// - Ping-pong: the input (summed to mono) is recorded on the left track only and
//   the feedback crosses over, so the repeats alternate left, right, left.
//
// The record saturation uses first-order antiderivative anti-aliasing (ADAA),
// so the delay runs at the host rate without oversampling (no latency). The
// feedback limiter is linear up to -4.4 dBFS and only bends above it, where it
// works in self-oscillation and the loop is already low-passed by the tone filters.

#include "Math.h"
#include "Svf.h"

#include <array>
#include <cstdint>
#include <vector>

namespace analog::dsp
{

/** tanh with first-order antiderivative anti-aliasing. Adds half a sample of delay. */
class AdaaTanh
{
public:
    void reset() noexcept
    {
        x1 = 0.0;
        f1 = 0.0;
    }

    float process (float input) noexcept
    {
        const double x = input;
        const double f = logCosh (x);
        const double dx = x - x1;
        const double y = std::abs (dx) < 1.0e-6 ? std::tanh (0.5 * (x + x1)) : (f - f1) / dx;
        x1 = x;
        f1 = f;
        return static_cast<float> (y);
    }

    /** Antiderivative of tanh, written so it does not overflow for large |x|. */
    static double logCosh (double x) noexcept
    {
        const double ax = std::abs (x);
        return ax + std::log1p (std::exp (-2.0 * ax)) - 0.69314718055994530942;
    }

private:
    double x1 = 0.0, f1 = 0.0;
};

struct TapeDelaySettings
{
    float delayMs = 375.0f;     // the same for both tracks
    float feedback = 0.4f;      // 0 .. 1.1 (above 1: self-oscillation, limited)
    bool pingPong = false;
    float lowCutHz = 80.0f;     // playback head tone
    float highCutHz = 6000.0f;
    float drive = 0.3f;         // 0 .. 1, record level into the tape
    float wow = 0.2f;           // 0 .. 1
    float flutter = 0.2f;       // 0 .. 1
    float send = 1.0f;          // 0 .. 1, how much input reaches the record head (automate for echo throws)
};

class TapeDelay
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float maxDriveDb = 15.0f;       // gain into the tape curve at drive = 1
    static constexpr float maxBias = 0.12f;          // asymmetry at drive = 1
    static constexpr float limiterKnee = 0.6f;       // feedback limiter: linear below, tanh into the ceiling above
    static constexpr float limiterCeiling = 1.0f;
    static constexpr float glideMs = 140.0f;         // delay time changes, like a motor
    static constexpr float wowHz = 0.55f;
    static constexpr float wowDepthMs = 1.6f;        // at wow = 1: about 0.55 % pitch deviation
    static constexpr float flutterHz = 6.3f;
    static constexpr float flutterHz2 = 9.7f;
    static constexpr float flutterDepthMs = 0.065f;  // at flutter = 1: about 0.25 % pitch deviation
    static constexpr int filterUpdateInterval = 16;

    void prepare (double newSampleRate, float maxDelayMs, int newNumChannels)
    {
        sampleRate = newSampleRate;
        numChannels = std::clamp (newNumChannels, 1, maxChannels);

        const double maxSamples = (static_cast<double> (maxDelayMs) + wowDepthMs + flutterDepthMs + 5.0) * 0.001 * sampleRate + 8.0;
        size_t size = 1;
        while (size < static_cast<size_t> (maxSamples))
            size <<= 1;
        for (auto& line : lines)
            line.assign (size, 0.0f);
        mask = size - 1;
        maxDelaySamples = static_cast<float> (static_cast<double> (maxDelayMs) * 0.001 * sampleRate);

        glideCoeff = std::exp (-1.0 / (static_cast<double> (glideMs) * 0.001 * sampleRate));
        feedbackSmoother.prepare (sampleRate, 20.0f);
        driveSmoother.prepare (sampleRate, 20.0f);
        sendSmoother.prepare (sampleRate, 5.0f);
        lowCutSmoother.prepare (sampleRate, 30.0f);
        highCutSmoother.prepare (sampleRate, 30.0f);
        wowSmoother.prepare (sampleRate, 50.0f);
        flutterSmoother.prepare (sampleRate, 50.0f);

        for (auto& f : lowCut)
            f.prepare (sampleRate);
        for (auto& f : highCut)
            f.prepare (sampleRate);

        driftCoeff = static_cast<float> (std::exp (-2.0 * pi * 0.4 / sampleRate));
        dcCoeff = static_cast<float> (std::exp (-2.0 * pi * 5.0 / sampleRate));

        reset();
    }

    /** Clears the tape and snaps every smoothed setting to its target. */
    void reset()
    {
        for (auto& line : lines)
            std::fill (line.begin(), line.end(), 0.0f);
        writePos = 0;

        currentDelay = targetDelay = delaySamplesFor (settings.delayMs);
        feedbackSmoother.setCurrentAndTarget (settings.feedback);
        driveSmoother.setCurrentAndTarget (settings.drive);
        sendSmoother.setCurrentAndTarget (settings.send);
        lowCutSmoother.setCurrentAndTarget (settings.lowCutHz);
        highCutSmoother.setCurrentAndTarget (settings.highCutHz);
        wowSmoother.setCurrentAndTarget (settings.wow);
        flutterSmoother.setCurrentAndTarget (settings.flutter);
        updateFilters();
        filterCountdown = 0;

        for (int ch = 0; ch < maxChannels; ++ch)
        {
            lowCut[static_cast<size_t> (ch)].reset();
            highCut[static_cast<size_t> (ch)].reset();
        }
        for (auto& s : recordSat)
            s.reset();
        dcX1.fill (0.0f);
        dcY1.fill (0.0f);

        wowPhase = 0.0;
        flutterPhase = 0.0;
        flutterPhase2 = 0.37;
        drift = 0.0f;
        driftTarget = 0.0f;
        rng = 0x9e3779b9u;
    }

    void setSettings (const TapeDelaySettings& s) noexcept
    {
        settings = s;
        targetDelay = delaySamplesFor (s.delayMs);
        feedbackSmoother.setTarget (std::clamp (s.feedback, 0.0f, 1.1f));
        driveSmoother.setTarget (std::clamp (s.drive, 0.0f, 1.0f));
        sendSmoother.setTarget (std::clamp (s.send, 0.0f, 1.0f));
        lowCutSmoother.setTarget (std::clamp (s.lowCutHz, 10.0f, 2000.0f));
        highCutSmoother.setTarget (std::clamp (s.highCutHz, 500.0f, 22000.0f));
        wowSmoother.setTarget (std::clamp (s.wow, 0.0f, 1.0f));
        flutterSmoother.setTarget (std::clamp (s.flutter, 0.0f, 1.0f));
    }

    const TapeDelaySettings& getSettings() const noexcept { return settings; }

    /** One sample frame: in and wet hold numChannels samples (wet: the playback signal).
        Returns the larger magnitude of the signals written to tape (for a record level meter). */
    float processFrame (const float* in, float* wet) noexcept
    {
        // Settings for this frame.
        const float feedback = feedbackSmoother.next();
        const float drive = driveSmoother.next();
        const float send = sendSmoother.next();
        const float wow = wowSmoother.next();
        const float flutter = flutterSmoother.next();
        lowCutSmoother.next();
        highCutSmoother.next();
        if (--filterCountdown < 0)
        {
            filterCountdown = filterUpdateInterval - 1;
            if (lowCutSmoother.isSmoothing() || highCutSmoother.isSmoothing() || ! filtersSet)
                updateFilters();
        }

        // Tape speed: motor glide plus wow and flutter.
        // (In double: a float one-pole stalls a few samples short of a target of tens of thousands.)
        currentDelay = targetDelay + glideCoeff * (currentDelay - targetDelay);
        const auto baseDelay = static_cast<float> (currentDelay);
        const float modulationMs = wow * wowDepthMs * nextWow() + flutter * flutterDepthMs * nextFlutter();
        const float delay = std::clamp (baseDelay + modulationMs * 0.001f * static_cast<float> (sampleRate), 2.0f,
                                        static_cast<float> (mask) - 4.0f);

        // Playback head and its tone.
        std::array<float, maxChannels> play {};
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto c = static_cast<size_t> (ch);
            float y = read (lines[c], delay);
            y = lowCut[c].processSample (ch, y);
            y = highCut[c].processSample (ch, y);
            play[c] = y;
            wet[ch] = y;
        }

        // Feedback (crossed over in ping-pong) through the soft limiter, then the record head.
        const bool pp = settings.pingPong && numChannels == 2;
        float recordPeak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto c = static_cast<size_t> (ch);
            const size_t from = pp ? 1 - c : c;
            const float fb = feedback * limit (play[from]);

            float input;
            if (pp)
                input = ch == 0 ? 0.5f * (in[0] + in[1]) : 0.0f;
            else
                input = in[ch];

            const float rec = record (c, send * input + fb, drive);
            lines[c][writePos] = rec;
            recordPeak = std::max (recordPeak, std::abs (rec));
        }

        writePos = (writePos + 1) & mask;
        return recordPeak;
    }

    /** The tape curve without the drive crossfade or DC blocker, for tests and drawing. */
    static float curve (float x, float drive) noexcept
    {
        const float g = dbToGain (maxDriveDb * drive);
        const float b = maxBias * drive;
        const float tb = std::tanh (b);
        return (std::tanh (g * x + b) - tb) / (g * (1.0f - tb * tb));
    }

    float delaySamplesFor (float ms) const noexcept
    {
        return std::clamp (ms * 0.001f * static_cast<float> (sampleRate), 2.0f, std::max (2.0f, maxDelaySamples));
    }

    /** Current (smoothed, unmodulated) delay in samples. */
    float getCurrentDelaySamples() const noexcept { return static_cast<float> (currentDelay); }

private:
    float record (size_t c, float x, float drive) noexcept
    {
        if (drive <= 0.0f)
        {
            recordSat[c].reset();
            dcX1[c] = 0.0f;
            dcY1[c] = 0.0f;
            return x;
        }

        // Normalised so quiet material keeps its level; loud material compresses into the tape.
        const float g = dbToGain (maxDriveDb * drive);
        const float b = maxBias * drive;
        const float tb = std::tanh (b);
        const float saturated = (recordSat[c].process (g * x + b) - tb) / (g * (1.0f - tb * tb));

        // Remove the DC the bias creates, from the difference only (drive 0 stays transparent).
        const float diff = saturated - x;
        const float y = diff - dcX1[c] + dcCoeff * dcY1[c];
        dcX1[c] = diff;
        dcY1[c] = y;
        return x + drive * y;
    }

    /** Linear up to the knee, then bends smoothly (same slope) into the ceiling. */
    static float limit (float x) noexcept
    {
        const float ax = std::abs (x);
        if (ax <= limiterKnee)
            return x;
        constexpr float range = limiterCeiling - limiterKnee;
        return std::copysign (limiterKnee + range * std::tanh ((ax - limiterKnee) / range), x);
    }

    float read (const std::vector<float>& line, float delay) const noexcept
    {
        // Integer and fractional part kept apart: a float position would lose precision on long lines.
        const float whole = std::floor (delay);
        const float t = 1.0f - (delay - whole);
        const size_t i = (writePos - static_cast<size_t> (whole) - 1) & mask;

        const float xm1 = line[(i - 1) & mask];
        const float x0 = line[i];
        const float x1 = line[(i + 1) & mask];
        const float x2 = line[(i + 2) & mask];

        // 4-point, 3rd-order Hermite.
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    float nextWow() noexcept
    {
        wowPhase += static_cast<double> (wowHz) / sampleRate;
        if (wowPhase >= 1.0)
        {
            wowPhase -= 1.0;
            driftTarget = 2.0f * random01() - 1.0f; // a new random lean once per wow cycle
        }
        drift = driftTarget + driftCoeff * (drift - driftTarget);
        return 0.7f * static_cast<float> (std::sin (2.0 * pi * wowPhase)) + 0.3f * drift;
    }

    float nextFlutter() noexcept
    {
        flutterPhase += static_cast<double> (flutterHz) / sampleRate;
        flutterPhase2 += static_cast<double> (flutterHz2) / sampleRate;
        flutterPhase -= std::floor (flutterPhase);
        flutterPhase2 -= std::floor (flutterPhase2);
        return 0.7f * static_cast<float> (std::sin (2.0 * pi * flutterPhase)) + 0.3f * static_cast<float> (std::sin (2.0 * pi * flutterPhase2));
    }

    float random01() noexcept
    {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return static_cast<float> (rng) * (1.0f / 4294967296.0f);
    }

    void updateFilters() noexcept
    {
        for (auto& f : lowCut)
            f.setParameters (Svf::Type::highPass, lowCutSmoother.getCurrent(), 0.7071f);
        for (auto& f : highCut)
            f.setParameters (Svf::Type::lowPass, highCutSmoother.getCurrent(), 0.7071f);
        filtersSet = true;
    }

    double sampleRate = 48000.0;
    int numChannels = 2;
    TapeDelaySettings settings;

    std::array<std::vector<float>, maxChannels> lines;
    size_t mask = 0, writePos = 0;
    float maxDelaySamples = 0.0f;

    double currentDelay = 0.0, targetDelay = 0.0, glideCoeff = 0.0;
    Smoother feedbackSmoother, driveSmoother, sendSmoother;
    Smoother lowCutSmoother, highCutSmoother, wowSmoother, flutterSmoother;
    std::array<Svf, maxChannels> lowCut, highCut;
    int filterCountdown = 0;
    bool filtersSet = false;

    std::array<AdaaTanh, maxChannels> recordSat;
    float dcCoeff = 0.0f;
    std::array<float, maxChannels> dcX1 {}, dcY1 {};

    double wowPhase = 0.0, flutterPhase = 0.0, flutterPhase2 = 0.0;
    float drift = 0.0f, driftTarget = 0.0f, driftCoeff = 0.0f;
    std::uint32_t rng = 0x9e3779b9u;
};

/** Ducks the echoes while the dry signal is loud, so they bloom in the gaps:
    a peak follower on the dry input sets the attenuation of the wet signal. */
class Ducker
{
public:
    static constexpr float maxDuckDb = 24.0f;   // at amount = 1, for input at or above fullDb
    static constexpr float floorDb = -45.0f;    // no ducking below this input level
    static constexpr float fullDb = -20.0f;     // full ducking from this input level
    static constexpr float attackMs = 3.0f;
    static constexpr float releaseMs = 280.0f;

    void prepare (double sampleRate) noexcept
    {
        attack = timeToCoeff (attackMs, sampleRate);
        release = timeToCoeff (releaseMs, sampleRate);
        reset();
    }

    void reset() noexcept { envelope = 0.0f; }

    void setAmount (float a) noexcept { amount = std::clamp (a, 0.0f, 1.0f); }

    /** level: |sidechain| of this frame. Returns the linear gain for the wet signal. */
    float process (float level) noexcept
    {
        const float c = level > envelope ? attack : release;
        envelope = level + c * (envelope - level);
        return dbToGain (-reductionDbFor (envelope, amount));
    }

    static float reductionDbFor (float envelopeLevel, float amount) noexcept
    {
        if (amount <= 0.0f)
            return 0.0f;
        const float t = std::clamp ((gainToDb (envelopeLevel) - floorDb) / (fullDb - floorDb), 0.0f, 1.0f);
        return amount * maxDuckDb * t;
    }

private:
    float attack = 0.0f, release = 0.0f, envelope = 0.0f, amount = 0.0f;
};

} // namespace analog::dsp
