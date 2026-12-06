#pragma once

// Vocal doubler: two or four artificial double-tracks of a (mono) vocal, each one a few
// cents off pitch, a little late, drifting in time like a singer who records the line again,
// and panned across the stereo field.
//
// Every double is a delay-line pitch shifter: a read head that moves through a short window
// of the delay line slightly faster or slower than real time (that is the detune), with a
// second head half a window away that takes over while the first one jumps back. At a few
// cents a head stays in charge for seconds, and the two heads only crossfade for a short part
// of that (fadeFraction), so most of the time a double is one clean, shifted copy and not a
// comb of two. The analog part is the drift: smooth random movement of each double's timing
// (which also bends its pitch a little, like varispeed) and level.
//
// Plain C++ without JUCE, so it can be measured in tests/.

#include "Math.h"
#include "Svf.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace analog::dsp
{

/** A power-of-two circular buffer read with 4-point Hermite interpolation. */
class DoublerDelayLine
{
public:
    void prepare (int minimumLength)
    {
        int size = 1;
        while (size < minimumLength + 4)
            size <<= 1;
        buffer.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;
        writeIndex = 0;
    }

    void reset() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writeIndex = 0;
    }

    void push (float x) noexcept
    {
        writeIndex = (writeIndex + 1) & mask;
        buffer[static_cast<size_t> (writeIndex)] = x;
    }

    /** The sample written delaySamples ago (fractional; >= 1 keeps all four taps in the past). */
    float read (float delaySamples) const noexcept
    {
        const float d = std::clamp (delaySamples, 1.0f, static_cast<float> (mask - 3));
        const int whole = static_cast<int> (d);
        const float t = d - static_cast<float> (whole);
        const auto at = [this] (int back) { return buffer[static_cast<size_t> ((writeIndex - back) & mask)]; };
        const float xm1 = at (whole - 1), x0 = at (whole), x1 = at (whole + 1), x2 = at (whole + 2);

        // Hermite between x0 (t = 0) and x1 (t = 1), going back in time.
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

private:
    std::vector<float> buffer = std::vector<float> (8, 0.0f);
    int mask = 7, writeIndex = 0;
};

/** Smooth random movement, roughly -1..+1: random targets at about rateHz, glided to through
    two one-pole lowpasses. Fixed seed, so a render is repeatable (and testable). */
class DriftNoise
{
public:
    void prepare (double sampleRate, float rateHz, std::uint32_t newSeed) noexcept
    {
        holdSamples = std::max (1, static_cast<int> (sampleRate / static_cast<double> (rateHz)));
        coeff = timeToCoeff (1000.0f / (rateHz * 2.0f * static_cast<float> (pi)) * 1.6f, sampleRate);
        seed = newSeed;
        reset();
    }

    void reset() noexcept
    {
        state = seed;
        counter = 0;
        target = a = b = 0.0f;
    }

    float next() noexcept
    {
        if (--counter <= 0)
        {
            counter = holdSamples;
            state = state * 1664525u + 1013904223u;
            target = static_cast<float> (state >> 8) / static_cast<float> (1u << 24) * 2.0f - 1.0f;
        }
        a = target + coeff * (a - target);
        b = a + coeff * (b - a);
        return b;
    }

private:
    std::uint32_t seed = 1, state = 1;
    int holdSamples = 1, counter = 0;
    float coeff = 0.0f, target = 0.0f, a = 0.0f, b = 0.0f;
};

/** One pitch-shifted read of the shared delay line (two heads, half a window apart). */
class DoublerVoice
{
public:
    static constexpr float windowMs = 16.0f;   // span a head sweeps before it jumps back
    static constexpr float fadeFraction = 0.12f; // part of each sweep spent crossfading heads
    /** Middle of the stretch where one head plays alone: a double's delay is measured from here. */
    static constexpr float centrePhase = 0.5f * (fadeFraction + 0.5f);

    void prepare (double sampleRate) noexcept { windowSamples = static_cast<float> (windowMs * 0.001 * sampleRate); }

    void reset (float startPhase) noexcept { phase = startPhase; }

    /** Pitch ratio of this double: 2^(cents / 1200). */
    void setRatio (double ratio) noexcept { step = static_cast<double> (1.0 - ratio) / static_cast<double> (windowSamples); }

    /** Weight of a head at phase p (0..1): rises over fadeFraction, holds, falls, and with the
        other head at p + 0.5 the two always sum to 1. */
    static float headWeight (float p) noexcept
    {
        const auto rise = [] (float u) { return 0.5f - 0.5f * std::cos (static_cast<float> (pi) * u); };
        if (p < fadeFraction)
            return rise (p / fadeFraction);
        if (p < 0.5f)
            return 1.0f;
        if (p < 0.5f + fadeFraction)
            return 1.0f - rise ((p - 0.5f) / fadeFraction);
        return 0.0f;
    }

    /** centreDelay: the double's delay in samples while its head is in the middle of its solo stretch
        (without detune the head stays there, so this is exactly the delay). */
    float process (const DoublerDelayLine& line, float centreDelay) noexcept
    {
        const float pa = static_cast<float> (phase);
        const float pb = pa < 0.5f ? pa + 0.5f : pa - 0.5f;
        const float wa = headWeight (pa);
        const float out = wa * line.read (centreDelay + windowSamples * (pa - centrePhase))
                        + (1.0f - wa) * line.read (centreDelay + windowSamples * (pb - centrePhase));

        phase += step;
        if (phase >= 1.0)
            phase -= 1.0;
        else if (phase < 0.0)
            phase += 1.0;
        return out;
    }

    float getWindowSamples() const noexcept { return windowSamples; }

private:
    double phase = centrePhase, step = 0.0;
    float windowSamples = 768.0f;
};

class Doubler
{
public:
    static constexpr int maxVoices = 4;
    static constexpr float minTimeMs = 12.0f, maxTimeMs = 60.0f;
    static constexpr float maxDetuneCents = 50.0f;
    static constexpr float driftDelayMs = 4.0f;   // timing movement at drift 1 (each way)
    static constexpr float driftLevelDb = 0.75f;  // level movement at drift 1 (each way)
    static constexpr float timeSlewPerSample = 0.03f; // a TIME change glides (3 % pitch at most)

    struct Settings
    {
        int voices = 2;            // 2 or 4
        float detuneCents = 12.0f; // outer pair; the inner pair of four voices sits at about 60 %
        float timeMs = 20.0f;      // average lag of the first double behind the lead
        float drift = 0.4f;        // 0..1
        float width = 1.0f;        // 0 = all doubles in the centre, 1 = full spread
        float lowCutHz = 120.0f;   // on the doubles only
        float highCutHz = 12000.0f;
    };

    /** Fixed character of each double: detune and timing relative to the settings, pan,
        and its own drift. The first two make the 2-voice setting. */
    struct VoiceSpec
    {
        float detune, timeFactor, pan, driftRateHz;
        std::uint32_t seed;
    };

    static constexpr std::array<VoiceSpec, maxVoices> specs { {
        { -1.0f, 1.00f, -1.0f, 0.55f, 0x2545f491u },
        { 1.0f, 0.85f, 1.0f, 0.70f, 0x9e3779b9u },
        { -0.62f, 1.30f, -0.55f, 0.47f, 0x7f4a7c15u },
        { 0.58f, 1.60f, 0.55f, 0.82f, 0x6c078965u },
    } };

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const float msToSamples = static_cast<float> (sampleRate * 0.001);
        const float longest = maxTimeMs * specs[3].timeFactor + DoublerVoice::windowMs + driftDelayMs + 4.0f; // generous
        line.prepare (static_cast<int> (std::ceil (longest * msToSamples)));

        for (size_t v = 0; v < maxVoices; ++v)
        {
            voices[v].prepare (sampleRate);
            timing[v].prepare (sampleRate, specs[v].driftRateHz, specs[v].seed);
            level[v].prepare (sampleRate, specs[v].driftRateHz * 0.6f, specs[v].seed ^ 0x5bd1e995u);
            gain[v].prepare (sampleRate, 40.0f);
        }
        width.prepare (sampleRate, 30.0f);
        driftAmount.prepare (sampleRate, 60.0f);
        lowCut.prepare (sampleRate);
        highCut.prepare (sampleRate);
        setSettings (settings);
        applyFilters();
        reset();
    }

    void reset() noexcept
    {
        line.reset();
        for (size_t v = 0; v < maxVoices; ++v)
        {
            voices[v].reset (DoublerVoice::centrePhase);
            timing[v].reset();
            level[v].reset();
        }
        lowCut.reset();
        highCut.reset();
        snapToTargets();
    }

    void setSettings (const Settings& s) noexcept
    {
        const bool filtersChanged = std::abs (s.lowCutHz - settings.lowCutHz) > 0.0f || std::abs (s.highCutHz - settings.highCutHz) > 0.0f;
        settings = s;
        settings.voices = s.voices > 2 ? 4 : 2;
        settings.timeMs = std::clamp (s.timeMs, minTimeMs, maxTimeMs);

        for (size_t v = 0; v < maxVoices; ++v)
        {
            const double cents = static_cast<double> (std::clamp (s.detuneCents, 0.0f, maxDetuneCents) * specs[v].detune);
            voices[v].setRatio (std::exp2 (cents / 1200.0));
            gain[v].setTarget (static_cast<int> (v) < settings.voices ? 1.0f : 0.0f);
        }
        width.setTarget (std::clamp (s.width, 0.0f, 1.0f));
        driftAmount.setTarget (std::clamp (s.drift, 0.0f, 1.0f));
        if (filtersChanged)
            applyFilters();
    }

    void snapToTargets() noexcept
    {
        for (size_t v = 0; v < maxVoices; ++v)
        {
            gain[v].snapToTarget();
            delayMs[v] = targetDelayMs (v);
        }
        width.snapToTarget();
        driftAmount.snapToTarget();
    }

    /** One sample of the lead (mono) in, the doubles (stereo) out. */
    void process (float input, float& outLeft, float& outRight) noexcept
    {
        line.push (input);

        const float w = width.next();
        const float drift = driftAmount.next();
        const float msToSamples = static_cast<float> (sampleRate * 0.001);
        const float slew = timeSlewPerSample / msToSamples; // in ms per sample

        float left = 0.0f, right = 0.0f, power = 0.0f;
        for (size_t v = 0; v < maxVoices; ++v)
        {
            const float g = gain[v].next();
            const float t = timing[v].next();
            const float l = level[v].next();
            delayMs[v] += std::clamp (targetDelayMs (v) - delayMs[v], -slew, slew);
            power += g * g;
            if (g <= 0.0f)
                continue;

            const float delay = (delayMs[v] + drift * driftDelayMs * t) * msToSamples;
            const float levelGain = 1.0f + drift * (dbToGain (driftLevelDb) - 1.0f) * l;
            const float x = g * levelGain * voices[v].process (line, delay);

            // Equal-power pan.
            const float angle = (1.0f + w * specs[v].pan) * static_cast<float> (pi) * 0.25f;
            left += x * std::cos (angle);
            right += x * std::sin (angle);
        }

        // n doubles at equal power carry n/2 of the lead's power per channel: scale back to one.
        const float norm = std::sqrt (2.0f / std::max (power, 1.0f));
        outLeft = highCut.processSample (0, lowCut.processSample (0, left * norm));
        outRight = highCut.processSample (1, lowCut.processSample (1, right * norm));
    }

    const Settings& getSettings() const noexcept { return settings; }
    const Svf& getLowCut() const noexcept { return lowCut; }
    const Svf& getHighCut() const noexcept { return highCut; }

    /** The delay of double v at this moment without drift, in ms (for tests). */
    float getDelayMs (int v) const noexcept { return delayMs[static_cast<size_t> (v)]; }

private:
    float targetDelayMs (size_t v) const noexcept
    {
        // Leave room for the head's sweep and the drift, so a head never reads the future.
        const float minimum = DoublerVoice::centrePhase * DoublerVoice::windowMs + driftDelayMs + 0.2f;
        return std::max (minimum, settings.timeMs * specs[v].timeFactor);
    }

    void applyFilters() noexcept
    {
        const float nyquistGuard = static_cast<float> (sampleRate) * 0.45f;
        lowCut.setParameters (Svf::Type::highPass, std::clamp (settings.lowCutHz, 10.0f, nyquistGuard), 0.7071f);
        highCut.setParameters (Svf::Type::lowPass, std::clamp (settings.highCutHz, 200.0f, nyquistGuard), 0.7071f);
    }

    double sampleRate = 48000.0;
    Settings settings;
    DoublerDelayLine line;
    std::array<DoublerVoice, maxVoices> voices;
    std::array<DriftNoise, maxVoices> timing, level;
    std::array<Smoother, maxVoices> gain;
    std::array<float, maxVoices> delayMs {};
    Smoother width, driftAmount;
    Svf lowCut, highCut;
};

} // namespace analog::dsp
