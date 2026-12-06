#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/PlateReverb.h>

#include <algorithm>
#include <array>
#include <cstdio>

using analog::dsp::PlateReverb;
using analog::dsp::PlateReverbSettings;

namespace
{
constexpr double fs = 48000.0;

/** Neutral settings: no pre-delay, send EQ and damping wide open, clean driver. */
PlateReverbSettings neutral (float spring, float decaySeconds)
{
    PlateReverbSettings s;
    s.spring = spring;
    s.preDelayMs = 0.0f;
    s.decaySeconds = decaySeconds;
    s.dampingHz = 20000.0f;
    s.lowCutHz = 10.0f;
    s.highCutHz = 22000.0f;
    s.modulation = 0.0f;
    s.drive = 0.0f;
    s.width = 1.0f;
    return s;
}

struct Stereo
{
    std::vector<float> left, right;
};

/** Runs a mono signal through a fresh reverb; returns the wet output. */
Stereo run (const PlateReverbSettings& s, const std::vector<float>& in, double rate = fs)
{
    PlateReverb r;
    r.setSettings (s);
    r.prepare (rate);
    Stereo out { std::vector<float> (in.size()), std::vector<float> (in.size()) };
    for (size_t i = 0; i < in.size(); ++i)
    {
        float wet[2] {};
        r.processFrame (&in[i], 1, wet);
        out.left[i] = wet[0];
        out.right[i] = wet[1];
    }
    return out;
}

std::vector<float> impulse (int length, float amplitude = 0.1f)
{
    std::vector<float> x (static_cast<size_t> (length), 0.0f);
    x[0] = amplitude;
    return x;
}

/** RT60 from Schroeder's backward integration of the energy decay, fitted between
    -5 and -35 dB (T30 x 2). */
double rt60 (const std::vector<float>& left, const std::vector<float>& right, double rate = fs)
{
    std::vector<double> energy (left.size());
    double sum = 0.0;
    for (size_t i = left.size(); i-- > 0;)
    {
        sum += static_cast<double> (left[i]) * left[i] + static_cast<double> (right[i]) * right[i];
        energy[i] = sum;
    }
    const auto timeAt = [&] (double db)
    {
        const double threshold = sum * std::pow (10.0, db / 10.0);
        for (size_t i = 0; i < energy.size(); ++i)
            if (energy[i] < threshold)
                return static_cast<double> (i) / rate;
        return static_cast<double> (energy.size()) / rate;
    };
    return 2.0 * (timeAt (-35.0) - timeAt (-5.0));
}

double energy (const std::vector<float>& x, int from, int to)
{
    double e = 0.0;
    for (int i = from; i < to; ++i)
        e += static_cast<double> (x[static_cast<size_t> (i)]) * x[static_cast<size_t> (i)];
    return e;
}

double rmsDb (const std::vector<float>& x, int from, int to)
{
    return 10.0 * std::log10 (energy (x, from, to) / (to - from) + 1.0e-30);
}

int firstAbove (const std::vector<float>& x, float threshold)
{
    for (size_t i = 0; i < x.size(); ++i)
        if (std::abs (x[i]) > threshold)
            return static_cast<int> (i);
    return -1;
}

/** Deterministic white noise. */
std::vector<float> noise (int length, float amplitude, uint32_t seed = 1)
{
    std::vector<float> x (static_cast<size_t> (length));
    for (auto& v : x)
    {
        seed = seed * 1664525u + 1013904223u;
        v = amplitude * (static_cast<float> (seed >> 8) / 8388608.0f - 1.0f);
    }
    return x;
}

/** Second-order band-pass (RBJ, constant 0 dB peak) for band-limited decay measurements. */
std::vector<float> bandPass (const std::vector<float>& x, double freq, double q, double rate = fs)
{
    const double w = 2.0 * analog::dsp::pi * freq / rate;
    const double alpha = std::sin (w) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w) / a0, a2 = (1.0 - alpha) / a0;
    std::vector<float> y (x.size());
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double v = b0 * x[i] + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x[i];
        y2 = y1;
        y1 = v;
        y[i] = static_cast<float> (v);
    }
    return y;
}
} // namespace

