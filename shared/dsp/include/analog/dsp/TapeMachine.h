#pragma once

// Tape machine for ReelDrive: record electronics, tape and playback head.
//
// Two blocks, because only one of them needs oversampling:
//
//   TapeSaturator (run oversampled, it creates harmonics above Nyquist)
//     input gain -> record pre-emphasis (high shelf, depends on the tape speed)
//       -> asymmetric soft saturation (mostly 3rd, some 2nd harmonic; bias sets drive and asymmetry)
//       -> playback de-emphasis (the exact inverse shelf)
//
//   TapeTone (run at the host rate, it is linear)
//     low-end roll-off -> head bump (a lift at a speed-dependent frequency, with the
//       small dip above it a real playback head has) -> gap loss (low-pass, lower at
//       lower speeds) -> bias tilt (over-bias darker, under-bias a little brighter)
//
// The emphasis pair makes highs saturate earlier than lows, as on tape: cymbals and
// sibilance soften first while kick and 808 stay round. Small signals pass the
// saturator flat (emphasis and de-emphasis cancel, the curve's small-signal gain is 1),
// so all the frequency colour of quiet material comes from TapeTone.
//
// Level calibration: 0 VU (operating level) is -18 dBFS RMS. At input 0 dB a 0 VU sine
// has about 0.4 % THD, about 3 % at +12 dB above it, like a tape at its maximum
// operating level; the input knob pushes the level into the curve from there.
//
// Speed is continuous internally (0 = 7.5 ips, 1 = 15 ips, 2 = 30 ips) and glides,
// so switching speeds does not click.

