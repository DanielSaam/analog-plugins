#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/Gate.h>
#include <analog/dsp/SoftClipper.h>

#include <algorithm>
#include <cstdio>

using namespace analog::dsp;

namespace
{
constexpr double rate = 192000.0; // the vocal strip runs its chain at 4x 48 kHz

int samples (double milliseconds) { return static_cast<int> (milliseconds * 0.001 * rate + 0.5); }

/** Runs a mono sine of the given level (dB peak) through the gate, returns the output. */
std::vector<float> runGate (Gate& gate, float levelDb, double milliseconds, double freq = 220.0)
{
    auto signal = measure::sine (freq, rate, samples (milliseconds), dbToGain (levelDb));
    for (auto& x : signal)
        gate.processFrame (&x, 1);
    return signal;
}

/** Output level change in dB over the last 50 ms of a gate run. */
double gainDb (const std::vector<float>& out, float levelDb, double freq = 220.0)
{
    const int len = samples (50.0);
    const double amp = measure::amplitudeAt (out, static_cast<int> (out.size()) - len, len, freq, rate);
    return 20.0 * std::log10 (amp) - levelDb;
}

Gate makeGate (float thresholdDb, float rangeDb, float releaseMs, bool expander)
{
    Gate g;
    g.prepare (rate);
    g.setSettings ({ thresholdDb, rangeDb, releaseMs, expander });
    return g;
}

double harmonicDb (const std::vector<float>& y, double f0, int harmonic)
{
    const int len = static_cast<int> (y.size());
    const double fundamental = measure::amplitudeAt (y, 0, len, f0, rate);
    return 20.0 * std::log10 (measure::amplitudeAt (y, 0, len, f0 * harmonic, rate) / fundamental);
}
} // namespace

// ---------------------------------------------------------------- Gate

TEST_CASE ("Gate: open gate is bit-transparent above threshold")
{
    for (bool expander : { false, true })
    {
        auto gate = makeGate (-40.0f, 30.0f, 100.0f, expander);
        const auto in = measure::sine (220.0, rate, samples (200.0), dbToGain (-20.0f));
        auto out = in;
        for (auto& x : out)
            gate.processFrame (&x, 1);

        bool same = true;
        for (size_t i = 0; i < in.size(); ++i)
            same = same && in[i] == out[i];
        EXPECT_TRUE (same);
    }
}

TEST_CASE ("Gate: closed gate attenuates by exactly the range")
{
    for (float range : { 10.0f, 30.0f, 60.0f })
    {
        auto gate = makeGate (-40.0f, range, 50.0f, false);
        const auto out = runGate (gate, -55.0f, 800.0);
        EXPECT_NEAR (gainDb (out, -55.0f), -range, 0.1);
    }
}

TEST_CASE ("Gate: hysteresis keeps the gate open just below threshold, but not further down")
{
    auto gate = makeGate (-40.0f, 40.0f, 30.0f, false);
    runGate (gate, -80.0f, 300.0); // closes on near-silence
    EXPECT_NEAR (gate.getAttenuationDb(), 40.0, 0.05);

    // Closed: a level inside the hysteresis band does not open it.
    runGate (gate, -43.0f, 300.0);
    EXPECT_NEAR (gate.getAttenuationDb(), 40.0, 0.05);

    // Above threshold it opens; falling back into the band keeps it open.
    runGate (gate, -30.0f, 100.0);
    EXPECT_NEAR (gate.getAttenuationDb(), 0.0, 1e-6);
    auto band = runGate (gate, -43.0f, 300.0);
    EXPECT_NEAR (gainDb (band, -43.0f), 0.0, 0.01);

    // Below threshold - hysteresis it closes.
    runGate (gate, -50.0f, 400.0);
    EXPECT_NEAR (gate.getAttenuationDb(), 40.0, 0.05);
}

TEST_CASE ("Gate: opens within about a millisecond, holds, then releases with the set time")
{
    const float releaseMs = 200.0f;
    auto gate = makeGate (-40.0f, 40.0f, releaseMs, false);
    runGate (gate, -90.0f, 400.0);

    // Open: 0.5 ms time constant, so 99 % of the way (in dB) after ~2.3 ms.
    auto loud = measure::sine (1000.0, rate, samples (3.0), dbToGain (-20.0f));
    for (auto& x : loud)
        gate.processFrame (&x, 1);
    EXPECT_TRUE (gate.getAttenuationDb() < 0.5f);
    runGate (gate, -20.0f, 30.0, 1000.0); // fully open
    EXPECT_NEAR (gate.getAttenuationDb(), 0.0, 0.0);

    // Close: input stops. Detector fall + hold, then the release time constant.
    std::vector<float> trace;
    for (int i = 0; i < samples (1500.0); ++i)
    {
        float x = 0.0f;
        trace.push_back (gate.processFrame (&x, 1));
    }

    const auto firstMove = std::find_if (trace.begin(), trace.end(), [] (float a) { return a > 0.01f; }) - trace.begin();
    const auto at63 = std::find_if (trace.begin(), trace.end(), [] (float a) { return a >= 40.0f * 0.632f; }) - trace.begin();
    const double holdMs = 1000.0 * static_cast<double> (firstMove) / rate;
    const double releaseMeasuredMs = 1000.0 * static_cast<double> (at63 - firstMove) / rate;
    std::printf ("    hold %.1f ms, release to 63 %% %.1f ms\n", holdMs, releaseMeasuredMs);
    // Detector hold, detector fall from -20 to below threshold - hysteresis (26 dB, ~3 time
    // constants), then the gate hold.
    const double expectedHold = Gate::detectorHoldMs + 3.0 * Gate::detectorFallMs + Gate::holdMs;
    EXPECT_NEAR (holdMs, expectedHold, 5.0);
    EXPECT_NEAR (releaseMeasuredMs, releaseMs, releaseMs * 0.05);
}

