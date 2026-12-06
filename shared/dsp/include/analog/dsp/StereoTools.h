#pragma once

// Mid/side stereo width and "mono bass" for mastering.
//
// Width scales the side signal: 0 = mono, 1 = unchanged, 2 = side twice as loud.
// Mono bass removes the side signal below a frequency with a 4th-order
// Linkwitz-Riley high-pass (24 dB/oct), so the low end becomes mono (good for
// vinyl, clubs and mono playback) while the mid signal is never filtered: the
// mono sum stays exactly as it was. Switching mono bass on or off crossfades.
// Width 1 with mono bass off is bit-transparent.

#include "Math.h"
#include "Svf.h"

#include <algorithm>

namespace analog::dsp
{

class StereoTools
{
public:
    static constexpr float smoothingMs = 30.0f;

    struct Settings
    {
        float width = 1.0f;        // 0..2
        float monoBassHz = 0.0f;   // 0 = off
    };

    StereoTools() noexcept { width.setCurrentAndTarget (1.0f); }

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        for (auto* f : { &hp1, &hp2 })
            f->prepare (sampleRate);
        width.prepare (sampleRate, smoothingMs);
        monoAmount.prepare (sampleRate, smoothingMs);
        width.snapToTarget();
        monoAmount.snapToTarget();
        reset();
    }

    void reset() noexcept
    {
        hp1.reset();
        hp2.reset();
    }

    /** Jumps to the current settings without gliding (after reset or a preset load). */
    void snapToTargets() noexcept
    {
        width.snapToTarget();
        monoAmount.snapToTarget();
    }

    void setSettings (const Settings& s) noexcept
    {
        width.setTarget (std::clamp (s.width, 0.0f, 2.0f));
        if (s.monoBassHz > 0.0f)
        {
            if (s.monoBassHz < frequency || s.monoBassHz > frequency)
            {
                frequency = s.monoBassHz;
                hp1.setParameters (Svf::Type::highPass, frequency, 0.70710678f);
                hp2.setParameters (Svf::Type::highPass, frequency, 0.70710678f);
            }
            monoAmount.setTarget (1.0f);
        }
        else
        {
            monoAmount.setTarget (0.0f);
        }
    }

    /** Stereo frame in place. */
    void process (float& left, float& right) noexcept
    {
        const float w = width.next();
        const float m = monoAmount.next();

        if (! (w < 1.0f || w > 1.0f) && m <= 0.0f)
            return; // exactly width 1, mono bass faded out

        const float mid = 0.5f * (left + right);
        float side = 0.5f * (left - right);

        if (m > 0.0f)
        {
            const float filtered = hp2.processSample (0, hp1.processSample (0, side));
            side += m * (filtered - side);
        }
        else
        {
            reset();
        }

        side *= w;
        left = mid + side;
        right = mid - side;
    }

private:
    double sampleRate = 44100.0;
    Svf hp1, hp2;
    Smoother width, monoAmount;
    float frequency = 0.0f;
};

} // namespace analog::dsp