#include "Math.h"
#include "Svf.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace analog::dsp
{

/** Frequencies and amounts that depend on the tape speed, interpolated between the three speeds. */
struct TapeVoicing
{
    float emphasisHz, emphasisDb; // record pre-emphasis (and the inverse de-emphasis)
    float bumpHz;                 // head bump centre
    float lossHz;                 // gap loss low-pass
    float lowCutHz;               // low-end roll-off of the playback head

    /** speed: 0 = 7.5 ips, 1 = 15 ips, 2 = 30 ips, anything between interpolates (log-frequency). */
    static TapeVoicing at (float speed) noexcept
    {
        const float s = std::clamp (speed, 0.0f, 2.0f);
        const auto pick = [s] (float a, float b, float c)
        {
            // Interpolate in log frequency (or linearly for dB values, which are already logarithmic).
            const float lo = s < 1.0f ? a : b;
            const float hi = s < 1.0f ? b : c;
            const float t = s < 1.0f ? s : s - 1.0f;
            return lo * std::pow (hi / lo, t);
        };
        const float t = s < 1.0f ? s : s - 1.0f;
        const float emphDb = s < 1.0f ? 8.0f + (6.0f - 8.0f) * t : 6.0f + (4.0f - 6.0f) * t;
        return { pick (2500.0f, 3500.0f, 5000.0f), emphDb, pick (45.0f, 65.0f, 110.0f), pick (12000.0f, 18000.0f, 24000.0f),
                 pick (16.0f, 22.0f, 30.0f) };
    }
};

class TapeSaturator
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float curveGain = 1.0f;       // gain into tanh at bias 0 (sets THD at 0 VU, see above)
    static constexpr float baseAsymmetry = 0.03f;  // a little 2nd harmonic even when correctly biased
    static constexpr float underBiasDriveDb = 4.0f; // under-bias: more distortion ...
    static constexpr float underBiasAsymmetry = 0.12f; // ... and more even harmonics
    static constexpr float overBiasDriveDb = -3.0f; // over-bias: cleaner
    static constexpr float dcBlockHz = 2.0f; // -0.04 dB at 20 Hz
    static constexpr float smoothingMs = 30.0f;
    static constexpr int coefficientUpdateInterval = 32;

    TapeSaturator() noexcept { inputGain.setCurrentAndTarget (1.0f); }

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        emphasis.prepare (sampleRate);
        deEmphasis.prepare (sampleRate);
        dcCoeff = static_cast<float> (std::exp (-2.0 * pi * dcBlockHz / sampleRate));
        inputGain.prepare (sampleRate, smoothingMs);
        bias.prepare (sampleRate, smoothingMs);
        speed.prepare (sampleRate, 60.0f);
        snapToTargets();
        reset();
    }

    void reset() noexcept
    {
        emphasis.reset();
        deEmphasis.reset();
        dcX1.fill (0.0f);
        dcY1.fill (0.0f);
    }

    void snapToTargets() noexcept
    {
        inputGain.snapToTarget();
        bias.snapToTarget();
        speed.snapToTarget();
        updateCurve();
        updateFilters();
        counter = 0;
    }

    void setInputDb (float db) noexcept { inputGain.setTarget (dbToGain (db)); }
    /** -1 (under-biased: hotter, grittier) .. 0 (calibrated) .. +1 (over-biased: cleaner). */
    void setBias (float amount) noexcept { bias.setTarget (std::clamp (amount, -1.0f, 1.0f)); }
    /** 0 = 7.5 ips, 1 = 15 ips, 2 = 30 ips. */
    void setSpeed (float s) noexcept { speed.setTarget (std::clamp (s, 0.0f, 2.0f)); }

    /** Processes one frame of all channels in place. */
    void processFrame (float* frame, int numChannels) noexcept
    {
        const float g = inputGain.next();
        const bool curveMoving = bias.isSmoothing();
        bias.next();
        const bool speedMoving = speed.isSmoothing();
        speed.next();
        if (curveMoving)
            updateCurve();
        if (speedMoving)
        {
            if (++counter >= coefficientUpdateInterval)
            {
                counter = 0;
                updateFilters();
            }
        }
        else if (counter != 0)
        {
            counter = 0;
            updateFilters(); // land exactly on the target
        }

        for (int ch = 0; ch < std::min (numChannels, maxChannels); ++ch)
        {
            const auto c = static_cast<size_t> (ch);
            const float x = g * frame[ch];
            const float e = emphasis.processSample (ch, x);
            const float saturated = (std::tanh (preGain * e + offset) - tanhOffset) * normalise;
            const float wet = deEmphasis.processSample (ch, saturated);

            // DC blocker for the offset the asymmetry rectifies out of the signal. It sits on
            // the output, not on the difference to the input: with the input knob far up the
            // difference is large, and the blocker's phase shift would let the input through.
            const float y = wet - dcX1[c] + dcCoeff * dcY1[c];
            dcX1[c] = wet;
            dcY1[c] = y;

            frame[ch] = y;
        }
    }

    /** Static curve (no emphasis, no input gain), for tests, drawing and the auto gain. */
    static float shape (float x, float biasAmount) noexcept
    {
        const auto [g, b] = curveFor (biasAmount);
        const float tb = std::tanh (b);
        return (std::tanh (g * x + b) - tb) / (g * (1.0f - tb * tb));
    }

    /** Gain of the curve for the fundamental of a sine with this peak amplitude (1 for small
        signals, below 1 when the tape compresses). Used by the auto gain. */
    static float sineGain (float amplitude, float biasAmount) noexcept
    {
        if (amplitude < 1.0e-6f)
            return 1.0f;
        constexpr int n = 64;
        double acc = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double ph = 2.0 * pi * (i + 0.5) / n;
            acc += static_cast<double> (shape (amplitude * static_cast<float> (std::sin (ph)), biasAmount)) * std::sin (ph);
        }
        return static_cast<float> (2.0 * acc / n / amplitude);
    }

private:
    struct Curve
    {
        float gain, offset;
    };

    static Curve curveFor (float b) noexcept
    {
        const float under = std::max (0.0f, -b), over = std::max (0.0f, b);
        return { curveGain * dbToGain (underBiasDriveDb * under + overBiasDriveDb * over), baseAsymmetry + underBiasAsymmetry * under };
    }

    void updateCurve() noexcept
    {
        const auto c = curveFor (bias.getCurrent());
        preGain = c.gain;
        offset = c.offset;
        tanhOffset = std::tanh (offset);
        normalise = 1.0f / (preGain * (1.0f - tanhOffset * tanhOffset));
    }

    void updateFilters() noexcept
    {
        const auto v = TapeVoicing::at (speed.getCurrent());
        emphasis.setParameters (Svf::Type::highShelf, v.emphasisHz, 0.5f, v.emphasisDb);
        deEmphasis.setParameters (Svf::Type::highShelf, v.emphasisHz, 0.5f, -v.emphasisDb);
    }

    double sampleRate = 44100.0;
    Svf emphasis, deEmphasis;
    Smoother inputGain, bias, speed;
    float preGain = curveGain, offset = baseAsymmetry, tanhOffset = 0.0f, normalise = 1.0f, dcCoeff = 0.0f;
    std::array<float, maxChannels> dcX1 {}, dcY1 {};
    int counter = 0;
};

