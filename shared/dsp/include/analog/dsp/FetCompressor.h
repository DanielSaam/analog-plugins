#pragma once

// FET-style peak compressor, loosely modelled on the classic studio FET
// limiter workflow:
//
// - Fixed threshold. The Input control drives the signal into it (more input =
//   more compression and a louder signal), Output sets the level afterwards.
// - Very fast attack (20 us .. 800 us) and release (50 ms .. 1.1 s).
// - Ratio-dependent knee: 4:1 is soft, 20:1 is almost hard.
// - "Smash" mode (all ratio buttons pressed on the hardware): lower threshold,
//   over-compression (output drops as the input rises) and much more colour.
// - Colour: a soft odd-order distortion of the output stage whose amount
//   follows the gain reduction, so it is transparent when nothing is compressed.
//
// Linked detection across channels. Run it at the oversampled rate.

#include "Compressor.h"
#include "Math.h"

#include <algorithm>
#include <cmath>

namespace analog::dsp
{

class FetCompressor
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float thresholdDb = -18.0f;
    static constexpr float smashThresholdDb = -22.0f;
    static constexpr float smashRatio = 20.0f;
    static constexpr float smashOverCompression = 0.25f;
    static constexpr float colourAmount = 0.2f;
    static constexpr float smashColourAmount = 0.6f;
    static constexpr float colourDrive = 2.0f;
    static constexpr float colourFullGrDb = 20.0f;

    struct Settings
    {
        float inputDb = 0.0f;
        float outputDb = 0.0f;
        float attackMs = 0.2f;
        float releaseMs = 150.0f;
        float ratio = 4.0f;
        bool smash = false;
    };

    /** Knee width used for a given ratio: wide at low ratios, narrow at high ones. */
    static float kneeForRatio (float ratio) noexcept { return std::clamp (24.0f / ratio, 1.5f, 6.0f); }

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        compressor.prepare (sampleRate);
        inputGain.prepare (sampleRate, 20.0f);
        outputGain.prepare (sampleRate, 20.0f);
        colour.prepare (sampleRate, 20.0f);
        applySettings();
        inputGain.snapToTarget();
        outputGain.snapToTarget();
        colour.snapToTarget();
    }

    void reset() noexcept { compressor.reset(); }

    void setSettings (const Settings& newSettings) noexcept
    {
        settings = newSettings;
        applySettings();
    }

    /** Processes one sample frame in place (numChannels <= 2). Returns gain reduction in dB. */
    float processFrame (float* frame, int numChannels) noexcept
    {
        const float gin = inputGain.next();
        const float gout = outputGain.next();
        const float colourMax = colour.next();

        float level = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            frame[ch] *= gin;
            level = std::max (level, std::abs (frame[ch]));
        }

        const float grDb = compressor.processSample (level);
        const float gain = dbToGain (-grDb);
        const float amount = colourMax * std::min (1.0f, grDb / colourFullGrDb);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float y = frame[ch] * gain;
            if (amount > 0.0f)
                y += amount * (std::tanh (colourDrive * y) / colourDrive - y);
            frame[ch] = y * gout;
        }

        return grDb;
    }

    const CompressorSettings& getCompressorSettings() const noexcept { return compressor.getSettings(); }

private:
    void applySettings() noexcept
    {
        CompressorSettings c;
        c.thresholdDb = settings.smash ? smashThresholdDb : thresholdDb;
        c.ratio = settings.smash ? smashRatio : settings.ratio;
        c.kneeDb = settings.smash ? 6.0f : kneeForRatio (settings.ratio);
        c.overCompression = settings.smash ? smashOverCompression : 0.0f;
        c.attackMs = settings.attackMs;
        c.releaseMs = settings.releaseMs;
        compressor.setSettings (c);

        inputGain.setTarget (dbToGain (settings.inputDb));
        outputGain.setTarget (dbToGain (settings.outputDb));
        colour.setTarget (settings.smash ? smashColourAmount : colourAmount);
    }

    double sampleRate = 44100.0;
    Settings settings;
    Compressor compressor;
    Smoother inputGain, outputGain, colour;
};

} // namespace analog::dsp