TEST_CASE ("PlateReverb: the plate decays in the set time (RT60)")
{
    for (const float decay : { 0.8f, 2.0f, 5.0f })
    {
        const auto ir = run (neutral (0.0f, decay), impulse (static_cast<int> (fs * (decay * 1.6 + 1.0))));
        const double measured = rt60 (ir.left, ir.right);
        std::printf ("    plate %.1f s -> RT60 %.2f s\n", decay, measured);
        EXPECT_NEAR (measured, decay, decay * 0.15);
    }
}

TEST_CASE ("PlateReverb: the spring decays in the set time (RT60, 1 kHz band)")
{
    for (const float decay : { 1.0f, 2.5f, 5.0f })
    {
        const auto ir = run (neutral (1.0f, decay), impulse (static_cast<int> (fs * (decay * 1.6 + 1.0))));
        const double measured = rt60 (bandPass (ir.left, 1000.0, 1.0), bandPass (ir.right, 1000.0, 1.0));
        std::printf ("    spring %.1f s -> RT60 %.2f s\n", decay, measured);
        EXPECT_NEAR (measured, decay, decay * 0.2);
    }
}

TEST_CASE ("PlateReverb: the decay time holds at other sample rates")
{
    for (const double rate : { 44100.0, 96000.0 })
    {
        const auto ir = run (neutral (0.0f, 2.0f), impulse (static_cast<int> (rate * 4.2)), rate);
        const double measured = rt60 (ir.left, ir.right, rate);
        std::printf ("    plate at %.0f Hz -> RT60 %.2f s\n", rate, measured);
        EXPECT_NEAR (measured, 2.0, 0.3);
    }
}

TEST_CASE ("PlateReverb: damping makes the highs die away faster than the lows")
{
    auto s = neutral (0.0f, 3.0f);
    s.dampingHz = 3000.0f;
    const auto ir = run (s, impulse (static_cast<int> (fs * 6.0)));
    // Steep bands (three band-passes in a row), so the lows do not leak into the high band.
    const auto band = [] (const std::vector<float>& x, double f) { return bandPass (bandPass (bandPass (x, f, 1.4), f, 1.4), f, 1.4); };
    const double low = rt60 (band (ir.left, 500.0), band (ir.right, 500.0));
    const double high = rt60 (band (ir.left, 8000.0), band (ir.right, 8000.0));
    std::printf ("    damping 3 kHz: RT60 500 Hz %.2f s, 8 kHz %.2f s\n", low, high);
    EXPECT_TRUE (high < 0.5 * low);
    EXPECT_NEAR (low, 3.0, 0.6);
}

TEST_CASE ("PlateReverb: pre-delay holds the reverb back by the set time")
{
    for (const float ms : { 0.0f, 40.0f, 120.0f })
    {
        auto s = neutral (0.0f, 1.5f);
        s.preDelayMs = ms;
        const auto ir = run (s, impulse (24000, 1.0f));
        const int onset = std::min (firstAbove (ir.left, 1.0e-4f), firstAbove (ir.right, 1.0e-4f));
        const double onsetMs = onset * 1000.0 / fs;
        std::printf ("    pre-delay %.0f ms: first sound after %.2f ms\n", ms, onsetMs);
        // The plate's input diffusion adds a few ms of its own before the first tap.
        EXPECT_TRUE (onsetMs >= ms && onsetMs < ms + 25.0);
    }
}

