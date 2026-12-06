#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/ConsoleEq.h>
#include <analog/dsp/DeEsser.h>
#include <analog/dsp/FetCompressor.h>
#include <analog/dsp/OptoCompressor.h>
#include <analog/dsp/Preamp.h>

#include <cstdio>

using namespace analog::dsp;

namespace
{
constexpr double osRate = 192000.0; // the vocal strip runs its chain at 4x 48 kHz

int ms (double milliseconds, double rate) { return static_cast<int> (milliseconds * 0.001 * rate + 0.5); }

/** Runs a mono sine through a "tick + processSample" style block, returns the output. */
template <typename Block>
std::vector<float> runTicked (Block& block, double freq, float amplitude, double rate, double seconds = 0.5)
{
    auto signal = measure::sine (freq, rate, static_cast<int> (rate * seconds), amplitude);
    for (auto& x : signal)
    {
        block.tick();
        x = block.processSample (0, x);
    }
    return signal;
}

double harmonicDb (const std::vector<float>& y, double f0, int harmonic, double rate)
{
    const int len = static_cast<int> (y.size() / 2);
    const double fundamental = measure::amplitudeAt (y, len, len, f0, rate);
    return 20.0 * std::log10 (measure::amplitudeAt (y, len, len, f0 * harmonic, rate) / fundamental);
}

double gainAt (const std::vector<float>& y, double freq, float inputAmplitude, double rate)
{
    const int len = static_cast<int> (y.size() / 2);
    return 20.0 * std::log10 (measure::amplitudeAt (y, len, len, freq, rate) / inputAmplitude);
}
} // namespace

// ---------------------------------------------------------------- Preamp

TEST_CASE ("Preamp: clean at 0 dB without HPF is bit-transparent, polarity flips")
{
    Preamp p;
    Preamp::Settings s;
    s.character = Preamp::Character::clean;
    s.drive = 1.0f;
    p.setSettings (s);
    p.prepare (osRate);

    const auto in = measure::sine (1000.0, osRate, 2048, 0.7f);
    auto out = in;
    for (auto& x : out) { p.tick(); x = p.processSample (0, x); }

    bool same = true;
    for (size_t i = 0; i < in.size(); ++i) same = same && in[i] == out[i];
    EXPECT_TRUE (same);

    s.invertPolarity = true;
    p.setSettings (s);
    p.prepare (osRate);
    p.tick();
    EXPECT_NEAR (p.processSample (0, 0.5f), -0.5, 1e-6);
}

TEST_CASE ("Preamp: HPF is -3 dB at its corner, gain is applied")
{
    Preamp p;
    Preamp::Settings s;
    s.character = Preamp::Character::clean;
    s.hpfHz = 100.0f;
    s.gainDb = 6.0f;
    p.setSettings (s);
    p.prepare (osRate);

    EXPECT_NEAR (gainAt (runTicked (p, 100.0, 0.1f, osRate, 1.0), 100.0, 0.1f, osRate), 6.0 - 3.01, 0.05);
    p.reset();
    EXPECT_NEAR (gainAt (runTicked (p, 3000.0, 0.1f, osRate), 3000.0, 0.1f, osRate), 6.0, 0.02);
}

TEST_CASE ("Preamp: small-signal gain stays at unity for every character")
{
    for (auto c : { Preamp::Character::iron, Preamp::Character::tube })
    {
        Preamp p;
        Preamp::Settings s;
        s.character = c;
        s.drive = 0.6f;
        p.setSettings (s);
        p.prepare (osRate);
        EXPECT_NEAR (gainAt (runTicked (p, 1000.0, 0.001f, osRate), 1000.0, 0.001f, osRate), 0.0, 0.05);
    }
}