/** The linear playback colour: low roll-off, head bump, gap loss and the bias tilt. */
class TapeTone
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float maxBumpDb = 4.0f;    // head bump at bump 100 %
    static constexpr float dipRatio = 2.3f;     // the dip sits this far above the bump ...
    static constexpr float maxDipDb = -1.5f;    // ... and is this deep at bump 100 %
    static constexpr float tiltHz = 8000.0f;
    static constexpr float overBiasTiltDb = -4.0f;
    static constexpr float underBiasTiltDb = 1.5f;
    static constexpr float smoothingMs = 30.0f;
    static constexpr int coefficientUpdateInterval = 32;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        for (auto* f : { &lowCut, &bump, &dip, &loss, &tilt })
            f->prepare (sampleRate);
        bumpAmount.prepare (sampleRate, smoothingMs);
        bias.prepare (sampleRate, smoothingMs);
        speed.prepare (sampleRate, 60.0f);
        snapToTargets();
        reset();
    }

    void reset() noexcept
    {
        for (auto* f : { &lowCut, &bump, &dip, &loss, &tilt })
            f->reset();
    }

    void snapToTargets() noexcept
    {
        bumpAmount.snapToTarget();
        bias.snapToTarget();
        speed.snapToTarget();
        updateFilters();
        counter = 0;
    }

    /** 0..1 */
    void setBump (float amount) noexcept { bumpAmount.setTarget (std::clamp (amount, 0.0f, 1.0f)); }
    void setBias (float amount) noexcept { bias.setTarget (std::clamp (amount, -1.0f, 1.0f)); }
    void setSpeed (float s) noexcept { speed.setTarget (std::clamp (s, 0.0f, 2.0f)); }

    void processFrame (float* frame, int numChannels) noexcept
    {
        const bool moving = bumpAmount.isSmoothing() || bias.isSmoothing() || speed.isSmoothing();
        bumpAmount.next();
        bias.next();
        speed.next();
        if (moving)
        {
            if (++counter >= coefficientUpdateInterval)
            {
                counter = 0;
                updateFilters();
            }
        }
        else if (counter != 0)
        {
            counter = 0;
            updateFilters();
        }

        for (int ch = 0; ch < std::min (numChannels, maxChannels); ++ch)
        {
            float x = lowCut.processSample (ch, frame[ch]);
            x = bump.processSample (ch, x);
            x = dip.processSample (ch, x);
            x = loss.processSample (ch, x);
            frame[ch] = tilt.processSample (ch, x);
        }
    }

    /** Magnitude response of the current settings. */
    double magnitudeAt (double hz) const noexcept
    {
        return lowCut.magnitudeAt (hz) * bump.magnitudeAt (hz) * dip.magnitudeAt (hz) * loss.magnitudeAt (hz) * tilt.magnitudeAt (hz);
    }

private:
    void updateFilters() noexcept
    {
        const auto v = TapeVoicing::at (speed.getCurrent());
        const float b = bumpAmount.getCurrent();
        const float bi = bias.getCurrent();
        lowCut.setParameters (Svf::Type::highPass, v.lowCutHz, 0.7071f);
        bump.setParameters (Svf::Type::bell, v.bumpHz, 1.0f, maxBumpDb * b);
        dip.setParameters (Svf::Type::bell, v.bumpHz * dipRatio, 1.4f, maxDipDb * b);
        loss.setParameters (Svf::Type::lowPass, std::min (v.lossHz, static_cast<float> (sampleRate * 0.45)), 0.6f);
        tilt.setParameters (Svf::Type::highShelf, std::min (tiltHz, static_cast<float> (sampleRate * 0.3)), 0.6f,
                            bi > 0.0f ? overBiasTiltDb * bi : -underBiasTiltDb * bi);
    }

    double sampleRate = 44100.0;
    Svf lowCut, bump, dip, loss, tilt;
    Smoother bumpAmount, bias, speed;
    int counter = 0;
};

} // namespace analog::dsp
