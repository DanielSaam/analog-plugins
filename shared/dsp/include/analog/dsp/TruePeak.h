#pragma once

// True-peak (inter-sample peak) detection and a true-peak lookahead limiter.
//
// TruePeakDetector estimates the peak of the continuous signal the DAC will
// reconstruct, as in ITU-R BS.1770-4 Annex 2, but with 16x instead of 4x
// oversampling and a longer interpolator: a polyphase windowed-sinc filter
// computes 16 values per sample period. At 4x a near-Nyquist sine can read up
// to 0.6 dB low, and dense material with content up to 20 kHz (at 44.1 kHz)
// up to 1 dB; here the error stays within about 0.15 dB.
//
// TruePeakLimiter is a linked (stereo) brickwall limiter on that estimate:
//
//   true peak per sample -> gain needed to stay below the ceiling
//     -> minimum over the lookahead window (so the gain is down before the peak arrives)
//     -> moving average over the same window (smooth, monotone attack ramp)
//     -> release: instant down, one-pole up
//     -> applied to the delayed audio
//
// The moving average makes the gain a smooth curve that has fully reached the
// required value when the peak passes, so the output's true peak stays at the
// ceiling (the tests measure it with a 32x reference). Fixed latency:
// lookahead + interpolator delay, reported by getLatencySamples().

#include "Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace analog::dsp
{

class TruePeakDetector
{
public:
    static constexpr int factor = 16;     // phases per input sample
    static constexpr int tapsPerPhase = 24;
    static constexpr int numTaps = factor * tapsPerPhase;
    static constexpr int maxChannels = 2;

    /** Samples between an input sample and the detector output that describes it. */
    static constexpr int latency = tapsPerPhase / 2;

    TruePeakDetector() noexcept { designFilter(); reset(); }

    void reset() noexcept
    {
        for (auto& h : history)
            h.fill (0.0f);
        pos = 0;
    }

    /** Pushes one sample of a channel and returns the largest absolute value of the
        reconstructed signal between the previous sample and this one (both included),
        delayed by `latency` samples. */
    float process (int channel, float x) noexcept
    {
        auto& h = history[static_cast<size_t> (channel)];
        // Write twice so a contiguous window of tapsPerPhase samples always exists.
        h[static_cast<size_t> (pos)] = x;
        h[static_cast<size_t> (pos + tapsPerPhase)] = x;
        const float* window = h.data() + pos + 1; // oldest .. newest

        float peak = 0.0f;
        for (int p = 0; p < factor; ++p)
        {
            const float* c = coeffs[static_cast<size_t> (p)].data();
            float acc = 0.0f;
            for (int k = 0; k < tapsPerPhase; ++k)
                acc += c[k] * window[k];
            peak = std::max (peak, std::abs (acc));
        }
        return peak;
    }

    /** Advance the shared write position after all channels of a frame were pushed. */
    void advance() noexcept { pos = (pos + 1) % tapsPerPhase; }

    /** Convenience for one frame: pushes every channel and returns the largest true peak. */
    float processFrame (const float* frame, int numChannels) noexcept
    {
        float peak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            peak = std::max (peak, process (ch, frame[ch]));
        advance();
        return peak;
    }

private:
    void designFilter() noexcept
    {
        // Kaiser-windowed sinc, cutoff at the input Nyquist frequency, gain `factor`
        // overall, so each phase has unity DC gain.
        constexpr double beta = 6.0;
        const auto bessel0 = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };

        std::array<double, numTaps> h {};
        const double centre = 0.5 * (numTaps - 1);
        for (int n = 0; n < numTaps; ++n)
        {
            const double t = (n - centre) / factor;
            const double sinc = std::abs (t) < 1.0e-12 ? 1.0 : std::sin (pi * t) / (pi * t);
            const double r = (n - centre) / (centre + 1.0);
            h[static_cast<size_t> (n)] = sinc * bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (beta);
        }

        // Phase p uses taps p, p + factor, ...; tap order is reversed so the newest sample
        // (last in the window) meets the first tap.
        for (int p = 0; p < factor; ++p)
        {
            double sum = 0.0;
            for (int k = 0; k < tapsPerPhase; ++k)
                sum += h[static_cast<size_t> (p + k * factor)];
            for (int k = 0; k < tapsPerPhase; ++k)
                coeffs[static_cast<size_t> (p)][static_cast<size_t> (tapsPerPhase - 1 - k)]
                    = static_cast<float> (h[static_cast<size_t> (p + k * factor)] / sum);
        }
    }

    std::array<std::array<float, tapsPerPhase>, factor> coeffs {};
    std::array<std::array<float, 2 * tapsPerPhase>, maxChannels> history {};
    int pos = 0;
};