TEST_CASE ("PlateReverb: the send low cut thins out the lows of the tail")
{
    const auto levelAt = [] (float lowCutHz, double freq)
    {
        auto s = neutral (0.0f, 2.0f);
        s.lowCutHz = lowCutHz;
        const auto out = run (s, measure::sine (freq, fs, static_cast<int> (fs * 3), 0.1f));
        return rmsDb (out.left, static_cast<int> (fs * 2), static_cast<int> (fs * 3));
    };
    const double at60 = levelAt (300.0f, 60.0) - levelAt (10.0f, 60.0);
    const double at2k = levelAt (300.0f, 2000.0) - levelAt (10.0f, 2000.0);
    std::printf ("    low cut 300 Hz: 60 Hz %.1f dB, 2 kHz %.2f dB\n", at60, at2k);
    EXPECT_TRUE (at60 < -20.0);
    EXPECT_NEAR (at2k, 0.0, 0.5);
}

TEST_CASE ("PlateReverb: the send high cut darkens the tail")
{
    auto s = neutral (0.0f, 2.0f);
    s.highCutHz = 2000.0f;
    const auto cut = run (s, measure::sine (8000.0, fs, static_cast<int> (fs * 3), 0.1f));
    const auto open = run (neutral (0.0f, 2.0f), measure::sine (8000.0, fs, static_cast<int> (fs * 3), 0.1f));
    const double db = rmsDb (cut.left, 96000, 144000) - rmsDb (open.left, 96000, 144000);
    std::printf ("    high cut 2 kHz at 8 kHz: %.1f dB\n", db);
    EXPECT_TRUE (db < -18.0);
}

TEST_CASE ("PlateReverb: left and right are decorrelated, width 0 is mono")
{
    const auto correlation = [] (const Stereo& x)
    {
        double lr = 0, ll = 0, rr = 0;
        for (size_t i = 0; i < x.left.size(); ++i)
        {
            lr += static_cast<double> (x.left[i]) * x.right[i];
            ll += static_cast<double> (x.left[i]) * x.left[i];
            rr += static_cast<double> (x.right[i]) * x.right[i];
        }
        return lr / std::sqrt (ll * rr);
    };
    for (const float type : { 0.0f, 1.0f })
    {
        const auto wide = run (neutral (type, 2.0f), impulse (96000));
        auto s = neutral (type, 2.0f);
        s.width = 0.0f;
        const auto mono = run (s, impulse (96000));
        std::printf ("    %s: correlation at width 100 %% %.3f, at 0 %% %.3f\n", type > 0.5f ? "spring" : "plate", correlation (wide), correlation (mono));
        EXPECT_TRUE (std::abs (correlation (wide)) < 0.3);
        EXPECT_NEAR (correlation (mono), 1.0, 1.0e-6);
    }
}

TEST_CASE ("PlateReverb: plate and spring sit at about the dry level (2 s decay)")
{
    // Steady noise: the reverb's level once it has built up, against the input's.
    const auto in = noise (static_cast<int> (fs * 4), 0.1f);
    const double inDb = rmsDb (in, 0, static_cast<int> (in.size()));
    for (const float type : { 0.0f, 1.0f })
    {
        auto s = neutral (type, 2.0f);
        s.lowCutHz = 100.0f;
        s.highCutHz = 12000.0f;
        const auto out = run (s, in);
        const double wetDb = 0.5 * (rmsDb (out.left, 96000, 192000) + rmsDb (out.right, 96000, 192000)) - inDb;
        std::printf ("    %s: wet %.2f dB against the input\n", type > 0.5f ? "spring" : "plate", wetDb);
        EXPECT_NEAR (wetDb, -3.0, 2.0);
    }
}

