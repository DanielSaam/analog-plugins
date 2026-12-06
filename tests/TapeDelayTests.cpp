#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/TapeDelay.h>

#include <algorithm>
#include <array>

using analog::dsp::Ducker;
using analog::dsp::TapeDelay;
using analog::dsp::TapeDelaySettings;

namespace
{
constexpr double fs = 48000.0;

/** Clean settings: no colour, no motion, tone wide open. */
TapeDelaySettings clean (float delayMs, float feedback = 0.0f)
{
    TapeDelaySettings s;
    s.delayMs = delayMs;
    s.feedback = feedback;
    s.drive = 0.0f;
    s.wow = 0.0f;
    s.flutter = 0.0f;
    s.lowCutHz = 10.0f;
    s.highCutHz = 22000.0f;
    return s;
}

struct Stereo
{
    std::vector<float> left, right;
};

/** Runs left/right through a fresh delay prepared with the settings; returns the wet signal. */
Stereo run (const TapeDelaySettings& s, const std::vector<float>& inL, const std::vector<float>& inR)
{
    TapeDelay d;
    d.setSettings (s);
    d.prepare (fs, 4000.0f, 2);

    Stereo out { std::vector<float> (inL.size()), std::vector<float> (inL.size()) };
    for (size_t i = 0; i < inL.size(); ++i)
    {
        const float in[] { inL[i], inR[i] };
        float wet[2] {};
        d.processFrame (in, wet);
        out.left[i] = wet[0];
        out.right[i] = wet[1];
    }
    return out;
}

Stereo run (const TapeDelaySettings& s, const std::vector<float>& mono) { return run (s, mono, mono); }

std::vector<float> impulse (int length)
{
    std::vector<float> x (static_cast<size_t> (length), 0.0f);
    x[0] = 1.0f;
    return x;
}

int argmaxAbs (const std::vector<float>& x, int from, int to)
{
    int best = from;
    for (int i = from; i < to; ++i)
        if (std::abs (x[static_cast<size_t> (i)]) > std::abs (x[static_cast<size_t> (best)]))
            best = i;
    return best;
}

double peakAbs (const std::vector<float>& x, int from, int to)
{
    double p = 0.0;
    for (int i = from; i < to; ++i)
        p = std::max (p, static_cast<double> (std::abs (x[static_cast<size_t> (i)])));
    return p;
}

double db (double ratio) { return 20.0 * std::log10 (ratio); }

/** Largest deviation of the instantaneous frequency from its mean, in percent, from zero crossings. */
double pitchDeviationPercent (const std::vector<float>& y, int from)
{
    std::vector<double> crossings;
    for (size_t i = static_cast<size_t> (from) + 1; i < y.size(); ++i)
        if (y[i - 1] < 0.0f && y[i] >= 0.0f)
            crossings.push_back (static_cast<double> (i - 1) + y[i - 1] / (y[i - 1] - y[i]));

    std::vector<double> freq;
    for (size_t i = 1; i < crossings.size(); ++i)
        freq.push_back (fs / (crossings[i] - crossings[i - 1]));

    double mean = 0.0;
    for (double f : freq)
        mean += f;
    mean /= static_cast<double> (freq.size());

    double dev = 0.0;
    for (double f : freq)
        dev = std::max (dev, std::abs (f - mean) / mean);
    return dev * 100.0;
}
} // namespace

TEST_CASE ("TapeDelay: the first echo arrives after exactly the set time")
{
    for (float ms : { 2.0f, 100.0f, 437.5f, 1000.0f })
    {
        const auto out = run (clean (ms), impulse (static_cast<int> (fs * 1.2)));
        const double expected = ms * 0.001 * fs;
        EXPECT_NEAR (argmaxAbs (out.left, 0, static_cast<int> (out.left.size())), expected, 1.0);
        EXPECT_NEAR (peakAbs (out.left, 0, static_cast<int> (expected) - 8), 0.0, 1.0e-3); // nothing before it
    }
}

