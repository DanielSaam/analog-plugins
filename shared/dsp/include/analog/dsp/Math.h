#pragma once

// Small numeric helpers shared by all DSP blocks. No JUCE dependency on purpose:
// everything under shared/dsp must stay testable as plain C++.

#include <algorithm>
#include <cmath>

namespace analog::dsp
{

inline constexpr double pi = 3.14159265358979323846;

/** Linear gain -> decibels, clamped to a floor so silence does not give -inf. */
inline float gainToDb (float gain, float floorDb = -120.0f) noexcept
{
    return gain > 0.0f ? std::max (floorDb, 20.0f * std::log10 (gain)) : floorDb;
}

/** Decibels -> linear gain. Uses exp instead of pow, it is cheaper per sample. */
inline float dbToGain (float db) noexcept
{
    constexpr float ln10Over20 = 0.11512925464970228f;
    return std::exp (db * ln10Over20);
}

/** Coefficient of a one-pole smoother y += (1 - c) * (x - y) whose step response
    reaches 1 - 1/e (~63 %) after timeMs. timeMs <= 0 means "no smoothing". */
inline float timeToCoeff (float timeMs, double sampleRate) noexcept
{
    if (timeMs <= 0.0f || sampleRate <= 0.0)
        return 0.0f;

    return static_cast<float> (std::exp (-1.0 / (static_cast<double> (timeMs) * 0.001 * sampleRate)));
}

} // namespace analog::dsp
