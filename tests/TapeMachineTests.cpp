#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/TapeMachine.h>

#include <cstdio>
#include <vector>

using analog::dsp::TapeSaturator;
using analog::dsp::TapeTone;
using analog::dsp::TapeVoicing;

namespace
{
constexpr double fsOver = 192000.0; // the saturator runs at 4x in the plugin
constexpr double fsBase = 48000.0;
constexpr float zeroVuPeak = 0.17783f; // -18 dBFS RMS sine (0 VU)

float dbToGain (float db) { return analog::dsp::dbToGain (db); }

std::vector<float> saturate (double freq, float amplitude, float inputDb, float bias, float speed = 1.0f, int seconds = 1)
{
    TapeSaturator tape;
    tape.setInputDb (inputDb);
    tape.setBias (bias);
    tape.setSpeed (speed);
    tape.prepare (fsOver);
    auto signal = measure::sine (freq, fsOver, static_cast<int> (fsOver) * seconds, amplitude);
    for (auto& x : signal)
        tape.processFrame (&x, 1);
    return signal;
}

/** Level of a harmonic relative to the fundamental, in dB, from the second half of the signal. */
double harmonicDb (const std::vector<float>& y, double f0, int harmonic, double fs = fsOver)
{
    const int start = static_cast<int> (y.size() / 2);
    const int len = static_cast<int> (y.size() / 2);
    const double fundamental = measure::amplitudeAt (y, start, len, f0, fs);
    return 20.0 * std::log10 (measure::amplitudeAt (y, start, len, f0 * harmonic, fs) / fundamental);
}

/** THD from harmonics 2..9 in percent. */
double thdPercent (const std::vector<float>& y, double f0)
{
    const int start = static_cast<int> (y.size() / 2);
    const int len = static_cast<int> (y.size() / 2);
    const double fundamental = measure::amplitudeAt (y, start, len, f0, fsOver);
    double sum = 0.0;
    for (int h = 2; h <= 9; ++h)
    {
        const double a = measure::amplitudeAt (y, start, len, f0 * h, fsOver);
        sum += a * a;
    }
    return 100.0 * std::sqrt (sum) / fundamental;
}

double gainDb (const std::vector<float>& y, double freq, float amplitude, double fs = fsOver)
{
    const int start = static_cast<int> (y.size() / 2);
    const int len = static_cast<int> (y.size() / 2);
    return 20.0 * std::log10 (measure::amplitudeAt (y, start, len, freq, fs) / amplitude);
}

TapeTone makeTone (float speed, float bump, float bias)
{
    TapeTone tone;
    tone.setSpeed (speed);
    tone.setBump (bump);
    tone.setBias (bias);
    tone.prepare (fsBase);
    return tone;
}

double toneDb (const TapeTone& t, double hz) { return 20.0 * std::log10 (t.magnitudeAt (hz)); }
} // namespace

TEST_CASE ("TapeSaturator: small signals pass flat from 20 Hz to 20 kHz (emphasis cancels)")
{
    for (float speed : { 0.0f, 1.0f, 2.0f })
        for (double f : { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 20000.0 })
        {
            const auto y = saturate (f, 1.0e-4f, 0.0f, 0.0f, speed);
            EXPECT_NEAR (gainDb (y, f, 1.0e-4f), 0.0, 0.05);
        }
}

TEST_CASE ("TapeSaturator: about 0.4 % THD at 0 VU, about 3 % at +12 dB (tape at its operating levels)")
{
    const double atZeroVu = thdPercent (saturate (1000.0, zeroVuPeak, 0.0f, 0.0f), 1000.0);
    const double atPlus12 = thdPercent (saturate (1000.0, zeroVuPeak, 12.0f, 0.0f), 1000.0);
    std::printf ("    THD 1 kHz: 0 VU %.2f %%, +12 dB %.2f %%\n", atZeroVu, atPlus12);
    EXPECT_TRUE (atZeroVu > 0.2 && atZeroVu < 0.6);
    EXPECT_TRUE (atPlus12 > 2.0 && atPlus12 < 5.0);
}

TEST_CASE ("TapeSaturator: THD rises steadily with the input")
{
    double previous = 0.0;
    bool rising = true;
    for (float inputDb : { -6.0f, 0.0f, 6.0f, 12.0f, 18.0f, 24.0f })
    {
        const double thd = thdPercent (saturate (1000.0, zeroVuPeak, inputDb, 0.0f), 1000.0);
        std::printf ("    input %+5.1f dB: THD %.2f %%\n", inputDb, thd);
        rising = rising && thd > previous;
        previous = thd;
    }
    EXPECT_TRUE (rising);
}

TEST_CASE ("TapeSaturator: mostly odd harmonics, some 2nd, no DC")
{
    const auto y = saturate (1000.0, zeroVuPeak, 9.0f, 0.0f, 1.0f, 2);
    const double h2 = harmonicDb (y, 1000.0, 2), h3 = harmonicDb (y, 1000.0, 3);
    std::printf ("    +9 dB: H2 %.1f dB, H3 %.1f dB\n", h2, h3);
    EXPECT_TRUE (h3 > h2 + 6.0);
    EXPECT_TRUE (h2 > -60.0);
    EXPECT_NEAR (measure::mean (y, static_cast<int> (fsOver), static_cast<int> (fsOver)), 0.0, 1.0e-4);
}

