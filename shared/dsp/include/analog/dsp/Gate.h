#pragma once

// Console channel gate / downward expander.
//
// Detection: linked peak level of all channels. Instant rise, then the peak is
// held for longer than one cycle of the lowest voice before it falls, so the
// detector does not ride the waveform (which would distort low voices).
//
// Gate mode: a two-state gate with hysteresis. It opens when the level rises
// above the threshold and only closes again once the level has stayed below
// threshold - hysteresis for the hold time. Closed means "range" dB down, not
// necessarily silence, so breaths can stay faintly audible.
//
// Expander mode: below threshold the level drops by (ratio - 1) dB per dB, down
// to the range, also with the hold time. Smoother than the gate for vocals.
//
// Ballistics run on the attenuation in dB: fixed fast attack (opening), user
// release (closing). The attenuation is applied as one gain to all channels.
// While open the gain is exactly 1, so an open gate is bit-transparent.

#include "Math.h"

#include <algorithm>
#include <cmath>

namespace analog::dsp
{

class Gate
{
public:
    static constexpr float attackMs = 0.5f;      // opening time constant
    static constexpr float holdMs = 30.0f;       // stays open this long after the level fell
    static constexpr float hysteresisDb = 6.0f;  // gate mode: closes at threshold - hysteresis
    static constexpr float expanderRatio = 2.0f; // expander mode: 1:2 below threshold
    static constexpr float detectorHoldMs = 15.0f; // > one period at 70 Hz
    static constexpr float detectorFallMs = 10.0f;

    struct Settings
    {
        float thresholdDb = -45.0f;
        float rangeDb = 20.0f;      // maximum attenuation, > 0
        float releaseMs = 150.0f;   // closing time constant
        bool expander = false;
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        attackCoeff = timeToCoeff (attackMs, sampleRate);
        detectorCoeff = timeToCoeff (detectorFallMs, sampleRate);
        holdSamples = static_cast<int> (holdMs * 0.001 * sampleRate);
        detectorHoldSamples = static_cast<int> (detectorHoldMs * 0.001 * sampleRate);
        applySettings();
        reset();
    }

    /** Starts open (no attenuation); closes after the hold time if the input is quiet. */
    void reset() noexcept
    {
        envelope = 0.0f;
        detectorCounter = 0;
        attenuationDb = 0.0f;
        open = true;
        holdCounter = 0;
    }

    void setSettings (const Settings& newSettings) noexcept
    {
        settings = newSettings;
        settings.rangeDb = std::max (0.0f, settings.rangeDb);
        applySettings();
    }

    /** Processes one sample frame in place. Returns the current attenuation in dB (>= 0). */
    float processFrame (float* frame, int numChannels) noexcept
    {
        float peak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            peak = std::max (peak, std::abs (frame[ch]));

        if (peak >= envelope)
        {
            envelope = peak;
            detectorCounter = 0;
        }
        else if (++detectorCounter > detectorHoldSamples)
        {
            envelope = peak + detectorCoeff * (envelope - peak);
        }
        const float levelDb = gainToDb (envelope);

        const float target = targetAttenuation (levelDb);
        const float coeff = target < attenuationDb ? attackCoeff : releaseCoeff;
        attenuationDb = target + coeff * (attenuationDb - target);
        if (attenuationDb < 1.0e-6f)
            attenuationDb = 0.0f;

        if (attenuationDb > 0.0f)
        {
            const float gain = dbToGain (-attenuationDb);
            for (int ch = 0; ch < numChannels; ++ch)
                frame[ch] *= gain;
        }

        return attenuationDb;
    }

    float getAttenuationDb() const noexcept { return attenuationDb; }

    /** Static expander curve: attenuation in dB for a steady level (no hold, no ballistics). */
    static float expanderAttenuation (float levelDb, const Settings& s) noexcept
    {
        return std::clamp ((s.thresholdDb - levelDb) * (expanderRatio - 1.0f), 0.0f, s.rangeDb);
    }

private:
    float targetAttenuation (float levelDb) noexcept
    {
        if (settings.expander)
        {
            const float want = expanderAttenuation (levelDb, settings);
            // Hold: after the level was above threshold, wait before attenuating.
            if (want <= 0.0f)
            {
                holdCounter = 0;
                return 0.0f;
            }
            if (holdCounter < holdSamples)
            {
                ++holdCounter;
                return std::min (want, attenuationDb);
            }
            return want;
        }

        if (levelDb >= settings.thresholdDb)
        {
            open = true;
            holdCounter = 0;
        }
        else if (open && levelDb < settings.thresholdDb - hysteresisDb)
        {
            if (++holdCounter >= holdSamples)
                open = false;
        }
        else if (open)
        {
            holdCounter = 0; // inside the hysteresis band: stay open, restart the hold
        }

        return open ? 0.0f : settings.rangeDb;
    }

    void applySettings() noexcept { releaseCoeff = timeToCoeff (settings.releaseMs, sampleRate); }

    double sampleRate = 44100.0;
    Settings settings;
    float attackCoeff = 0.0f, releaseCoeff = 0.0f, detectorCoeff = 0.0f;
    int holdSamples = 0, holdCounter = 0, detectorHoldSamples = 0, detectorCounter = 0;
    float envelope = 0.0f, attenuationDb = 0.0f;
    bool open = true;
};

} // namespace analog::dsp
