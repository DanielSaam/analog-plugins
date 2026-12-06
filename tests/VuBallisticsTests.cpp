#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/VuBallistics.h>

#include <algorithm>
#include <cstdio>

using namespace analog::dsp;

namespace
{
constexpr double rate = 48000.0;

struct Trace
{
    std::vector<float> levels; // reading after each sample
};

Trace runSine (VuBallistics& vu, double freq, float amplitude, double seconds, int channels = 1)
{
    const auto signal = measure::sine (freq, rate, static_cast<int> (seconds * rate), amplitude);
    Trace t;
    t.levels.reserve (signal.size());
    for (float x : signal)
    {
        const float frame[2] { x, x };
        vu.processFrame (frame, channels);
        t.levels.push_back (vu.getLevel());
    }
    return t;
}

VuBallistics makeVu()
{
    VuBallistics vu;
    vu.prepare (rate);
    return vu;
}
} // namespace

TEST_CASE ("VU: a steady sine reads its RMS level, mono and stereo")
{
    for (int channels : { 1, 2 })
        for (float amplitude : { 0.05f, 0.25f, 1.0f })
        {
            auto vu = makeVu();
            const auto t = runSine (vu, 1000.0, amplitude, 2.0, channels);
            // Average over the last 100 ms (the needle has a little 2f ripple).
            double sum = 0.0;
            const int n = static_cast<int> (0.1 * rate);
            for (int i = static_cast<int> (t.levels.size()) - n; i < static_cast<int> (t.levels.size()); ++i)
                sum += t.levels[static_cast<size_t> (i)];
            const double readingDb = 20.0 * std::log10 (sum / n);
            const double rmsDb = 20.0 * std::log10 (amplitude / std::sqrt (2.0));
            std::printf ("    %d ch, sine %.2f: reads %.2f dB, RMS %.2f dB\n", channels, static_cast<double> (amplitude), readingDb, rmsDb);
            EXPECT_NEAR (readingDb, rmsDb, 0.1);
        }
}

TEST_CASE ("VU: 300 ms to 99 % of the reading, 1 to 1.5 % overshoot")
{
    auto vu = makeVu();
    const float amplitude = 0.5f;
    const auto t = runSine (vu, 1000.0, amplitude, 1.5);
    const double target = amplitude / std::sqrt (2.0);

    int first99 = -1;
    for (size_t i = 0; i < t.levels.size(); ++i)
        if (t.levels[i] >= 0.99 * target)
        {
            first99 = static_cast<int> (i);
            break;
        }
    const double peak = *std::max_element (t.levels.begin(), t.levels.end());
    const double riseMs = 1000.0 * first99 / rate;
    const double overshootPct = 100.0 * (peak / target - 1.0);
    std::printf ("    99 %% after %.0f ms, overshoot %.2f %%\n", riseMs, overshootPct);
    EXPECT_NEAR (riseMs, 300.0, 15.0);
    EXPECT_TRUE (overshootPct > 0.8 && overshootPct < 1.8);
}

TEST_CASE ("VU: falls back like the movement and settles to zero in silence")
{
    auto vu = makeVu();
    runSine (vu, 1000.0, 0.5f, 1.0);
    const float before = vu.getLevel();
    for (int i = 0; i < static_cast<int> (0.3 * rate); ++i)
    {
        const float zero = 0.0f;
        vu.processFrame (&zero, 1);
    }
    const float after300 = vu.getLevel();
    for (int i = 0; i < static_cast<int> (1.5 * rate); ++i)
    {
        const float zero = 0.0f;
        vu.processFrame (&zero, 1);
    }
    std::printf ("    %.3f -> %.4f after 300 ms -> %.6f after 1.8 s\n", static_cast<double> (before), static_cast<double> (after300),
                 static_cast<double> (vu.getLevel()));
    EXPECT_TRUE (after300 < 0.02f * before); // the same 300 ms the other way
    EXPECT_TRUE (vu.getLevel() < 1.0e-4f);
    EXPECT_TRUE (vu.getLevel() >= 0.0f);
}

TEST_CASE ("VU: low tones read correctly with small needle ripple")
{
    auto vu = makeVu();
    const float amplitude = 0.5f;
    const auto t = runSine (vu, 60.0, amplitude, 2.0);
    const int n = static_cast<int> (0.2 * rate);
    const auto from = t.levels.end() - n;
    const double lo = *std::min_element (from, t.levels.end()), hi = *std::max_element (from, t.levels.end());
    const double rippleDb = 20.0 * std::log10 (hi / lo);
    const double midDb = 20.0 * std::log10 (std::sqrt (lo * hi));
    std::printf ("    60 Hz: reads %.2f dB, ripple %.2f dB\n", midDb, rippleDb);
    EXPECT_NEAR (midDb, 20.0 * std::log10 (amplitude / std::sqrt (2.0)), 0.15);
    EXPECT_TRUE (rippleDb < 0.5);
}
