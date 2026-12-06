#pragma once

// Loudness metering after ITU-R BS.1770-4 / EBU R 128 (EBU Tech 3341), plus a
// stereo correlation meter.
//
// - K-weighting: the BS.1770 pre-filter (high shelf, +4 dB) and RLB high-pass,
//   coefficients computed for any sample rate from the analog prototypes
//   (identical to the published 48 kHz coefficients at 48 kHz).
// - Momentary loudness: 400 ms window; short-term: 3 s window; both updated
//   every 100 ms (sub-blocks of 100 ms, summed).
// - Integrated loudness: 400 ms blocks with 75 % overlap, absolute gate at
//   -70 LUFS, relative gate 10 LU below the ungated mean. Block energies are
//   kept in a fine histogram (0.02 LU bins), so the measurement can run for
//   hours without growing memory; the relative gate is exact to a bin.
// - Stereo channels have weight 1 (BS.1770 for L/R).
//
// Everything is allocated in prepare(); process() is real-time safe.

#include "Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace analog::dsp
{

class LoudnessMeter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float silenceLufs = -100.0f;
    static constexpr double absoluteGateLufs = -70.0;
    static constexpr double relativeGateLu = -10.0;
    static constexpr double histogramMinLufs = -70.0;
    static constexpr double histogramMaxLufs = 10.0;
    static constexpr double histogramStepLu = 0.02;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        designFilters();
        subBlockLength = std::max (1, static_cast<int> (std::lround (0.1 * sampleRate)));
        histogramEnergy.assign (static_cast<size_t> ((histogramMaxLufs - histogramMinLufs) / histogramStepLu) + 1, 0.0);
        histogramCount.assign (histogramEnergy.size(), 0);
        reset();
    }

    /** Clears everything, including the integrated measurement. */
    void reset() noexcept
    {
        for (auto& s : filterState)
            s.fill (0.0);
        subBlocks.fill (0.0);
        subBlockIndex = 0;
        subBlocksSeen = 0;
        integratedStart = 0;
        currentSum = 0.0;
        currentCount = 0;
        momentary = shortTerm = integrated = silenceLufs;
        resetIntegrated();
    }

    /** Starts a new integrated measurement (momentary and short-term keep running). */
    void resetIntegrated() noexcept
    {
        // Gating blocks that overlap audio from before the reset are left out.
        integratedStart = subBlocksSeen + 1;
        std::fill (histogramEnergy.begin(), histogramEnergy.end(), 0.0);
        std::fill (histogramCount.begin(), histogramCount.end(), 0);
        integrated = silenceLufs;
    }

    void processFrame (const float* frame, int numChannels) noexcept
    {
        double sum = 0.0;
        for (int ch = 0; ch < std::min (numChannels, maxChannels); ++ch)
        {
            const double y = kWeight (ch, frame[ch]);
            sum += y * y;
        }
        // A mono signal is played on one speaker: weight 1, same as one stereo channel.
        currentSum += sum;

        if (++currentCount >= subBlockLength)
            finishSubBlock();
    }

    float getMomentaryLufs() const noexcept { return momentary; }
    float getShortTermLufs() const noexcept { return shortTerm; }
    float getIntegratedLufs() const noexcept { return integrated; }

    /** BS.1770 loudness of a mean-square sum (all channels added). */
    static double loudnessOf (double meanSquare) noexcept
    {
        return meanSquare > 0.0 ? -0.691 + 10.0 * std::log10 (meanSquare) : static_cast<double> (silenceLufs);
    }