TEST_CASE ("Gate: expander follows its 1:2 curve down to the range")
{
    for (float below : { 5.0f, 10.0f, 20.0f })
    {
        auto gate = makeGate (-40.0f, 30.0f, 50.0f, true);
        const float level = -40.0f - below;
        const auto out = runGate (gate, level, 800.0);
        const double expected = -std::min (30.0, static_cast<double> (below) * (Gate::expanderRatio - 1.0));
        EXPECT_NEAR (gainDb (out, level), expected, 0.25);
    }
}

TEST_CASE ("Gate: a closing gate does not distort a low voice (detector does not ride the waveform)")
{
    // 100 Hz at the threshold region with the expander working: the gain must be steady
    // within a cycle, so harmonics stay far down.
    auto gate = makeGate (-30.0f, 30.0f, 50.0f, true);
    const auto out = runGate (gate, -36.0f, 800.0, 100.0);
    const std::vector<float> tail (out.end() - samples (200.0), out.end());
    const double h2 = harmonicDb (tail, 100.0, 2), h3 = harmonicDb (tail, 100.0, 3);
    std::printf ("    expander at -6 dB: H2 %.1f dB, H3 %.1f dB\n", h2, h3);
    EXPECT_TRUE (h2 < -50.0 && h3 < -50.0);
}

// ---------------------------------------------------------------- Soft clipper

TEST_CASE ("Clipper: bit-transparent below the knee")
{
    SoftClipper c;
    c.setSettings ({ -1.0f, 0.5f });
    c.prepare (rate);

    const float knee = dbToGain (-1.0f) * (1.0f - SoftClipper::maxKneeDepth * 0.5f);
    const auto in = measure::sine (1000.0, rate, 4096, knee * 0.999f);
    auto out = in;
    float reduction = 0.0f;
    for (auto& x : out)
        reduction = std::max (reduction, c.processFrame (&x, 1));

    bool same = true;
    for (size_t i = 0; i < in.size(); ++i)
        same = same && in[i] == out[i];
    EXPECT_TRUE (same);
    EXPECT_NEAR (reduction, 0.0, 0.0);
}

TEST_CASE ("Clipper: never exceeds the ceiling, curve is monotonic and smooth at the knee")
{
    for (float softness : { 0.0f, 0.5f, 1.0f })
    {
        const float ceiling = dbToGain (-3.0f);
        const float knee = ceiling * (1.0f - SoftClipper::maxKneeDepth * softness);
        float previous = 0.0f, peak = 0.0f;
        bool monotonic = true;
        for (int i = 0; i <= 40000; ++i)
        {
            const float x = static_cast<float> (i) * 1.0e-4f; // 0 .. +12 dB
            const float y = SoftClipper::clip (x, ceiling, knee);
            monotonic = monotonic && y >= previous;
            previous = y;
            peak = std::max (peak, y);
            EXPECT_NEAR (SoftClipper::clip (-x, ceiling, knee), -y, 0.0); // symmetric
        }
        EXPECT_TRUE (monotonic);
        EXPECT_TRUE (peak <= ceiling);

        if (softness > 0.0f)
        {
            // Slope 1 just above the knee: no kink.
            const float d = 1.0e-4f;
            const double slope = (SoftClipper::clip (knee + d, ceiling, knee) - SoftClipper::clip (knee, ceiling, knee)) / d;
            EXPECT_NEAR (slope, 1.0, 0.01);
        }
    }
}

TEST_CASE ("Clipper: harmonics grow with drive, odd only; softer knee means less high-order distortion")
{
    const double f0 = 1000.0;
    auto run = [&] (float softness, float overDb)
    {
        SoftClipper c;
        c.setSettings ({ 0.0f, softness });
        c.prepare (rate);
        auto y = measure::sine (f0, rate, 19200, dbToGain (overDb));
        for (auto& x : y)
            c.processFrame (&x, 1);
        return y;
    };

    const auto light = run (0.5f, 1.0f);
    const auto heavy = run (0.5f, 6.0f);
    const auto hard = run (0.0f, 6.0f);
    const auto soft = run (1.0f, 6.0f);

    const double h3Light = harmonicDb (light, f0, 3), h3Heavy = harmonicDb (heavy, f0, 3);
    const double h2Heavy = harmonicDb (heavy, f0, 2);
    const double h7Hard = harmonicDb (hard, f0, 7), h7Soft = harmonicDb (soft, f0, 7);
    std::printf ("    H3 +1 dB %.1f dB, +6 dB %.1f dB; H2 +6 dB %.1f dB; H7 hard %.1f dB, soft %.1f dB\n",
                 h3Light, h3Heavy, h2Heavy, h7Hard, h7Soft);

    EXPECT_TRUE (h3Heavy > h3Light + 6.0);
    EXPECT_TRUE (h2Heavy < -90.0);
    EXPECT_TRUE (h7Soft < h7Hard - 6.0);
}

TEST_CASE ("Clipper: ceiling changes are smoothed, no step in the output")
{
    SoftClipper c;
    c.setSettings ({ 0.0f, 0.0f });
    c.prepare (rate);
    float x = 2.0f;
    c.processFrame (&x, 1);
    EXPECT_NEAR (x, 1.0, 1e-6);

    c.setSettings ({ -12.0f, 0.0f });
    float y = 2.0f;
    c.processFrame (&y, 1);
    EXPECT_TRUE (y > 0.99f); // one sample later it has barely moved

    for (int i = 0; i < samples (200.0); ++i)
    {
        y = 2.0f;
        c.processFrame (&y, 1);
    }
    EXPECT_NEAR (y, dbToGain (-12.0f), 1e-4);
}