TEST_CASE ("TapeSaturator: highs saturate before lows (pre-emphasis)")
{
    // Same hot level at 100 Hz and 8 kHz: the high tone is compressed more.
    const float hot = zeroVuPeak * dbToGain (12.0f);
    const double low = gainDb (saturate (100.0, hot, 0.0f, 0.0f), 100.0, hot);
    const double high = gainDb (saturate (8000.0, hot, 0.0f, 0.0f), 8000.0, hot);
    std::printf ("    +12 dB over 0 VU: gain at 100 Hz %.2f dB, at 8 kHz %.2f dB\n", low, high);
    EXPECT_TRUE (high < low - 1.0);
}

TEST_CASE ("TapeSaturator: lower speed has more high-frequency saturation")
{
    const float hot = zeroVuPeak * dbToGain (9.0f);
    const double slow = gainDb (saturate (8000.0, hot, 0.0f, 0.0f, 0.0f), 8000.0, hot);
    const double fast = gainDb (saturate (8000.0, hot, 0.0f, 0.0f, 2.0f), 8000.0, hot);
    std::printf ("    8 kHz +9 dB: 7.5 ips %.2f dB, 30 ips %.2f dB\n", slow, fast);
    EXPECT_TRUE (slow < fast - 0.5);
}

TEST_CASE ("TapeSaturator: under-bias is dirtier (more 2nd and 3rd), over-bias cleaner")
{
    const auto under = saturate (1000.0, zeroVuPeak, 6.0f, -1.0f);
    const auto normal = saturate (1000.0, zeroVuPeak, 6.0f, 0.0f);
    const auto over = saturate (1000.0, zeroVuPeak, 6.0f, 1.0f);
    std::printf ("    THD under %.2f %%, calibrated %.2f %%, over %.2f %%; H2 under %.1f dB, calibrated %.1f dB\n",
                 thdPercent (under, 1000.0), thdPercent (normal, 1000.0), thdPercent (over, 1000.0),
                 harmonicDb (under, 1000.0, 2), harmonicDb (normal, 1000.0, 2));
    EXPECT_TRUE (thdPercent (under, 1000.0) > 1.5 * thdPercent (normal, 1000.0));
    EXPECT_TRUE (thdPercent (over, 1000.0) < 0.75 * thdPercent (normal, 1000.0));
    EXPECT_TRUE (harmonicDb (under, 1000.0, 2) > harmonicDb (normal, 1000.0, 2) + 3.0);
}

TEST_CASE ("TapeSaturator: the curve is monotonic, unity for small signals and bounded")
{
    for (float bias : { -1.0f, 0.0f, 1.0f })
    {
        EXPECT_NEAR (TapeSaturator::shape (1.0e-4f, bias) / 1.0e-4f, 1.0, 0.01);
        float previous = TapeSaturator::shape (-20.0f, bias);
        bool monotonic = true;
        for (float x = -20.0f; x <= 20.0f; x += 0.01f)
        {
            const float y = TapeSaturator::shape (x, bias);
            monotonic = monotonic && y >= previous;
            previous = y;
        }
        EXPECT_TRUE (monotonic);
        EXPECT_TRUE (std::abs (TapeSaturator::shape (100.0f, bias)) < 2.0f && std::abs (TapeSaturator::shape (-100.0f, bias)) < 2.0f);
    }
}

TEST_CASE ("TapeSaturator: sineGain matches the measured gain of the curve")
{
    for (float amplitude : { 0.1f, 0.5f, 1.0f, 3.0f })
    {
        std::vector<float> y (4800);
        for (size_t i = 0; i < y.size(); ++i)
            y[i] = TapeSaturator::shape (amplitude * static_cast<float> (std::sin (2.0 * analog::dsp::pi * 1000.0 * static_cast<double> (i) / fsBase)), 0.0f);
        const double measured = measure::amplitudeAt (y, 0, 4800, 1000.0, fsBase) / amplitude;
        EXPECT_NEAR (TapeSaturator::sineGain (amplitude, 0.0f), measured, 0.005);
    }
}

TEST_CASE ("TapeSaturator: changing speed and bias while playing does not click")
{
    TapeSaturator tape;
    tape.prepare (fsOver);
    auto x = measure::sine (200.0, fsOver, static_cast<int> (fsOver), 0.3f);
    float maxStep = 0.0f, last = 0.0f;
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (i == x.size() / 2)
        {
            tape.setSpeed (0.0f);
            tape.setBias (-1.0f);
        }
        tape.processFrame (&x[i], 1);
        if (i > 1000)
            maxStep = std::max (maxStep, std::abs (x[i] - last));
        last = x[i];
    }
    // A 200 Hz sine at 0.3 moves at most 0.3 * 2 pi * 200 / fs per sample.
    const float sineStep = 0.3f * 2.0f * 3.14159f * 200.0f / static_cast<float> (fsOver);
    EXPECT_TRUE (maxStep < 1.5f * sineStep);
}

