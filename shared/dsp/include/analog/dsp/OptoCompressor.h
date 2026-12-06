#pragma once

// Optical leveling amplifier model.
//
// An opto compressor uses a lamp/electro-luminescent panel shining on a
// photo-resistor. Its character comes from the cell, not from the controls:
//
// - Attack is around 10 ms on average.
// - Release is two-stage: roughly half of the gain reduction recovers within
//   about 60 ms, the rest recovers slowly, over 0.5 .. 5 s.
// - The slow part depends on history: the cell "remembers" heavy and long
//   compression and then lets go more slowly.
//
// Model: two branches with the same attack (fast release / memory-dependent
// slow release), averaged. A memory state charges while the cell is driven
// hard and discharges slowly, and sets the slow release time.
// Controls: Peak Reduction (sidechain gain, i.e. lowers the threshold) and Gain.

#include "Compressor.h"
#include "Math.h"

#include <algorithm>
#include <cmath>

namespace analog::dsp
{

class OptoCompressor
{
public:
    static constexpr float attackMs = 10.0f;
    static constexpr float fastReleaseMs = 60.0f;
    static constexpr float slowReleaseMinMs = 500.0f;
    static constexpr float slowReleaseMaxMs = 5000.0f;
    static constexpr float memoryChargeMs = 3000.0f;
    static constexpr float memoryDischargeMs = 15000.0f;
    static constexpr float memoryFullGrDb = 12.0f;
    static constexpr float ratio = 3.0f;
    static constexpr float kneeDb = 10.0f;
    static constexpr float maxThresholdDropDb = 50.0f;
    static constexpr float peakReductionCurve = 0.7f; // < 1: the first part of the knob does more

    struct Settings
    {
        float peakReduction = 0.0f; // 0..100
        float gainDb = 0.0f;
    };

    static CompressorSettings curveFor (float peakReduction) noexcept
    {
        CompressorSettings c;
        c.thresholdDb = -maxThresholdDropDb * std::pow (std::clamp (peakReduction, 0.0f, 100.0f) * 0.01f, peakReductionCurve);
        c.ratio = ratio;
        c.kneeDb = kneeDb;
        return c;
    }

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        attackCoeff = timeToCoeff (attackMs, sampleRate);
        fastReleaseCoeff = timeToCoeff (fastReleaseMs, sampleRate);
        memoryChargeCoeff = timeToCoeff (memoryChargeMs, sampleRate);
        memoryDischargeCoeff = timeToCoeff (memoryDischargeMs, sampleRate);
        samplePeriodMs = static_cast<float> (1000.0 / sampleRate);
        makeup.prepare (sampleRate, 20.0f);
        threshold.prepare (sampleRate, 20.0f);
        applySettings();
        makeup.snapToTarget();
        threshold.snapToTarget();
        reset();
    }

    void reset() noexcept
    {
        fast = slow = memory = 0.0f;
    }

    void setSettings (const Settings& newSettings) noexcept
    {
        settings = newSettings;
        applySettings();
    }

    /** Processes one sample frame in place (numChannels <= 2). Returns gain reduction in dB. */
    float processFrame (float* frame, int numChannels) noexcept
    {
        float level = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            level = std::max (level, std::abs (frame[ch]));

        const float grDb = processLevel (level);
        const float gain = dbToGain (makeup.next() - grDb);

        for (int ch = 0; ch < numChannels; ++ch)
            frame[ch] *= gain;

        return grDb;
    }

    /** Detector and cell only: linear sidechain level in, gain reduction (dB) out. */
    float processLevel (float level) noexcept
    {
        curve.thresholdDb = threshold.next();
        const float inDb = gainToDb (level);
        const float target = inDb - Compressor::computeOutputLevelDb (inDb, curve);

        fast = target + (target > fast ? attackCoeff : fastReleaseCoeff) * (fast - target);

        const float slowReleaseMs = slowReleaseMinMs + (slowReleaseMaxMs - slowReleaseMinMs) * memory;
        const float slowReleaseCoeff = std::exp (-samplePeriodMs / slowReleaseMs);
        slow = target + (target > slow ? attackCoeff : slowReleaseCoeff) * (slow - target);

        const float gr = 0.5f * (fast + slow);

        const float memoryTarget = std::min (1.0f, gr / memoryFullGrDb);
        memory = memoryTarget + (memoryTarget > memory ? memoryChargeCoeff : memoryDischargeCoeff) * (memory - memoryTarget);

        return gr;
    }

    float getMemory() const noexcept { return memory; }

private:
    void applySettings() noexcept
    {
        curve = curveFor (settings.peakReduction);
        threshold.setTarget (curve.thresholdDb);
        makeup.setTarget (settings.gainDb);
    }

    double sampleRate = 44100.0;
    Settings settings;
    CompressorSettings curve = curveFor (0.0f);
    Smoother makeup, threshold;

    float attackCoeff = 0.0f, fastReleaseCoeff = 0.0f;
    float memoryChargeCoeff = 0.0f, memoryDischargeCoeff = 0.0f;
    float samplePeriodMs = 0.0f;
    float fast = 0.0f, slow = 0.0f, memory = 0.0f;
};

} // namespace analog::dsp
