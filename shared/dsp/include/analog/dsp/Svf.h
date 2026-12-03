#pragma once

// Topology-preserving-transform (TPT / "ZDF") state variable filter after
// Andrew Simper (Cytomic), "Linear Trapezoidal Integrated SVF".
//
// Why this filter: it behaves like the analog prototype up to Nyquist (no
// cramping of bells and shelves), stays stable under fast modulation and gives
// all the classic console EQ shapes from one structure. It is the base for the
// sidechain filter of the compressor and for the channel EQ later.

#include "Math.h"

#include <array>
#include <cmath>

namespace analog::dsp
{

class Svf
{
public:
    enum class Type
    {
        lowPass,
        highPass,
        bandPass,
        bell,
        lowShelf,
        highShelf
    };

    static constexpr int maxChannels = 2;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        updateCoefficients();
        reset();
    }

    void reset() noexcept
    {
        ic1eq.fill (0.0f);
        ic2eq.fill (0.0f);
    }

    /** gainDb is only used by bell and shelf types. */
    void setParameters (Type newType, float newFrequency, float newQ, float newGainDb = 0.0f) noexcept
    {
        type = newType;
        frequency = newFrequency;
        q = std::max (0.025f, newQ);
        gainDb = newGainDb;
        updateCoefficients();
    }

    float processSample (int channel, float v0) noexcept
    {
        auto& s1 = ic1eq[static_cast<size_t> (channel)];
        auto& s2 = ic2eq[static_cast<size_t> (channel)];

        const float v3 = v0 - s2;
        const float v1 = a1 * s1 + a2 * v3;
        const float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;

        return m0 * v0 + m1 * v1 + m2 * v2;
    }

    /** Magnitude response of the current settings, useful for tests and EQ curve drawing. */
    double magnitudeAt (double hz) const noexcept
    {
        // The trapezoidal SVF equals the bilinear transform of the analog prototype,
        // so evaluate the prototype at the pre-warped, cutoff-normalised frequency.
        const double w = std::tan (pi * hz / sampleRate) / static_cast<double> (g);
        const double kk = static_cast<double> (k);

        // H(s) = (m0 * s^2 + m1 * s + m2) / (s^2 + k s + 1), with s = j w (normalised)
        // (m0 multiplies the input, m1 the band output s/D, m2 the low output 1/D).
        const double re = 1.0 - w * w;
        const double im = kk * w;
        const double numRe = static_cast<double> (m0) * re + static_cast<double> (m2);
        const double numIm = static_cast<double> (m0) * im + static_cast<double> (m1) * w;
        return std::sqrt ((numRe * numRe + numIm * numIm) / (re * re + im * im));
    }

private:
    void updateCoefficients() noexcept
    {
        const double nyquistSafe = std::min (static_cast<double> (frequency), sampleRate * 0.49);
        const double A = std::pow (10.0, static_cast<double> (gainDb) / 40.0);
        double gd = std::tan (pi * nyquistSafe / sampleRate);
        double kd = 1.0 / static_cast<double> (q);

        double c0 = 0.0, c1 = 0.0, c2 = 0.0;

        switch (type)
        {
            case Type::lowPass:   c0 = 0.0; c1 = 0.0;  c2 = 1.0; break;
            case Type::highPass:  c0 = 1.0; c1 = -kd;  c2 = -1.0; break;
            case Type::bandPass:  c0 = 0.0; c1 = 1.0;  c2 = 0.0; break;
            case Type::bell:
                kd = 1.0 / (static_cast<double> (q) * A);
                c0 = 1.0; c1 = kd * (A * A - 1.0); c2 = 0.0;
                break;
            case Type::lowShelf:
                gd /= std::sqrt (A);
                c0 = 1.0; c1 = kd * (A - 1.0); c2 = A * A - 1.0;
                break;
            case Type::highShelf:
                gd *= std::sqrt (A);
                c0 = A * A; c1 = kd * (1.0 - A) * A; c2 = 1.0 - A * A;
                break;
        }

        const double d1 = 1.0 / (1.0 + gd * (gd + kd));
        g = static_cast<float> (gd);
        k = static_cast<float> (kd);
        a1 = static_cast<float> (d1);
        a2 = static_cast<float> (gd * d1);
        a3 = static_cast<float> (gd * gd * d1);

        // Output = m0 * input + m1 * band + m2 * low (same mix for processSample and magnitudeAt).
        m0 = static_cast<float> (c0);
        m1 = static_cast<float> (c1);
        m2 = static_cast<float> (c2);
    }

    double sampleRate = 44100.0;
    Type type = Type::lowPass;
    float frequency = 1000.0f, q = 0.7071f, gainDb = 0.0f;

    float g = 0.0f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float m0 = 0.0f, m1 = 0.0f, m2 = 1.0f;

    std::array<float, maxChannels> ic1eq {}, ic2eq {};
};

} // namespace analog::dsp
