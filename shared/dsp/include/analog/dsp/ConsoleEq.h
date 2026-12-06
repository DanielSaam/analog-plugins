#pragma once

// Four-band console channel EQ: low shelf, two parametric mids, high shelf.
// Built from TPT state variable filters, so the bands keep their analog shape
// up to Nyquist and can be moved smoothly. Frequency, gain and Q are smoothed
// (frequency in the log domain) and coefficients are recomputed every few
// samples while a control moves. A band at 0 dB is exactly transparent.

#include "Math.h"
#include "Svf.h"

#include <array>
#include <cmath>

namespace analog::dsp
{

class ConsoleEq
{
public:
    enum Band { lf = 0, lmf, hmf, hf, numBands };

    struct BandSettings
    {
        float frequency = 1000.0f;
        float gainDb = 0.0f;
        float q = 0.7071f;
    };

    using Settings = std::array<BandSettings, numBands>;

    static constexpr float smoothingMs = 30.0f;
    static constexpr int coefficientUpdateInterval = 16;

    static Settings defaultSettings() noexcept
    {
        return { BandSettings { 100.0f, 0.0f, 0.7071f }, BandSettings { 300.0f, 0.0f, 1.0f },
                 BandSettings { 3500.0f, 0.0f, 1.0f }, BandSettings { 10000.0f, 0.0f, 0.7071f } };
    }

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        for (auto& b : bands)
        {
            b.filter.prepare (sampleRate);
            b.logFreq.prepare (sampleRate, smoothingMs);
            b.gainDb.prepare (sampleRate, smoothingMs);
            b.q.prepare (sampleRate, smoothingMs);
        }

        applySettings (true);
        reset();
    }

    void reset() noexcept
    {
        for (auto& b : bands)
            b.filter.reset();
    }

    void setSettings (const Settings& newSettings) noexcept
    {
        settings = newSettings;
        applySettings (false);
    }

    /** Advance the smoothers. Call once per sample frame before processSample(). */
    void tick() noexcept
    {
        bool moving = false;
        for (auto& b : bands)
        {
            moving = moving || b.logFreq.isSmoothing() || b.gainDb.isSmoothing() || b.q.isSmoothing();
            b.logFreq.next();
            b.gainDb.next();
            b.q.next();
        }

        if (moving && ++samplesSinceUpdate >= coefficientUpdateInterval)
            updateCoefficients();
    }

    float processSample (int channel, float x) noexcept
    {
        for (auto& b : bands)
            x = b.filter.processSample (channel, x);
        return x;
    }

    /** Combined magnitude response of the current (smoothed) settings. */
    double magnitudeAt (double hz) const noexcept
    {
        double m = 1.0;
        for (const auto& b : bands)
            m *= b.filter.magnitudeAt (hz);
        return m;
    }

private:
    static Svf::Type typeFor (int band) noexcept
    {
        return band == lf ? Svf::Type::lowShelf : band == hf ? Svf::Type::highShelf : Svf::Type::bell;
    }

    void applySettings (bool snap) noexcept
    {
        for (size_t i = 0; i < bands.size(); ++i)
        {
            auto& b = bands[i];
            b.logFreq.setTarget (std::log2 (std::max (10.0f, settings[i].frequency)));
            b.gainDb.setTarget (settings[i].gainDb);
            b.q.setTarget (std::max (0.1f, settings[i].q));

            if (snap)
            {
                b.logFreq.snapToTarget();
                b.gainDb.snapToTarget();
                b.q.snapToTarget();
            }
        }

        updateCoefficients();
    }

    void updateCoefficients() noexcept
    {
        samplesSinceUpdate = 0;
        for (size_t i = 0; i < bands.size(); ++i)
        {
            auto& b = bands[i];
            b.filter.setParameters (typeFor (static_cast<int> (i)), std::exp2 (b.logFreq.getCurrent()),
                                    b.q.getCurrent(), b.gainDb.getCurrent());
        }
    }

    struct BandState
    {
        Svf filter;
        Smoother logFreq, gainDb, q;
    };

    double sampleRate = 44100.0;
    Settings settings = defaultSettings();
    std::array<BandState, numBands> bands;
    int samplesSinceUpdate = 0;
};

} // namespace analog::dsp
