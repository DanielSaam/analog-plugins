#pragma once

// Memoryless soft saturation modelled loosely on an overdriven VCA / output
// stage: a tanh curve with a small bias, so it produces mostly odd harmonics
// plus a little 2nd harmonic, like a slightly unbalanced analog stage.
//
// - Small-signal gain is normalised to 1, so the "drive" control adds colour
//   without changing the level of quiet material.
// - drive = 0 is bit-transparent (the saturated path is crossfaded in).
// - The DC offset created by the bias is removed by a DC blocker that only
//   sees the saturation difference signal, so drive = 0 stays transparent.
//
// Run it at an oversampled rate: the curve creates harmonics above Nyquist.

#include "Math.h"

#include <array>
#include <cmath>

namespace analog::dsp
{

class Saturation
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float maxDriveDb = 12.0f;  // gain into the curve at drive = 1
    static constexpr float maxBias = 0.15f;     // asymmetry at drive = 1
    static constexpr float dcBlockHz = 5.0f;
    static constexpr float driveSmoothingMs = 20.0f;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        dcCoeff = static_cast<float> (std::exp (-2.0 * pi * dcBlockHz / sampleRate));
        smoothCoeff = timeToCoeff (driveSmoothingMs, sampleRate);
        currentDrive = targetDrive;
        updateCurve (currentDrive);
        reset();
    }

    void reset() noexcept
    {
        dcX1.fill (0.0f);
        dcY1.fill (0.0f);
    }

    /** amount in [0, 1]. Changes are smoothed internally. */
    void setDrive (float amount) noexcept { targetDrive = std::clamp (amount, 0.0f, 1.0f); }

    /** Advance the drive smoother by one sample. Call once per sample frame, before
        processing the channels of that frame. */
    void tick() noexcept
    {
        if (! smoothing && std::abs (currentDrive - targetDrive) < 1.0e-6f)
            return;

        currentDrive = targetDrive + smoothCoeff * (currentDrive - targetDrive);
        smoothing = std::abs (currentDrive - targetDrive) >= 1.0e-5f;

        if (! smoothing)
            currentDrive = targetDrive;

        updateCurve (currentDrive);
    }

    float processSample (int channel, float x) noexcept
    {
        const auto ch = static_cast<size_t> (channel);

        if (currentDrive <= 0.0f)
        {
            // The wet path is weighted by drive, so clearing the state here is silent,
            // and re-enabling starts from a clean state with drive ramping up from 0.
            dcX1[ch] = 0.0f;
            dcY1[ch] = 0.0f;
            return x;
        }

        const float saturated = (std::tanh (preGain * x + bias) - tanhBias) * normalise;
        const float diff = saturated - x;

        // One-pole DC blocker on the difference signal.
        const float y = diff - dcX1[ch] + dcCoeff * dcY1[ch];
        dcX1[ch] = diff;
        dcY1[ch] = y;

        return x + currentDrive * y;
    }

    /** Static curve without crossfade/DC blocker, for tests and drawing. */
    static float shape (float x, float drive) noexcept
    {
        if (drive <= 0.0f)
            return x;

        const float g = dbToGain (maxDriveDb * drive);
        const float b = maxBias * drive;
        const float tb = std::tanh (b);
        return (std::tanh (g * x + b) - tb) / (g * (1.0f - tb * tb));
    }

private:
    void updateCurve (float drive) noexcept
    {
        preGain = dbToGain (maxDriveDb * drive);
        bias = maxBias * drive;
        tanhBias = std::tanh (bias);
        normalise = 1.0f / (preGain * (1.0f - tanhBias * tanhBias));
    }

    double sampleRate = 44100.0;
    float targetDrive = 0.0f, currentDrive = 0.0f, smoothCoeff = 0.0f;
    bool smoothing = false;
    float preGain = 1.0f, bias = 0.0f, tanhBias = 0.0f, normalise = 1.0f;
    float dcCoeff = 0.0f;
    std::array<float, maxChannels> dcX1 {}, dcY1 {};
};

} // namespace analog::dsp