TEST_CASE ("TapeDelay: each repeat is the feedback amount quieter")
{
    // A 1 kHz burst, 250 ms delay: measure the tone in the middle of the first three echoes.
    const int burst = 4800, delay = 12000;
    auto in = measure::sine (1000.0, fs, delay * 4, 0.5f);
    std::fill (in.begin() + burst, in.end(), 0.0f);

    for (float fb : { 0.25f, 0.5f, 0.8f })
    {
        const auto out = run (clean (250.0f, fb), in);
        const double e1 = measure::amplitudeAt (out.left, delay + 1000, 2048, 1000.0, fs);
        const double e2 = measure::amplitudeAt (out.left, 2 * delay + 1000, 2048, 1000.0, fs);
        const double e3 = measure::amplitudeAt (out.left, 3 * delay + 1000, 2048, 1000.0, fs);
        EXPECT_NEAR (db (e1 / 0.5), 0.0, 0.2);
        EXPECT_NEAR (db (e2 / e1), db (fb), 0.3);
        EXPECT_NEAR (db (e3 / e2), db (fb), 0.3);
    }
}

TEST_CASE ("TapeDelay: low cut and high cut are -3 dB at their frequency")
{
    const auto gainAt = [] (double hz, float lowCut, float highCut)
    {
        auto s = clean (50.0f);
        s.lowCutHz = lowCut;
        s.highCutHz = highCut;
        const auto out = run (s, measure::sine (hz, fs, 48000, 0.25f));
        return db (measure::amplitudeAt (out.left, 24000, 24000, hz, fs) / 0.25);
    };

    EXPECT_NEAR (gainAt (200.0, 200.0f, 20000.0f), -3.01, 0.15);
    EXPECT_NEAR (gainAt (4000.0, 20.0f, 4000.0f), -3.01, 0.15);
    EXPECT_NEAR (gainAt (1000.0, 100.0f, 10000.0f), 0.0, 0.15);
    // 12 dB/octave outside the band.
    EXPECT_NEAR (gainAt (50.0, 200.0f, 20000.0f), -24.1, 0.6);
    const double octaveAbove = gainAt (8000.0, 20.0f, 4000.0f); // a little more than analog: bilinear warping
    EXPECT_TRUE (octaveAbove < -12.0 && octaveAbove > -15.0);
}

TEST_CASE ("TapeDelay: drive 0 is linear, drive adds harmonics but keeps quiet levels")
{
    const auto harmonics = [] (float drive, float amplitude)
    {
        auto s = clean (20.0f);
        s.drive = drive;
        const auto out = run (s, measure::sine (1000.0, fs, 48000, amplitude));
        const double h1 = measure::amplitudeAt (out.left, 24000, 24000, 1000.0, fs);
        const double h2 = measure::amplitudeAt (out.left, 24000, 24000, 2000.0, fs);
        const double h3 = measure::amplitudeAt (out.left, 24000, 24000, 3000.0, fs);
        return std::array<double, 3> { db (h1 / amplitude), db (h2 / h1), db (h3 / h1) };
    };

    const auto linear = harmonics (0.0f, 0.5f);
    EXPECT_TRUE (linear[1] < -100.0 && linear[2] < -100.0);

    const auto driven = harmonics (1.0f, 0.5f);
    std::printf ("    drive 100 %%, -6 dBFS: gain %.2f dB, H2 %.1f dB, H3 %.1f dB\n", driven[0], driven[1], driven[2]);
    EXPECT_TRUE (driven[2] > -30.0); // clearly saturated
    EXPECT_TRUE (driven[1] > -50.0 && driven[1] < driven[2]); // some even harmonic from the bias, less than odd

    const auto quiet = harmonics (1.0f, 0.005f);
    EXPECT_NEAR (quiet[0], 0.0, 0.3);   // quiet material keeps its level
    EXPECT_TRUE (quiet[2] < -50.0);
}