class TruePeakLimiter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float lookaheadMs = 1.5f;
    static constexpr float safetyDb = 0.05f;

    struct Settings
    {
        float ceilingDb = -1.0f;
        float releaseMs = 100.0f;
        bool enabled = true;  // false: gain 1 (released smoothly), latency unchanged
    };

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        lookahead = std::max (1, static_cast<int> (std::lround (lookaheadMs * 0.001 * sampleRate)));
        delayLength = lookahead + TruePeakDetector::latency;
        delay.assign (static_cast<size_t> (maxChannels * (delayLength + 1)), 0.0f);
        boxBuffer.assign (static_cast<size_t> (lookahead), 1.0);
        queue.assign (static_cast<size_t> (lookahead + 4), {});
        updateCoefficients();
        reset();
    }

    void reset() noexcept
    {
        detector.reset();
        std::fill (delay.begin(), delay.end(), 0.0f);
        std::fill (boxBuffer.begin(), boxBuffer.end(), 1.0);
        boxSum = static_cast<double> (lookahead);
        boxPos = 0;
        queueHead = queueSize = 0;
        counter = 0;
        writePos = 0;
        envelope = 1.0f;
    }

    void setSettings (const Settings& s) noexcept
    {
        settings = s;
        settings.ceilingDb = std::min (0.0f, s.ceilingDb);
        updateCoefficients();
    }

    int getLatencySamples() const noexcept { return delayLength; }

    /** Processes one frame in place and returns the current gain reduction in dB (>= 0). */
    float processFrame (float* frame, int numChannels) noexcept
    {
        // Gain this sample's true peak needs.
        const float peak = detector.processFrame (frame, numChannels);
        const float needed = settings.enabled && peak > ceiling ? ceiling / peak : 1.0f;

        // Sliding minimum over the lookahead window (monotonic queue, no allocation).
        // The window also covers the two detector outputs around each output sample, so the
        // gain between two output samples is low enough for the peak between them too.
        while (queueSize > 0 && queueAt (queueSize - 1).gain >= needed)
            --queueSize;
        queueAt (queueSize++) = { counter, needed };
        while (queueAt (0).index <= counter - (lookahead + 2))
        {
            queueHead = (queueHead + 1) % static_cast<int> (queue.size());
            --queueSize;
        }
        const double held = queueAt (0).gain;

        // Moving average of the held gain: a linear ramp that arrives with the peak.
        boxSum += held - boxBuffer[static_cast<size_t> (boxPos)];
        boxBuffer[static_cast<size_t> (boxPos)] = held;
        boxPos = (boxPos + 1) % lookahead;
        if ((counter & 0xffff) == 0)
        {
            // Re-sum now and then so rounding errors cannot build up.
            boxSum = 0.0;
            for (double v : boxBuffer)
                boxSum += v;
        }
        const float smooth = static_cast<float> (std::min (1.0, boxSum / lookahead));

        envelope = smooth < envelope ? smooth : smooth + releaseCoeff * (envelope - smooth);
        ++counter;

        // Delay the audio so the gain curve lines up with it.
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* line = delay.data() + ch * (delayLength + 1);
            line[writePos] = frame[ch];
            const int readPos = (writePos + 1) % (delayLength + 1);
            frame[ch] = line[readPos] * envelope;
        }
        writePos = (writePos + 1) % (delayLength + 1);

        return -gainToDb (envelope);
    }

    float getCeilingGain() const noexcept { return ceiling; }

private:
    struct Held
    {
        long long index;
        float gain;
    };

    Held& queueAt (int i) noexcept { return queue[static_cast<size_t> ((queueHead + i) % static_cast<int> (queue.size()))]; }

    void updateCoefficients() noexcept
    {
        // A hair below the ceiling: the detector can under-read dense material by ~0.05 dB.
        ceiling = dbToGain (settings.ceilingDb - safetyDb);
        releaseCoeff = timeToCoeff (std::max (1.0f, settings.releaseMs), sampleRate);
    }

    double sampleRate = 48000.0;
    Settings settings;
    float ceiling = 1.0f, releaseCoeff = 0.0f, envelope = 1.0f;
    int lookahead = 72, delayLength = 80, writePos = 0, boxPos = 0;
    long long counter = 0;
    double boxSum = 0.0;

    TruePeakDetector detector;
    std::vector<float> delay;
    std::vector<double> boxBuffer;
    std::vector<Held> queue;
    int queueHead = 0, queueSize = 0;
};

} // namespace analog::dsp