TEST_CASE ("Preamp: iron saturates lows harder and is odd-order, tube is even-order")
{
    auto run = [] (Preamp::Character c, double freq)
    {
        Preamp p;
        Preamp::Settings s;
        s.character = c;
        s.drive = 0.5f;
        p.setSettings (s);
        p.prepare (osRate);
        return runTicked (p, freq, 0.3f, osRate, 1.0);
    };

    const auto ironLow = run (Preamp::Character::iron, 50.0);
    const auto ironMid = run (Preamp::Character::iron, 2000.0);
    const auto tube = run (Preamp::Character::tube, 1000.0);

    const double ironLowH3 = harmonicDb (ironLow, 50.0, 3, osRate);
    const double ironMidH3 = harmonicDb (ironMid, 2000.0, 3, osRate);
    const double ironLowH2 = harmonicDb (ironLow, 50.0, 2, osRate);
    const double tubeH2 = harmonicDb (tube, 1000.0, 2, osRate);
    const double tubeH3 = harmonicDb (tube, 1000.0, 3, osRate);

    std::printf ("    iron H3 @50Hz %.1f dB, @2kHz %.1f dB, H2 @50Hz %.1f dB | tube H2 %.1f dB, H3 %.1f dB\n",
                 ironLowH3, ironMidH3, ironLowH2, tubeH2, tubeH3);

    EXPECT_TRUE (ironLowH3 > ironMidH3 + 6.0); // transformer: more distortion in the low end
    EXPECT_TRUE (ironLowH3 > ironLowH2 + 20.0); // symmetric: odd harmonics only
    EXPECT_TRUE (tubeH2 > tubeH3);              // tube: 2nd harmonic dominates
    EXPECT_NEAR (measure::mean (tube, static_cast<int> (osRate / 2), static_cast<int> (osRate / 2)), 0.0, 1e-4);
}

// ---------------------------------------------------------------- EQ

TEST_CASE ("ConsoleEq: flat at 0 dB, bands land where they are set")
{
    ConsoleEq eq;
    eq.prepare (48000.0);

    for (double f : { 20.0, 300.0, 3000.0, 15000.0 })
        EXPECT_NEAR (eq.magnitudeAt (f), 1.0, 1e-9);

    auto s = ConsoleEq::defaultSettings();
    s[ConsoleEq::lmf] = { 300.0f, -4.0f, 1.2f };
    s[ConsoleEq::hmf] = { 4000.0f, 5.0f, 0.9f };
    eq.setSettings (s);
    eq.prepare (48000.0); // snap smoothers

    EXPECT_NEAR (20.0 * std::log10 (eq.magnitudeAt (300.0)), -4.0, 0.15);
    EXPECT_NEAR (20.0 * std::log10 (eq.magnitudeAt (4000.0)), 5.0, 0.15);
    EXPECT_NEAR (20.0 * std::log10 (eq.magnitudeAt (40.0)), 0.0, 0.2);
}

TEST_CASE ("ConsoleEq: smoothed moves end on the target response")
{
    ConsoleEq eq;
    eq.prepare (48000.0);
    auto s = ConsoleEq::defaultSettings();
    s[ConsoleEq::hf] = { 12000.0f, 6.0f, 0.7071f };
    eq.setSettings (s);

    for (int i = 0; i < 48000; ++i)
    {
        eq.tick();
        eq.processSample (0, 0.0f);
    }

    EXPECT_NEAR (20.0 * std::log10 (eq.magnitudeAt (20000.0)), 5.0, 1.0);
    EXPECT_NEAR (20.0 * std::log10 (eq.magnitudeAt (1000.0)), 0.0, 0.2);
}

// ---------------------------------------------------------------- FET

TEST_CASE ("FetCompressor: knee narrows with ratio, smash over-compresses")
{
    EXPECT_NEAR (FetCompressor::kneeForRatio (4.0f), 6.0, 1e-6);
    EXPECT_TRUE (FetCompressor::kneeForRatio (20.0f) < FetCompressor::kneeForRatio (8.0f));

    FetCompressor fet;
    FetCompressor::Settings s;
    s.smash = true;
    fet.setSettings (s);
    const auto c = fet.getCompressorSettings();

    // Well above threshold the output level falls while the input rises.
    EXPECT_TRUE (Compressor::computeOutputLevelDb (0.0f, c) < Compressor::computeOutputLevelDb (-10.0f, c));
}

TEST_CASE ("FetCompressor: steady GR, fast attack, colour only while compressing")
{
    FetCompressor fet;
    FetCompressor::Settings s;
    s.inputDb = 0.0f;
    s.ratio = 4.0f;
    s.attackMs = 0.02f; // 20 us
    s.releaseMs = 100.0f;
    fet.setSettings (s);
    fet.prepare (osRate);

    // Constant level -6 dBFS: 12 dB over the fixed -18 dB threshold -> 9 dB GR at 4:1.
    float frame[1] {};
    float gr = 0.0f;
    for (int i = 0; i < ms (1.0, osRate); ++i)
    {
        frame[0] = 0.5f;
        gr = fet.processFrame (frame, 1);
    }
    EXPECT_NEAR (gr, 12.0 - 12.0 / 4.0, 0.05);

    // Below threshold: no GR and no colour (output equals input exactly).
    FetCompressor quiet;
    quiet.setSettings (s);
    quiet.prepare (osRate);
    bool transparent = true;
    for (int i = 0; i < 1000; ++i)
    {
        frame[0] = 0.01f;
        quiet.processFrame (frame, 1);
        transparent = transparent && std::abs (frame[0] - 0.01f) < 1e-7f;
    }
    EXPECT_TRUE (transparent);
}

