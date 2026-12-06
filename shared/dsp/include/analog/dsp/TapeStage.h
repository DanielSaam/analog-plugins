#pragma once

// Gentle mastering tape stage: the record/playback colour of a tape machine
// without its noise and wow.
//
//   pre-emphasis (high shelf, +6 dB above ~4 kHz)
//     -> asymmetric soft saturation (mostly 3rd, some 2nd harmonic)
//     -> de-emphasis (the exact inverse shelf)
//     -> head bump (a broad lift around 80 Hz) and a slight top-end loss
//
// The emphasis pair makes highs saturate earlier than lows, as on tape: loud
// cymbals soften first while the bass stays round. Emphasis and de-emphasis are
// exact inverses, so small signals pass flat apart from bump and top-end loss.
//
// drive 0 is bit-transparent. The saturated path is crossfaded in with the
// drive, the curve's small-signal gain is 1, and the curve's DC offset is
// removed by a DC blocker on the difference signal (as in Saturation).
// Run it oversampled: the curve creates harmonics above Nyquist.

#include "Math.h"
#include "Svf.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace analog::dsp
{

class TapeStage
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float maxDriveDb = 10.0f;
    static constexpr float maxBias = 0.12f;
    static constexpr float emphasisHz = 4000.0f;
    static constexpr float emphasisDb = 6.0f;
    static constexpr float bumpHz = 80.0f;
    static constexpr float maxBumpDb = 1.2f;
    static constexpr float lossHz = 16000.0f;
    static constexpr float maxLossDb = -1.0f;
    static constexpr float dcBlockHz = 5.0f;
    static constexpr float smoothingMs = 30.0f;
    static constexpr int coefficientUpdateInterval = 32;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        emphasis.prepare (sampleRate);
        deEmphasis.prepare (sampleRate);
        bump.prepare (sampleRate);
        loss.prepare (sampleRate);
        emphasis.setParameters (Svf::Type::highShelf, emphasisHz, 0.5f, emphasisDb);
        deEmphasis.setParameters (Svf::Type::highShelf, emphasisHz, 0.5f, -emphasisDb);
        dcCoeff = static_cast<float> (std::exp (-2.0 * pi * dcBlockHz / sampleRate));
        drive.prepare (sampleRate, smoothingMs);
        drive.snapToTarget();
        updateCurve();
        updateFilters();
        reset();
    }

    void reset() noexcept
    {
        emphasis.reset();
        deEmphasis.reset();
        bump.reset();
        loss.reset();
        dcX1.fill (0.0f);
        dcY1.fill (0.0f);
    }

    /** Jumps to the drive set last, without gliding. */
    void snapToTargets() noexcept
    {
        drive.snapToTarget();
        updateCurve();
        updateFilters();
    }

    /** amount 0..1. Smoothed internally. */
    void setDrive (float amount) noexcept { drive.setTarget (std::clamp (amount, 0.0f, 1.0f)); }

    void processFrame (float* frame, int numChannels) noexcept
    {
        const bool moving = drive.isSmoothing();
        const float d = drive.next();
        if (moving)
        {
            updateCurve();
            if (++counter >= coefficientUpdateInterval)
            {
                counter = 0;
                updateFilters();
            }
        }
        else if (counter != 0)
        {
            counter = 0;
            updateFilters(); // land exactly on the target
        }

        if (d <= 0.0f)
        {
            if (! idle)
            {
                reset();
                idle = true;
            }
            return;
        }
        idle = false;

        for (int ch = 0; ch < std::min (numChannels, maxChannels); ++ch)
        {
            const auto c = static_cast<size_t> (ch);
            const float x = frame[ch];
            const float e = emphasis.processSample (ch, x);
            const float saturated = (std::tanh (preGain * e + bias) - tanhBias) * normalise;
            const float wet = deEmphasis.processSample (ch, saturated);

            // DC blocker on the difference, so the clean path stays untouched.
            const float diff = wet - x;
            const float y = diff - dcX1[c] + dcCoeff * dcY1[c];
            dcX1[c] = diff;
            dcY1[c] = y;

            frame[ch] = loss.processSample (ch, bump.processSample (ch, x + d * y));
        }
    }

    /** Static curve (no emphasis or filters), for tests and drawing. */
    static float shape (float x, float amount) noexcept
    {
        if (amount <= 0.0f)
            return x;
        const float g = dbToGain (maxDriveDb * amount);
        const float b = maxBias * amount;
        const float tb = std::tanh (b);
        return (std::tanh (g * x + b) - tb) / (g * (1.0f - tb * tb));
    }

    /** Small-signal magnitude response at the current drive (bump and top-end loss). */
    double magnitudeAt (double hz) const noexcept { return bump.magnitudeAt (hz) * loss.magnitudeAt (hz); }

private:
    void updateCurve() noexcept
    {
        const float d = drive.getCurrent();
        preGain = dbToGain (maxDriveDb * d);
        bias = maxBias * d;
        tanhBias = std::tanh (bias);
        normalise = 1.0f / (preGain * (1.0f - tanhBias * tanhBias));
    }

    void updateFilters() noexcept
    {
        const float d = drive.getCurrent();
        bump.setParameters (Svf::Type::bell, bumpHz, 0.7f, maxBumpDb * d);
        loss.setParameters (Svf::Type::highShelf, std::min (lossHz, static_cast<float> (sampleRate * 0.45)), 0.5f, maxLossDb * d);
    }

    double sampleRate = 44100.0;
    Svf emphasis, deEmphasis, bump, loss;
    Smoother drive;
    float preGain = 1.0f, bias = 0.0f, tanhBias = 0.0f, normalise = 1.0f, dcCoeff = 0.0f;
    std::array<float, maxChannels> dcX1 {}, dcY1 {};
    int counter = 0;
    bool idle = true;
};

} // namespace analog::dsp
