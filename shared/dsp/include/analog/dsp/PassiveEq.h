#pragma once

// Passive-style program EQ for mastering, in the manner of the classic tube
// program equalisers: a low band with separate BOOST and ATTEN controls on the
// same frequency switch, a broad high boost and a high attenuation shelf.
//
// Low band: BOOST is a slightly resonant low shelf at the selected frequency,
// ATTEN a gentler low shelf about 1.3 octaves higher. Used together they give
// the well-known curve of these units: the deep bass comes up while the low
// mids just above it dip, e.g. boost 10 / atten 10 at 60 Hz gives about +3 dB
// at 30 Hz and -4.7 dB at 120 Hz.
//
// Controls run 0..10 like the hardware; BOOST and HIGH ATTEN are in dB, LOW
// ATTEN reaches -7.5 dB at 10 (its shelf partly overlaps the boost).
//
// The EQ can work on left/right, or on the mid or the side signal only (M/S).
// Gains are smoothed and coefficients follow every few samples, so knobs can be
// moved during playback. All controls at 0 are exactly transparent.

#include "Math.h"
#include "Svf.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace analog::dsp
{

class PassiveEq
{
public:
    enum class Mode
    {
        stereo,
        mid,
        side
    };

    struct Settings
    {
        float lowFrequency = 60.0f;
        float lowBoost = 0.0f;   // 0..10 (dB)
        float lowAtten = 0.0f;   // 0..10
        float highFrequency = 10000.0f;
        float highBoost = 0.0f;  // 0..10 (dB)
        float highAttenFrequency = 10000.0f;
        float highAtten = 0.0f;  // 0..10 (dB)
        Mode mode = Mode::stereo;
    };

    static constexpr float lowBoostQ = 0.9f;
    static constexpr float lowAttenRatio = 2.5f; // atten shelf frequency / boost frequency
    static constexpr float lowAttenQ = 0.45f;
    static constexpr float lowAttenDbPerStep = 0.75f;
    static constexpr float highBoostQ = 0.7f;
    static constexpr float highAttenQ = 0.6f;
    static constexpr float smoothingMs = 30.0f;
    static constexpr int coefficientUpdateInterval = 16;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        for (auto* f : { &lowBoostFilter, &lowAttenFilter, &highBoostFilter, &highAttenFilter })
            f->prepare (sampleRate);
        for (auto* s : { &lowBoostDb, &lowAttenDb, &highBoostDb, &highAttenDb })
            s->prepare (sampleRate, smoothingMs);
        setSettings (settings);
        for (auto* s : { &lowBoostDb, &lowAttenDb, &highBoostDb, &highAttenDb })
            s->snapToTarget();
        updateFilters();
        reset();
    }

    void reset() noexcept
    {
        for (auto* f : { &lowBoostFilter, &lowAttenFilter, &highBoostFilter, &highAttenFilter })
            f->reset();
    }

    void setSettings (const Settings& s) noexcept
    {
        if (s.mode != settings.mode)
            reset(); // the filters now see another signal

        const auto differs = [] (float a, float b) { return a < b || a > b; };
        const bool frequencyChanged = differs (s.lowFrequency, settings.lowFrequency) || differs (s.highFrequency, settings.highFrequency)
                                      || differs (s.highAttenFrequency, settings.highAttenFrequency);
        settings = s;
        lowBoostDb.setTarget (std::clamp (s.lowBoost, 0.0f, 10.0f));
        lowAttenDb.setTarget (-lowAttenDbPerStep * std::clamp (s.lowAtten, 0.0f, 10.0f));
        highBoostDb.setTarget (std::clamp (s.highBoost, 0.0f, 10.0f));
        highAttenDb.setTarget (-std::clamp (s.highAtten, 0.0f, 10.0f));
        if (frequencyChanged)
            updateFilters();
    }

    /** Jumps to the settings set last, without gliding. */
    void snapToTargets() noexcept
    {
        for (auto* g : { &lowBoostDb, &lowAttenDb, &highBoostDb, &highAttenDb })
            g->snapToTarget();
        updateFilters();
    }

    /** Processes one frame (1 or 2 channels) in place. */
    void processFrame (float* frame, int numChannels) noexcept
    {
        if (++sampleCounter >= coefficientUpdateInterval)
        {
            sampleCounter = 0;
            if (isSmoothing())
                updateFilters();
        }
        for (auto* s : { &lowBoostDb, &lowAttenDb, &highBoostDb, &highAttenDb })
            s->next();

        if (isBypassed())
        {
            wasBypassed = true;
            return;
        }
        if (wasBypassed)
        {
            reset(); // states are stale after a bypassed stretch
            wasBypassed = false;
        }

        if (numChannels < 2 || settings.mode == Mode::stereo)
        {
            for (int ch = 0; ch < std::min (numChannels, 2); ++ch)
                frame[ch] = processChannel (ch, frame[ch]);
            return;
        }

        const float mid = 0.5f * (frame[0] + frame[1]);
        const float side = 0.5f * (frame[0] - frame[1]);
        const float m = settings.mode == Mode::mid ? processChannel (0, mid) : mid;
        const float s = settings.mode == Mode::side ? processChannel (0, side) : side;
        frame[0] = m + s;
        frame[1] = m - s;
    }

    /** Magnitude response of the current (smoothed) settings, as one channel sees it. */
    double magnitudeAt (double hz) const noexcept
    {
        return lowBoostFilter.magnitudeAt (hz) * lowAttenFilter.magnitudeAt (hz) * highBoostFilter.magnitudeAt (hz)
               * highAttenFilter.magnitudeAt (hz);
    }

private:
    float processChannel (int ch, float x) noexcept
    {
        x = lowBoostFilter.processSample (ch, x);
        x = lowAttenFilter.processSample (ch, x);
        x = highBoostFilter.processSample (ch, x);
        return highAttenFilter.processSample (ch, x);
    }

    bool isSmoothing() const noexcept
    {
        return lowBoostDb.isSmoothing() || lowAttenDb.isSmoothing() || highBoostDb.isSmoothing() || highAttenDb.isSmoothing();
    }

    bool isBypassed() const noexcept
    {
        // Boosts are >= 0 and attenuations <= 0, so these mean "exactly 0".
        return lowBoostDb.getCurrent() <= 0.0f && lowAttenDb.getCurrent() >= 0.0f && highBoostDb.getCurrent() <= 0.0f
               && highAttenDb.getCurrent() >= 0.0f && ! isSmoothing();
    }

    void updateFilters() noexcept
    {
        const float nyquistSafe = static_cast<float> (sampleRate * 0.45);
        lowBoostFilter.setParameters (Svf::Type::lowShelf, settings.lowFrequency, lowBoostQ, lowBoostDb.getCurrent());
        lowAttenFilter.setParameters (Svf::Type::lowShelf, settings.lowFrequency * lowAttenRatio, lowAttenQ, lowAttenDb.getCurrent());
        highBoostFilter.setParameters (Svf::Type::bell, std::min (settings.highFrequency, nyquistSafe), highBoostQ, highBoostDb.getCurrent());
        highAttenFilter.setParameters (Svf::Type::highShelf, std::min (settings.highAttenFrequency, nyquistSafe), highAttenQ,
                                       highAttenDb.getCurrent());
    }

    double sampleRate = 44100.0;
    Settings settings;
    Svf lowBoostFilter, lowAttenFilter, highBoostFilter, highAttenFilter;
    Smoother lowBoostDb, lowAttenDb, highBoostDb, highAttenDb;
    int sampleCounter = 0;
    bool wasBypassed = true;
};

} // namespace analog::dsp
