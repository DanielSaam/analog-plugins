#pragma once

// Feed-forward VCA-style compressor core.
//
// Signal flow per sample:
//   sidechain level (linear, already filtered/linked by the caller)
//     -> dB -> static gain computer (threshold / ratio / soft knee)
//     -> gain reduction in dB -> attack/release ballistics (log domain)
//     -> gain reduction in dB (>= 0) returned to the caller
//
// Ballistics run on the gain reduction in the log domain ("smooth branching"
// detector, Giannoulis/Massberg/Reiss 2012). Attack and release times are
// one-pole time constants (63 %), like the time constants printed on the
// front panel of hardware bus compressors.
//
// Auto release models the program-dependent dual time-constant release of
// classic VCA bus compressors: a fast branch recovers quickly after short
// transients, a slow branch charges up during sustained compression and
// makes the recovery slower when the compressor has been working for a while.

#include "Math.h"

#include <algorithm>

namespace analog::dsp
{

struct CompressorSettings
{
    float thresholdDb = -10.0f;
    float ratio = 4.0f;
    float kneeDb = 2.0f;
    float attackMs = 3.0f;
    float releaseMs = 300.0f;
    bool autoRelease = false;

    /** Extra negative slope above threshold (0 = normal). Values > 0 make the output
        level fall as the input rises further, like an over-compressing FET compressor
        in "all buttons in" mode. */
    float overCompression = 0.0f;
};

class Compressor
{
public:
    // Auto-release constants (ms). Tuned by ear on drum and mix buses, adjust here.
    static constexpr float autoFastReleaseMs = 80.0f;
    static constexpr float autoSlowAttackMs = 400.0f;
    static constexpr float autoSlowReleaseMs = 1500.0f;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        updateCoefficients();
        reset();
    }

    void reset() noexcept
    {
        fastState = 0.0f;
        slowState = 0.0f;
    }

    void setSettings (const CompressorSettings& newSettings) noexcept
    {
        settings = newSettings;
        settings.ratio = std::max (1.0f, settings.ratio);
        settings.kneeDb = std::max (0.0f, settings.kneeDb);
        settings.overCompression = std::max (0.0f, settings.overCompression);
        updateCoefficients();
    }

    const CompressorSettings& getSettings() const noexcept { return settings; }

    /** Static transfer curve: input level in dB -> output level in dB. */
    static float computeOutputLevelDb (float inputDb, const CompressorSettings& s) noexcept
    {
        const float overshoot = inputDb - s.thresholdDb;
        const float slope = 1.0f / s.ratio - 1.0f - s.overCompression;

        if (2.0f * overshoot < -s.kneeDb)
            return inputDb;

        if (s.kneeDb > 0.0f && 2.0f * std::abs (overshoot) <= s.kneeDb)
        {
            const float x = overshoot + 0.5f * s.kneeDb;
            return inputDb + slope * x * x / (2.0f * s.kneeDb);
        }

        return s.thresholdDb + (1.0f + slope) * overshoot;
    }

    /** Takes the (linear, non-negative) sidechain level of one sample and returns
        the smoothed gain reduction in dB (0 = no reduction, positive values = reduction). */
    float processSample (float sidechainLevel) noexcept
    {
        const float inDb = gainToDb (sidechainLevel);
        const float targetGr = inDb - computeOutputLevelDb (inDb, settings);

        // Fast (or only) branch: attack when the reduction grows, release when it shrinks.
        const float fastCoeff = targetGr > fastState ? attackCoeff : releaseCoeff;
        fastState = targetGr + fastCoeff * (fastState - targetGr);

        if (! settings.autoRelease)
            return fastState;

        // Slow branch follows the gain reduction the signal asks for (not the decaying fast
        // branch), so it only charges up while the signal is actually above threshold.
        const float slowCoeff = targetGr > slowState ? slowAttackCoeff : slowReleaseCoeff;
        slowState = targetGr + slowCoeff * (slowState - targetGr);

        return std::max (fastState, slowState);
    }

    float getCurrentGainReductionDb() const noexcept
    {
        return settings.autoRelease ? std::max (fastState, slowState) : fastState;
    }

private:
    void updateCoefficients() noexcept
    {
        attackCoeff = timeToCoeff (settings.attackMs, sampleRate);
        releaseCoeff = timeToCoeff (settings.autoRelease ? autoFastReleaseMs : settings.releaseMs, sampleRate);
        slowAttackCoeff = timeToCoeff (autoSlowAttackMs, sampleRate);
        slowReleaseCoeff = timeToCoeff (autoSlowReleaseMs, sampleRate);
    }

    double sampleRate = 44100.0;
    CompressorSettings settings;

    float attackCoeff = 0.0f, releaseCoeff = 0.0f;
    float slowAttackCoeff = 0.0f, slowReleaseCoeff = 0.0f;
    float fastState = 0.0f, slowState = 0.0f;
};

} // namespace analog::dsp
