#pragma once

// Output soft clipper with a ceiling.
//
// Below the knee the signal passes untouched (bit-transparent). Above it a tanh
// segment bends the waveform smoothly towards the ceiling, with slope 1 at the
// knee so there is no kink. The output never exceeds the ceiling.
//
//   knee = ceiling * (1 - maxKneeDepth * softness)
//   |y|  = knee + (ceiling - knee) * tanh ((|x| - knee) / (ceiling - knee))   for |x| > knee
//
// softness 0 is a hard clipper, 1 starts bending about 10 dB below the ceiling.
// Memoryless and symmetric (odd harmonics only). Run it at an oversampled rate;
// the downsampling filter then removes the harmonics above Nyquist, which lets
// peaks rise a little over the ceiling again (about 1-2 dB on dense, bright
// material), so a plugin that promises a ceiling needs a hard limit after it.

#include "Math.h"

#include <algorithm>
#include <cmath>

namespace analog::dsp
{

class SoftClipper
{
public:
    static constexpr float maxKneeDepth = 0.7f;
    static constexpr float smoothingMs = 20.0f;

    struct Settings
    {
        float ceilingDb = -1.0f;
        float softness = 0.5f; // 0..1
    };

    SoftClipper() noexcept
    {
        setSettings ({});
        ceiling.snapToTarget();
        knee.snapToTarget();
    }

    void prepare (double sampleRate) noexcept
    {
        ceiling.prepare (sampleRate, smoothingMs);
        knee.prepare (sampleRate, smoothingMs);
        ceiling.snapToTarget();
        knee.snapToTarget();
    }

    void setSettings (const Settings& s) noexcept
    {
        const float c = dbToGain (std::min (0.0f, s.ceilingDb));
        ceiling.setTarget (c);
        knee.setTarget (c * (1.0f - maxKneeDepth * std::clamp (s.softness, 0.0f, 1.0f)));
    }

    /** Static curve for one sample. */
    static float clip (float x, float ceilingGain, float kneeGain) noexcept
    {
        const float a = std::abs (x);
        if (a <= kneeGain)
            return x;

        const float span = ceilingGain - kneeGain;
        const float y = span > 1.0e-7f ? kneeGain + span * std::tanh ((a - kneeGain) / span) : ceilingGain;
        return std::copysign (std::min (y, ceilingGain), x);
    }

    /** Processes one sample frame in place. Returns how far the loudest channel was
        pulled down, in dB (0 when nothing was clipped). */
    float processFrame (float* frame, int numChannels) noexcept
    {
        const float c = ceiling.next();
        const float k = knee.next();
        float reduction = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = frame[ch];
            if (std::abs (x) <= k)
                continue;

            const float y = clip (x, c, k);
            reduction = std::max (reduction, gainToDb (std::abs (x)) - gainToDb (std::abs (y)));
            frame[ch] = y;
        }

        return reduction;
    }

    /** Current (smoothed) ceiling as linear gain, e.g. for a safety limit after downsampling. */
    float getCeilingGain() const noexcept { return ceiling.getCurrent(); }

private:
    Smoother ceiling, knee;
};

} // namespace analog::dsp