// ---------------------------------------------------------------- Opto

TEST_CASE ("OptoCompressor: peak reduction 0 leaves normal levels alone")
{
    OptoCompressor opto;
    opto.setSettings ({ 0.0f, 0.0f });
    opto.prepare (48000.0);
    float gr = 0.0f;
    for (int i = 0; i < 48000; ++i)
        gr = opto.processLevel (dbToGain (-12.0f));
    EXPECT_NEAR (gr, 0.0, 1e-6);
}

TEST_CASE ("OptoCompressor: half the GR recovers fast, the rest slower after long compression")
{
    constexpr double fs = 48000.0;
    auto releaseCurve = [&] (double burstMs)
    {
        OptoCompressor opto;
        opto.setSettings ({ 40.0f, 0.0f }); // threshold about -26 dB
        opto.prepare (fs);

        float start = 0.0f;
        for (int i = 0; i < ms (burstMs, fs); ++i)
            start = opto.processLevel (1.0f);

        float after100 = 0.0f, after1000 = 0.0f;
        for (int i = 1; i <= ms (1000.0, fs); ++i)
        {
            const float gr = opto.processLevel (0.0f);
            if (i == ms (100.0, fs)) after100 = gr;
            if (i == ms (1000.0, fs)) after1000 = gr;
        }
        std::printf ("    burst %4.0f ms: GR %.1f dB -> %.1f dB after 100 ms -> %.1f dB after 1 s\n",
                     burstMs, static_cast<double> (start), static_cast<double> (after100), static_cast<double> (after1000));
        return std::array<float, 3> { start, after100, after1000 };
    };

    const auto shortBurst = releaseCurve (200.0);
    const auto longBurst = releaseCurve (5000.0);

    // Two-stage release: about half is gone after 100 ms in both cases.
    EXPECT_TRUE (shortBurst[1] < 0.6f * shortBurst[0]);
    EXPECT_TRUE (longBurst[1] < 0.6f * longBurst[0]);
    // Memory: after long compression the remaining GR hangs on much longer.
    EXPECT_TRUE (longBurst[2] > 1.5f * shortBurst[2]);
}

TEST_CASE ("OptoCompressor: attack is around 10 ms")
{
    OptoCompressor opto;
    opto.setSettings ({ 60.0f, 0.0f });
    opto.prepare (48000.0);

    float gr = 0.0f, settled = 0.0f;
    for (int i = 0; i < ms (10.0, 48000.0); ++i)
        gr = opto.processLevel (1.0f);
    for (int i = 0; i < ms (500.0, 48000.0); ++i)
        settled = opto.processLevel (1.0f);

    EXPECT_NEAR (gr / settled, 0.632, 0.05);
}

// ---------------------------------------------------------------- De-esser

TEST_CASE ("DeEsser: cuts the sibilance band, leaves the voice band untouched")
{
    constexpr double fs = 48000.0;
    DeEsser de;
    de.setSettings ({ 6000.0f, -30.0f, false });
    de.prepare (fs);

    const int n = static_cast<int> (fs);
    auto voice = measure::sine (1000.0, fs, n, 0.3f);
    auto ess = measure::sine (8000.0, fs, n, 0.3f);
    std::vector<float> out (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
    {
        float frame[1] { voice[static_cast<size_t> (i)] + ess[static_cast<size_t> (i)] };
        de.processFrame (frame, 1);
        out[static_cast<size_t> (i)] = frame[0];
    }

    const double voiceChange = gainAt (out, 1000.0, 0.3f, fs);
    const double essChange = gainAt (out, 8000.0, 0.3f, fs);
    std::printf ("    1 kHz %.2f dB, 8 kHz %.2f dB\n", voiceChange, essChange);

    EXPECT_NEAR (voiceChange, 0.0, 0.5);
    EXPECT_TRUE (essChange < -8.0);
}

TEST_CASE ("DeEsser: idle de-esser is transparent")
{
    DeEsser de;
    de.setSettings ({ 6000.0f, 0.0f, false });
    de.prepare (48000.0);

    bool same = true;
    const auto in = measure::sine (5000.0, 48000.0, 4800, 0.2f);
    for (float x : in)
    {
        float frame[1] { x };
        de.processFrame (frame, 1);
        same = same && std::abs (frame[0] - x) < 1e-6f;
    }
    EXPECT_TRUE (same);
}