TEST_CASE ("TapeDelay: the ADAA record stage aliases less than a plain tanh")
{
    // 9 kHz at 48 kHz: the 5th harmonic (45 kHz) folds back to 3 kHz, the 7th (63 kHz) to 15 kHz.
    const double f0 = 9000.0;
    const float amp = 0.8f;
    auto s = clean (20.0f);
    s.drive = 1.0f;
    const auto in = measure::sine (f0, fs, 48000, amp);
    const auto out = run (s, in);

    std::vector<float> naive (in.size());
    for (size_t i = 0; i < in.size(); ++i)
        naive[i] = TapeDelay::curve (in[i], 1.0f);

    const auto alias = [&] (const std::vector<float>& y, double hz)
    { return db (measure::amplitudeAt (y, 24000, 24000, hz, fs) / measure::amplitudeAt (y, 24000, 24000, f0, fs)); };

    for (double hz : { 3000.0, 15000.0 })
        std::printf ("    alias at %.0f Hz: ADAA %.1f dB, plain tanh %.1f dB\n", hz, alias (out.left, hz), alias (naive, hz));
    // First-order ADAA helps most where the folded products are far from the fundamental.
    EXPECT_TRUE (alias (out.left, 3000.0) < alias (naive, 3000.0) - 20.0);
    EXPECT_TRUE (alias (out.left, 15000.0) < alias (naive, 15000.0) - 2.0);
    EXPECT_TRUE (alias (out.left, 3000.0) < -40.0);
}

TEST_CASE ("TapeDelay: wow and flutter bend the pitch by the designed amount")
{
    const auto deviation = [] (float wow, float flutter)
    {
        auto s = clean (300.0f);
        s.wow = wow;
        s.flutter = flutter;
        const auto out = run (s, measure::sine (1000.0, fs, static_cast<int> (fs * 6), 0.5f));
        return pitchDeviationPercent (out.left, static_cast<int> (fs));
    };

    const double none = deviation (0.0f, 0.0f), wow = deviation (1.0f, 0.0f), flutter = deviation (0.0f, 1.0f);
    std::printf ("    peak pitch deviation: none %.4f %%, wow %.3f %%, flutter %.3f %%\n", none, wow, flutter);
    EXPECT_TRUE (none < 0.01);
    EXPECT_TRUE (wow > 0.25 && wow < 0.8);
    EXPECT_TRUE (flutter > 0.12 && flutter < 0.45);
}

TEST_CASE ("TapeDelay: changing the time glides like a motor, without a jump")
{
    TapeDelay d;
    d.setSettings (clean (100.0f));
    d.prepare (fs, 4000.0f, 1);

    const auto in = measure::sine (200.0, fs, static_cast<int> (fs * 2), 0.5f);
    float previous = 0.0f, maxStep = 0.0f;
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (i == static_cast<size_t> (fs / 2))
            d.setSettings (clean (300.0f));

        float wet = 0.0f;
        d.processFrame (&in[i], &wet);
        if (i > 6000)
            maxStep = std::max (maxStep, std::abs (wet - previous));
        previous = wet;
    }

    // A 200 Hz sine at 0.5 moves at most 0.013 per sample; a jump cut would step by up to 1.
    EXPECT_TRUE (maxStep < 0.05f);
    EXPECT_NEAR (d.getCurrentDelaySamples(), 0.3 * fs, 1.0);
}

TEST_CASE ("TapeDelay: feedback above 100 % self-oscillates but stays bounded")
{
    for (float drive : { 0.0f, 1.0f })
    {
        TapeDelaySettings s;
        s.delayMs = 180.0f;
        s.feedback = 1.1f;
        s.drive = drive;
        s.wow = 1.0f;
        s.flutter = 1.0f;
        auto in = measure::sine (700.0, fs, static_cast<int> (fs * 20), 1.0f);
        std::fill (in.begin() + 9600, in.end(), 0.0f);

        const auto out = run (s, in);
        bool finite = true;
        for (float y : out.left)
            finite = finite && std::isfinite (y);
        EXPECT_TRUE (finite);
        const double peak = peakAbs (out.left, 0, static_cast<int> (out.left.size()));
        const double tail = peakAbs (out.left, static_cast<int> (fs * 19), static_cast<int> (out.left.size()));
        std::printf ("    drive %.0f: peak %.2f, still ringing after 19 s at %.2f\n", drive * 100.0f, peak, tail);
        EXPECT_TRUE (peak < 2.0);
        EXPECT_TRUE (tail > 0.05);
    }
}