private:
    static constexpr int numSubBlocks = 30; // 3 s

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };

    double kWeight (int ch, float x) noexcept
    {
        auto& s = filterState[static_cast<size_t> (ch)];
        // Transposed direct form II, two stages.
        double in = x;
        for (int stage = 0; stage < 2; ++stage)
        {
            const auto& f = stage == 0 ? preFilter : rlbFilter;
            double& z1 = s[static_cast<size_t> (stage * 2)];
            double& z2 = s[static_cast<size_t> (stage * 2 + 1)];
            const double out = f.b0 * in + z1;
            z1 = f.b1 * in - f.a1 * out + z2;
            z2 = f.b2 * in - f.a2 * out;
            in = out;
        }
        return in;
    }

    void finishSubBlock() noexcept
    {
        subBlocks[static_cast<size_t> (subBlockIndex)] = currentSum;
        subBlockIndex = (subBlockIndex + 1) % numSubBlocks;
        ++subBlocksSeen;
        currentSum = 0.0;
        currentCount = 0;

        const auto meanOfLast = [this] (int n)
        {
            double sum = 0.0;
            for (int i = 1; i <= n; ++i)
                sum += subBlocks[static_cast<size_t> ((subBlockIndex - i + numSubBlocks) % numSubBlocks)];
            return sum / (static_cast<double> (n) * subBlockLength);
        };

        if (subBlocksSeen >= 4)
        {
            const double blockEnergy = meanOfLast (4);
            momentary = static_cast<float> (loudnessOf (blockEnergy));
            if (subBlocksSeen >= integratedStart + 4)
                addGatingBlock (blockEnergy);
        }
        else
        {
            momentary = static_cast<float> (loudnessOf (meanOfLast (static_cast<int> (subBlocksSeen))));
        }

        shortTerm = static_cast<float> (loudnessOf (meanOfLast (static_cast<int> (std::min<long long> (subBlocksSeen, numSubBlocks)))));
    }

    void addGatingBlock (double energy) noexcept
    {
        const double lufs = loudnessOf (energy);
        if (lufs < absoluteGateLufs)
            return;

        const auto bin = static_cast<size_t> (std::clamp ((lufs - histogramMinLufs) / histogramStepLu, 0.0,
                                                          static_cast<double> (histogramEnergy.size() - 1)));
        histogramEnergy[bin] += energy;
        ++histogramCount[bin];
        updateIntegrated();
    }

    void updateIntegrated() noexcept
    {
        double sum = 0.0;
        long long count = 0;
        for (size_t i = 0; i < histogramEnergy.size(); ++i)
        {
            sum += histogramEnergy[i];
            count += histogramCount[i];
        }
        if (count == 0)
        {
            integrated = silenceLufs;
            return;
        }

        const double relativeGate = loudnessOf (sum / static_cast<double> (count)) + relativeGateLu;
        const auto firstBin = static_cast<size_t> (std::clamp (std::ceil ((relativeGate - histogramMinLufs) / histogramStepLu), 0.0,
                                                               static_cast<double> (histogramEnergy.size())));
        double gatedSum = 0.0;
        long long gatedCount = 0;
        for (size_t i = firstBin; i < histogramEnergy.size(); ++i)
        {
            gatedSum += histogramEnergy[i];
            gatedCount += histogramCount[i];
        }
        integrated = gatedCount > 0 ? static_cast<float> (loudnessOf (gatedSum / static_cast<double> (gatedCount))) : silenceLufs;
    }

    void designFilters() noexcept
    {
        // Stage 1: high shelf (head acoustics), BS.1770-4.
        {
            const double f0 = 1681.974450955533, gainDb = 3.999843853973347, q = 0.7071752369554196;
            const double k = std::tan (pi * f0 / sampleRate);
            const double vh = std::pow (10.0, gainDb / 20.0);
            const double vb = std::pow (vh, 0.4996667741545416);
            const double a0 = 1.0 + k / q + k * k;
            preFilter.b0 = (vh + vb * k / q + k * k) / a0;
            preFilter.b1 = 2.0 * (k * k - vh) / a0;
            preFilter.b2 = (vh - vb * k / q + k * k) / a0;
            preFilter.a1 = 2.0 * (k * k - 1.0) / a0;
            preFilter.a2 = (1.0 - k / q + k * k) / a0;
        }
        // Stage 2: RLB high-pass.
        {
            const double f0 = 38.13547087602444, q = 0.5003270373238773;
            const double k = std::tan (pi * f0 / sampleRate);
            const double a0 = 1.0 + k / q + k * k;
            rlbFilter.b0 = 1.0;
            rlbFilter.b1 = -2.0;
            rlbFilter.b2 = 1.0;
            rlbFilter.a1 = 2.0 * (k * k - 1.0) / a0;
            rlbFilter.a2 = (1.0 - k / q + k * k) / a0;
        }
    }

    double sampleRate = 48000.0;
    Biquad preFilter, rlbFilter;
    std::array<std::array<double, 4>, maxChannels> filterState {};

    int subBlockLength = 4800;
    std::array<double, numSubBlocks> subBlocks {};
    int subBlockIndex = 0;
    long long subBlocksSeen = 0, integratedStart = 0;
    double currentSum = 0.0;
    int currentCount = 0;

    std::vector<double> histogramEnergy;
    std::vector<long long> histogramCount;

    float momentary = silenceLufs, shortTerm = silenceLufs, integrated = silenceLufs;
};

/** Phase correlation of a stereo pair: +1 mono, 0 unrelated, -1 out of phase.
    Averages the products over about 300 ms, like the integration of a hardware meter. */
class CorrelationMeter
{
public:
    static constexpr float timeMs = 300.0f;

    void prepare (double sampleRate) noexcept
    {
        coeff = static_cast<double> (timeToCoeff (timeMs, sampleRate));
        reset();
    }

    void reset() noexcept { lr = ll = rr = 0.0; }

    void process (float left, float right) noexcept
    {
        const double a = 1.0 - coeff;
        lr += a * (static_cast<double> (left) * right - lr);
        ll += a * (static_cast<double> (left) * left - ll);
        rr += a * (static_cast<double> (right) * right - rr);
    }

    /** The reading, -1..+1. Silence reads 0 (the needle rests in the middle). */
    float getCorrelation() const noexcept
    {
        const double norm = std::sqrt (ll * rr);
        return norm > 1.0e-12 ? static_cast<float> (std::clamp (lr / norm, -1.0, 1.0)) : 0.0f;
    }

private:
    double coeff = 0.0, lr = 0.0, ll = 0.0, rr = 0.0;
};

} // namespace analog::dsp