TEST_CASE ("PlateReverb: spring dispersion delays the highs more than the lows (the chirp)")
{
    analog::dsp::PlateReverb r;
    r.prepare (fs);
    const auto& d = r.getSpring().getDispersion (0);
    const double low = d.groupDelaySamples (300.0, fs) * 1000.0 / fs;
    const double high = d.groupDelaySamples (3500.0, fs) * 1000.0 / fs;
    std::printf ("    group delay of the chain: 300 Hz %.2f ms, 3.5 kHz %.2f ms\n", low, high);
    EXPECT_TRUE (high > low + 8.0);

    // And the real chain matches the formula: a 300 Hz and a 3.5 kHz burst arrive that far apart.
    const auto arrival = [&] (double freq)
    {
        analog::dsp::SpringDispersion chain;
        chain.prepare (d.getStretch(), analog::dsp::SpringTank::dispersionCoefficients[0]);
        double weighted = 0.0, total = 0.0;
        const int burst = 960;
        for (int i = 0; i < 9600; ++i)
        {
            const double w = i < burst ? 0.5 - 0.5 * std::cos (2.0 * analog::dsp::pi * i / burst) : 0.0;
            const float x = static_cast<float> (w * std::sin (2.0 * analog::dsp::pi * freq * i / fs));
            const double y = chain.process (x);
            weighted += y * y * i;
            total += y * y;
        }
        return (weighted / total - burst / 2.0) * 1000.0 / fs;
    };
    const double measuredLow = arrival (300.0), measuredHigh = arrival (3500.0);
    std::printf ("    measured burst delay: 300 Hz %.2f ms, 3.5 kHz %.2f ms\n", measuredLow, measuredHigh);
    EXPECT_NEAR (measuredHigh - measuredLow, high - low, 0.15 * (high - low));
}

TEST_CASE ("PlateReverb: the driver is clean when quiet and rounds off when pushed")
{
    const auto thd = [] (float drive, float amplitude)
    {
        auto s = neutral (0.0f, 0.3f);
        s.drive = drive;
        analog::dsp::PlateReverb r;
        r.setSettings (s);
        r.prepare (fs);
        const auto in = measure::sine (1000.0, fs, 24000, amplitude);
        std::vector<float> level (in.size());
        for (size_t i = 0; i < in.size(); ++i)
        {
            float wet[2] {};
            level[i] = r.processFrame (&in[i], 1, wet);
        }
        const double f = measure::amplitudeAt (level, 12000, 12000, 1000.0, fs);
        const double h3 = measure::amplitudeAt (level, 12000, 12000, 3000.0, fs);
        return std::pair { f / amplitude, h3 / f };
    };
    const auto [quietGain, quietThd] = thd (0.0f, 0.03f);
    const auto [pushedGain, pushedThd] = thd (1.0f, 0.5f);
    std::printf ("    3rd harmonic: quiet %.4f %%, pushed %.2f %% (gain %.2f)\n", 100.0 * quietThd, 100.0 * pushedThd, pushedGain);
    EXPECT_NEAR (quietGain, 1.0, 0.01); // unity gain when quiet
    EXPECT_TRUE (quietThd < 0.001);
    EXPECT_TRUE (pushedThd > 0.03);
}

TEST_CASE ("PlateReverb: long decay, full drive and hot input stay bounded and die away")
{
    for (const float type : { 0.0f, 1.0f })
    {
        auto s = neutral (type, 20.0f); // past the knob's range
        s.drive = 1.0f;
        s.modulation = 1.0f;
        auto in = noise (static_cast<int> (fs * 2), 1.0f);
        in.resize (static_cast<size_t> (fs * 6), 0.0f);
        const auto out = run (s, in);
        float peak = 0.0f;
        bool finite = true;
        for (size_t i = 0; i < out.left.size(); ++i)
        {
            finite = finite && std::isfinite (out.left[i]) && std::isfinite (out.right[i]);
            peak = std::max ({ peak, std::abs (out.left[i]), std::abs (out.right[i]) });
        }
        EXPECT_TRUE (finite);
        EXPECT_TRUE (peak < 4.0f);

        // A short decay after that must really end: no hidden feedback above unity.
        const auto shortDecay = neutral (type, 0.5f);
        auto silentAfter = noise (static_cast<int> (fs), 1.0f);
        silentAfter.resize (static_cast<size_t> (fs * 4), 0.0f);
        const auto ended = run (shortDecay, silentAfter);
        EXPECT_TRUE (rmsDb (ended.left, static_cast<int> (fs * 3.5), static_cast<int> (fs * 4)) < -100.0);
    }
}
