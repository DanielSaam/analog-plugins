#pragma once

// Volume-unit (VU) meter ballistics.
//
// A VU movement reads the full-wave rectified average of the signal through a
// damped mechanical system: a sudden steady tone takes 300 ms to reach 99 % of
// its final reading and overshoots it by about 1 to 1.5 %. Modelled here as a
// second-order low-pass on the rectified signal (natural frequency 13.4 rad/s,
// damping 0.81, which gives 300 ms to 99 % and 1.3 % overshoot).
//
// The reading is calibrated like the meter: a steady sine reads its RMS value
// (the rectified average of a sine is 2/pi of its peak, RMS is 1/sqrt(2)).
// Multi-channel input is averaged after rectification, as when a stereo signal
// is summed to one meter.

#include "Math.h"

#include <cmath>

namespace analog::dsp
{

class VuBallistics
{
public:
    static constexpr double naturalFrequency = 13.4; // rad/s
    static constexpr double damping = 0.81;
    static constexpr double sineCalibration = 1.1107207345395915; // pi / (2 sqrt 2)

    void prepare (double newSampleRate) noexcept
    {
        dt = 1.0 / newSampleRate;
        reset();
    }

    void reset() noexcept
    {
        position = 0.0;
        velocity = 0.0;
    }

    /** One frame of numChannels samples. */
    void processFrame (const float* frame, int numChannels) noexcept
    {
        double rectified = 0.0;
        for (int ch = 0; ch < numChannels; ++ch)
            rectified += std::abs (static_cast<double> (frame[ch]));
        if (numChannels > 0)
            rectified /= numChannels;

        // Semi-implicit Euler: stable and accurate at audio rates (w * dt is ~1e-4).
        const double w = naturalFrequency;
        const double accel = w * w * (rectified * sineCalibration - position) - 2.0 * damping * w * velocity;
        velocity += accel * dt;
        position += velocity * dt;
        if (! std::isfinite (position))
            reset();
    }

    /** The reading as a linear, RMS-equivalent level: a steady sine of peak A reads A / sqrt (2). */
    float getLevel() const noexcept { return static_cast<float> (position > 0.0 ? position : 0.0); }

    /** The reading in dB (RMS of a sine; a 0 dBFS sine reads -3 dB). */
    float getLevelDb() const noexcept { return gainToDb (getLevel(), -100.0f); }

private:
    double dt = 1.0 / 48000.0;
    double position = 0.0, velocity = 0.0;
};

} // namespace analog::dsp