TEST_CASE ("TapeVoicing: the three speeds and their order")
{
    const auto slow = TapeVoicing::at (0.0f), mid = TapeVoicing::at (1.0f), fast = TapeVoicing::at (2.0f);
    EXPECT_NEAR (slow.bumpHz, 45.0, 0.01);
    EXPECT_NEAR (mid.bumpHz, 65.0, 0.01);
    EXPECT_NEAR (fast.bumpHz, 110.0, 0.01);
    EXPECT_TRUE (slow.lossHz < mid.lossHz && mid.lossHz < fast.lossHz);
    EXPECT_TRUE (slow.emphasisDb > mid.emphasisDb && mid.emphasisDb > fast.emphasisDb);
    const auto between = TapeVoicing::at (0.5f);
    EXPECT_TRUE (between.bumpHz > slow.bumpHz && between.bumpHz < mid.bumpHz);
}

TEST_CASE ("TapeTone: head bump at the speed's frequency, with the dip above it")
{
    for (float speed : { 0.0f, 1.0f, 2.0f })
    {
        const auto tone = makeTone (speed, 1.0f, 0.0f);
        const double bumpHz = TapeVoicing::at (speed).bumpHz;
        // Find the peak of the response below 400 Hz.
        double peakHz = 0.0, peakDb = -100.0;
        for (double f = 20.0; f < 400.0; f *= 1.01)
            if (toneDb (tone, f) > peakDb)
            {
                peakDb = toneDb (tone, f);
                peakHz = f;
            }
        std::printf ("    speed %.0f: bump %.1f dB at %.0f Hz (set %.0f Hz), at 2.3x %.2f dB\n", speed, peakDb, peakHz, bumpHz,
                     toneDb (tone, bumpHz * TapeTone::dipRatio));
        EXPECT_NEAR (peakDb, TapeTone::maxBumpDb, 0.6);
        EXPECT_NEAR (std::log2 (peakHz / bumpHz), 0.0, 0.2);
        EXPECT_TRUE (toneDb (tone, bumpHz * TapeTone::dipRatio) < -0.5);
    }
}

TEST_CASE ("TapeTone: flat mids at 15 ips (bump 0, calibrated bias)")
{
    const auto tone = makeTone (1.0f, 0.0f, 0.0f);
    for (double f : { 100.0, 300.0, 1000.0, 3000.0, 6000.0 })
        EXPECT_NEAR (toneDb (tone, f), 0.0, 0.3);
}

TEST_CASE ("TapeTone: gap loss rolls off the highs, more at lower speed")
{
    const auto slow = makeTone (0.0f, 0.0f, 0.0f), mid = makeTone (1.0f, 0.0f, 0.0f), fast = makeTone (2.0f, 0.0f, 0.0f);
    std::printf ("    at 15 kHz: 7.5 ips %.1f dB, 15 ips %.1f dB, 30 ips %.1f dB\n", toneDb (slow, 15000.0), toneDb (mid, 15000.0),
                 toneDb (fast, 15000.0));
    EXPECT_TRUE (toneDb (slow, 15000.0) < toneDb (mid, 15000.0) - 2.0);
    EXPECT_TRUE (toneDb (mid, 15000.0) < toneDb (fast, 15000.0) - 0.5);
    EXPECT_TRUE (toneDb (slow, 15000.0) < -4.0);
    EXPECT_TRUE (toneDb (fast, 10000.0) > -1.0);
}

TEST_CASE ("TapeTone: over-bias is darker, under-bias a little brighter")
{
    const auto under = makeTone (1.0f, 0.0f, -1.0f), normal = makeTone (1.0f, 0.0f, 0.0f), over = makeTone (1.0f, 0.0f, 1.0f);
    std::printf ("    at 10 kHz: under %.1f dB, calibrated %.1f dB, over %.1f dB\n", toneDb (under, 10000.0), toneDb (normal, 10000.0),
                 toneDb (over, 10000.0));
    EXPECT_TRUE (toneDb (over, 10000.0) < toneDb (normal, 10000.0) - 2.0);
    EXPECT_TRUE (toneDb (under, 10000.0) > toneDb (normal, 10000.0) + 0.5);
    EXPECT_NEAR (toneDb (over, 500.0), toneDb (normal, 500.0), 0.2); // the tilt leaves the mids alone
}

TEST_CASE ("TapeTone: the processed signal matches magnitudeAt")
{
    auto tone = makeTone (1.0f, 0.7f, 0.3f);
    for (double f : { 65.0, 150.0, 1000.0, 12000.0 })
    {
        tone.reset();
        auto y = measure::sine (f, fsBase, 48000, 0.25f);
        for (auto& v : y)
            tone.processFrame (&v, 1);
        EXPECT_NEAR (gainDb (y, f, 0.25f, fsBase), toneDb (tone, f), 0.05);
    }
}
