#pragma once

// Console mic-preamp stage: gain, polarity, high-pass filter and three
// characters of saturation.
//
//   Clean - no saturation, only gain/HPF.
//   Iron  - input/output transformer: symmetric saturation (odd harmonics)
//           that grows towards low frequencies, because the core saturates
//           with low-frequency flux. Modelled by feeding a low-boosted copy of
//           the signal into the curve and adding only the distortion product
//           back to the clean signal, so the linear response stays flat.
//   Tube  - biased triode-like curve: mostly 2nd harmonic, softer onset.
//
// All characters have unity small-signal gain, and drive = 0 is transparent.
// Character changes are crossfaded, so switching is click free.
// Run at an oversampled rate (the plugin runs its whole chain at 4x).

#include "Math.h"
#include "Svf.h"

#include <array>
#include <cmath>

namespace analog::dsp
{

class Preamp
{
public:
    enum class Character { clean = 0, iron = 1, tube = 2 };

    static constexpr int maxChannels = 2;
    static constexpr float maxDriveDb = 18.0f;
    static constexpr float ironLowCornerHz = 200.0f;
    static constexpr float ironLowBoost = 2.0f;   // low end into the curve: about +9.5 dB
    static constexpr float tubeBias = 0.35f;
    static constexpr float dcBlockHz = 5.0f;
    static constexpr float smoothingMs = 20.0f;

    struct Settings
    {
        float gainDb = 0.0f;
        bool invertPolarity = false;
        float hpfHz = 0.0f; // 0 = off
        Character character = Character::iron;
        float drive = 0.0f; // 0..1
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        hpf.prepare (sampleRate);
        hpfFrequency = -1.0f;

        lowCoeff = static_cast<float> (std::exp (-2.0 * pi * ironLowCornerHz / sampleRate));
        dcCoeff = static_cast<float> (std::exp (-2.0 * pi * dcBlockHz / sampleRate));

        for (auto* s : { &gain, &drive, &hpfMix, &ironWeight, &tubeWeight })
            s->prepare (sampleRate, smoothingMs);

        applySettings (true);
        reset();
    }

    void reset() noexcept
    {
        hpf.reset();
        lowState.fill (0.0f);
        dcX1.fill (0.0f);
        dcY1.fill (0.0f);
    }

    void setSettings (const Settings& newSettings) noexcept
    {
        settings = newSettings;
        applySettings (false);
    }

    /** Advance the smoothers. Call once per sample frame before processSample() for each channel. */
    void tick() noexcept
    {
        currentGain = gain.next();
        currentHpfMix = hpfMix.next();
        currentIron = ironWeight.next();
        currentTube = tubeWeight.next();

        const bool driveMoving = drive.isSmoothing();
        currentDrive = drive.next();
        if (driveMoving || curveDirty)
            updateCurve();
    }

    float processSample (int channel, float x) noexcept
    {
        const auto ch = static_cast<size_t> (channel);
        x *= currentGain;

        if (currentHpfMix > 0.0f)
        {
            const float filtered = hpf.processSample (channel, x);
            x += currentHpfMix * (filtered - x);
        }

        if (currentDrive <= 0.0f || (currentIron <= 0.0f && currentTube <= 0.0f))
        {
            dcX1[ch] = dcY1[ch] = 0.0f;
            return x;
        }

        float diff = 0.0f;

        // One-pole low-pass for the transformer's low-frequency emphasis.
        lowState[ch] = x + lowCoeff * (lowState[ch] - x);

        if (currentIron > 0.0f)
        {
            const float xs = x + ironLowBoost * lowState[ch];
            diff += currentIron * (std::tanh (preGain * xs) * invPreGain - xs);
        }

        if (currentTube > 0.0f)
        {
            const float shaped = (std::tanh (preGain * x + tubeBias) - tanhBias) * tubeNormalise;
            diff += currentTube * (shaped - x);
        }

        // DC blocker on the distortion product only (the tube curve creates DC).
        const float y = diff - dcX1[ch] + dcCoeff * dcY1[ch];
        dcX1[ch] = diff;
        dcY1[ch] = y;

        return x + currentDrive * y;
    }

    /** Static tube curve (unity small-signal gain), for tests and drawing. */
    static float tubeShape (float x, float driveAmount) noexcept
    {
        const float g = dbToGain (maxDriveDb * driveAmount);
        const float tb = std::tanh (tubeBias);
        return (std::tanh (g * x + tubeBias) - tb) / (g * (1.0f - tb * tb));
    }

private:
    void applySettings (bool snap) noexcept
    {
        gain.setTarget ((settings.invertPolarity ? -1.0f : 1.0f) * dbToGain (settings.gainDb));
        drive.setTarget (std::clamp (settings.drive, 0.0f, 1.0f));
        ironWeight.setTarget (settings.character == Character::iron ? 1.0f : 0.0f);
        tubeWeight.setTarget (settings.character == Character::tube ? 1.0f : 0.0f);

        const bool hpfOn = settings.hpfHz > 0.0f;
        hpfMix.setTarget (hpfOn ? 1.0f : 0.0f);
        if (hpfOn && std::abs (settings.hpfHz - hpfFrequency) > 0.01f)
        {
            hpfFrequency = settings.hpfHz;
            hpf.setParameters (Svf::Type::highPass, hpfFrequency, 0.7071f);
        }

        if (snap)
        {
            for (auto* s : { &gain, &drive, &hpfMix, &ironWeight, &tubeWeight })
                s->snapToTarget();

            currentGain = gain.getCurrent();
            currentDrive = drive.getCurrent();
            currentHpfMix = hpfMix.getCurrent();
            currentIron = ironWeight.getCurrent();
            currentTube = tubeWeight.getCurrent();
        }

        curveDirty = true;
    }

    void updateCurve() noexcept
    {
        preGain = dbToGain (maxDriveDb * currentDrive);
        invPreGain = 1.0f / preGain;
        tanhBias = std::tanh (tubeBias);
        tubeNormalise = 1.0f / (preGain * (1.0f - tanhBias * tanhBias));
        curveDirty = false;
    }

    double sampleRate = 44100.0;
    Settings settings;

    Svf hpf;
    float hpfFrequency = -1.0f;

    Smoother gain, drive, hpfMix, ironWeight, tubeWeight;
    float currentGain = 1.0f, currentDrive = 0.0f, currentHpfMix = 0.0f, currentIron = 0.0f, currentTube = 0.0f;
    bool curveDirty = true;

    float preGain = 1.0f, invPreGain = 1.0f, tanhBias = 0.0f, tubeNormalise = 1.0f;
    float lowCoeff = 0.0f, dcCoeff = 0.0f;
    std::array<float, maxChannels> lowState {}, dcX1 {}, dcY1 {};
};

} // namespace analog::dsp
