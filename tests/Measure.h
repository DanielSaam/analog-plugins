#pragma once

// Measurement helpers: sine generation and single-bin DFT, used like a
// bench audio analyser on the DSP blocks.

#include <analog/dsp/Math.h>

#include <cmath>
#include <vector>

namespace measure
{

inline std::vector<float> sine (double freq, double sampleRate, int numSamples, float amplitude)
{
    std::vector<float> out (static_cast<size_t> (numSamples));
    for (int i = 0; i < numSamples; ++i)
        out[static_cast<size_t> (i)] = amplitude * static_cast<float> (std::sin (2.0 * analog::dsp::pi * freq * i / sampleRate));
    return out;
}

/** Amplitude of one frequency component (Hann-windowed DFT bin) of signal[start, start + length). */
inline double amplitudeAt (const std::vector<float>& signal, int start, int length, double freq, double sampleRate)
{
    double re = 0.0, im = 0.0, windowSum = 0.0;

    for (int i = 0; i < length; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * analog::dsp::pi * i / (length - 1));
        const double phase = 2.0 * analog::dsp::pi * freq * i / sampleRate;
        const double x = signal[static_cast<size_t> (start + i)];
        re += w * x * std::cos (phase);
        im -= w * x * std::sin (phase);
        windowSum += w;
    }

    return 2.0 * std::sqrt (re * re + im * im) / windowSum;
}

inline double mean (const std::vector<float>& signal, int start, int length)
{
    double sum = 0.0;
    for (int i = start; i < start + length; ++i)
        sum += signal[static_cast<size_t> (i)];
    return sum / length;
}

} // namespace measure