TEST_CASE ("TapeDelay: ping-pong alternates left, right, left")
{
    // A 1 kHz burst in both channels (mono sum = the burst), 100 ms delay, feedback 50 %.
    auto s = clean (100.0f, 0.5f);
    s.pingPong = true;
    auto in = measure::sine (1000.0, fs, static_cast<int> (fs * 0.4), 0.5f);
    std::fill (in.begin() + 2400, in.end(), 0.0f);
    const auto out = run (s, in, in);
    const int d = 4800;

    for (int k = 1; k <= 3; ++k)
    {
        const auto& hot = k % 2 == 1 ? out.left : out.right;
        const auto& cold = k % 2 == 1 ? out.right : out.left;
        const double expected = 0.5 * std::pow (0.5, k - 1);
        EXPECT_NEAR (measure::amplitudeAt (hot, k * d + 300, 1800, 1000.0, fs), expected, 0.03 * expected);
        EXPECT_NEAR (peakAbs (cold, k * d + 300, k * d + 2100), 0.0, 1.0e-3);
    }
}

TEST_CASE ("TapeDelay: with send off nothing new reaches the tape, the echoes go on")
{
    TapeDelay d;
    auto s = clean (100.0f, 0.5f);
    d.setSettings (s);
    d.prepare (fs, 4000.0f, 1);

    const auto in = measure::sine (500.0, fs, static_cast<int> (fs), 0.5f);
    std::vector<float> out (in.size());
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (i == 2400) // a 50 ms throw, then the send closes
        {
            s.send = 0.0f;
            d.setSettings (s);
        }
        d.processFrame (&in[i], &out[i]);
    }

    // First echo of the throw at 100 ms, the repeat at 200 ms, then each repeat halves.
    EXPECT_TRUE (peakAbs (out, 4800, 7200) > 0.45);
    EXPECT_NEAR (peakAbs (out, 9600, 12000), 0.25, 0.03);
    EXPECT_TRUE (peakAbs (out, 8800, 9500) < 0.01); // nothing recorded after the throw
    EXPECT_TRUE (peakAbs (out, 40000, 48000) < 0.01);
}

TEST_CASE ("Ducker: attenuates the echoes by the amount while the input is loud, then recovers")
{
    Ducker duck;
    duck.prepare (fs);

    const auto settle = [&] (float amount, float level, int samples)
    {
        duck.setAmount (amount);
        float g = 1.0f;
        for (int i = 0; i < samples; ++i)
            g = duck.process (level);
        return analog::dsp::gainToDb (g);
    };

    EXPECT_NEAR (settle (1.0f, 0.316f, 48000), -24.0, 0.2);  // -10 dBFS input
    EXPECT_NEAR (settle (0.5f, 0.316f, 48000), -12.0, 0.2);
    EXPECT_NEAR (settle (1.0f, 0.001f, 96000), 0.0, 0.01);   // -60 dBFS input: no ducking

    // Released: still ducked 300 ms after the vocal stops, back to full level within 1.5 s.
    settle (1.0f, 0.316f, 48000);
    EXPECT_TRUE (settle (1.0f, 0.0f, 14400) < -6.0);
    EXPECT_NEAR (settle (1.0f, 0.0f, 57600), 0.0, 0.5);

    // Attack: ducks within 10 ms of a loud onset.
    settle (1.0f, 0.0f, 96000);
    EXPECT_TRUE (settle (1.0f, 0.316f, 480) < -18.0);
}
