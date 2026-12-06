#pragma once

// Split-band (dynamic shelf) de-esser.
//
// Detection: a 12 dB/oct high-pass at the set frequency isolates the sibilance
// band, its level drives a fast compressor.
// Reduction: a TPT high shelf at the same frequency whose gain follows the
// gain reduction sample by sample. At 0 dB the shelf is exactly transparent, so
// an idle de-esser does not touch the signal, and when it works only the band
// above the frequency is turned down.
// (Subtracting the high-pass band from the input instead does not work well:
// the high-pass output is phase shifted, so it only partially cancels.)
// Listen mode outputs the detected band alone, to find the right frequency.

#include "Compressor.h"
#include "Math.h"
#include "Svf.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace analog::dsp
{

class DeEsser
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float ratio = 4.0f;
    static constexpr float kneeDb = 4.0f;
    static constexpr float attackMs = 0.5f;
    static constexpr float releaseMs = 60.0f;
    static constexpr float maxReductionDb = 18.0f;

    struct Settings
    {
        float frequency = 6000.0f;
        float thresholdDb = -30.0f;
        bool listen = false;
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        highPass.prepare (sampleRate);
        compressor.prepare (sampleRate);
        listenMix.prepare (sampleRate, 10.0f);
        frequency = -1.0f;
        applySettings();
        listenMix.snapToTarget();
        reset();
    }

    void reset() noexcept
    {
        highPass.reset();
        compressor.reset();
        ic1.fill (0.0f);
        ic2.fill (0.0f);
    }

    void setSettings (const Settings& newSettings) noexcept
    {
        settings = newSettings;
        applySettings();
    }

    /** Processes one sample frame in place (numChannels <= 2). Returns gain reduction of the band in dB. */
    float processFrame (float* frame, int numChannels) noexcept
    {
        std::array<float, maxChannels> band {};
        float level = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            band[static_cast<size_t> (ch)] = highPass.processSample (ch, frame[ch]);
            level = std::max (level, std::abs (band[static_cast<size_t> (ch)]));
        }

        const float grDb = std::min (maxReductionDb, compressor.processSample (level));
        updateShelf (grDb);
        const float listen = listenMix.next();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float b = band[static_cast<size_t> (ch)];
            const float processed = shelfSample (ch, frame[ch]);
            frame[ch] = processed + listen * (b - processed);
        }

        return grDb;
    }

private:
    // Simper high shelf (see Svf.h), with the gain-dependent coefficients inlined so
    // they can be updated every sample without the tan() of the frequency.
    void updateShelf (float grDb) noexcept
    {
        const float A = dbToGain (-0.5f * grDb); // shelf gain A^2 = -grDb
        const float g = tanW * std::sqrt (A);
        const float k = shelfK;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        m0 = A * A;
        m1 = k * (1.0f - A) * A;
        m2 = 1.0f - A * A;
    }

    float shelfSample (int channel, float v0) noexcept
    {
        auto& s1 = ic1[static_cast<size_t> (channel)];
        auto& s2 = ic2[static_cast<size_t> (channel)];
        const float v3 = v0 - s2;
        const float v1 = a1 * s1 + a2 * v3;
        const float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        return m0 * v0 + m1 * v1 + m2 * v2;
    }

    void applySettings() noexcept
    {
        if (std::abs (settings.frequency - frequency) > 0.01f)
        {
            frequency = settings.frequency;
            highPass.setParameters (Svf::Type::highPass, frequency, 0.7071f);
            tanW = static_cast<float> (std::tan (pi * std::min (static_cast<double> (frequency), sampleRate * 0.49) / sampleRate));
            updateShelf (0.0f);
        }

        CompressorSettings c;
        c.thresholdDb = settings.thresholdDb;
        c.ratio = ratio;
        c.kneeDb = kneeDb;
        c.attackMs = attackMs;
        c.releaseMs = releaseMs;
        compressor.setSettings (c);

        listenMix.setTarget (settings.listen ? 1.0f : 0.0f);
    }

    double sampleRate = 44100.0;
    Settings settings;
    Svf highPass;
    float frequency = -1.0f;
    Compressor compressor;
    Smoother listenMix;

    static constexpr float shelfK = 1.4142136f; // Q = 0.7071
    float tanW = 0.0f;
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;
    std::array<float, maxChannels> ic1 {}, ic2 {};
};

} // namespace analog::dsp
