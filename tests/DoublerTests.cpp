#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/Doubler.h>

#include <cstdio>
#include <vector>

using analog::dsp::Doubler;
using analog::dsp::DoublerVoice;

namespace
{
constexpr double fs = 48000.0;

struct Stereo
{
    std::vector<float> left, right;
};

Stereo run (Doubler::Settings settings, const std::vector<float>& input, double sampleRate = fs)
{
    Doubler d;
    d.setSettings (settings);
    d.prepare (sampleRate);
    Stereo out { std::vector<float> (input.size()), std::vector<float> (input.size()) };
    for (size_t i = 0; i < input.size(); ++i)
        d.process (input[i], out.left[i], out.right[i]);
    return out;
}

/** Plain settings for measuring one property: no drift, wide, filters out of the way. */
Doubler::Settings clean()
{
    Doubler::Settings s;
    s.drift = 0.0f;
    s.width = 1.0f;
    s.lowCutHz = 10.0f;
    s.highCutHz = 22000.0f;
    return s;
}

/** Noise with most of its energy where a voice has it (one-pole lowpass at about 5 kHz), so the
    level measurements are not about the last octave below Nyquist. */
std::vector<float> noise (int samples, std::uint32_t seed = 12345u)
{
    std::vector<float> out (static_cast<size_t> (samples));
    std::uint32_t state = seed;
    float y = 0.0f;
    for (auto& x : out)
    {
        state = state * 1664525u + 1013904223u;
        const float white = static_cast<float> (state >> 8) / static_cast<float> (1u << 24) * 2.0f - 1.0f;
        y += 0.48f * (white - y);
        x = y;
    }
    return out;
}

double rms (const std::vector<float>& x, size_t from)
{
    double sum = 0.0;
    for (size_t i = from; i < x.size(); ++i)
        sum += static_cast<double> (x[i]) * x[i];
    return std::sqrt (sum / static_cast<double> (x.size() - from));
}

double db (double ratio) { return 20.0 * std::log10 (ratio); }

double correlation (const Stereo& s, size_t from)
{
    double lr = 0.0, ll = 0.0, rr = 0.0;
    for (size_t i = from; i < s.left.size(); ++i)
    {
        lr += static_cast<double> (s.left[i]) * s.right[i];
        ll += static_cast<double> (s.left[i]) * s.left[i];
        rr += static_cast<double> (s.right[i]) * s.right[i];
    }
    return lr / std::sqrt (ll * rr);
}

/** Frequency from upward zero crossings (linearly interpolated) in [from, to). */
double zeroCrossingHz (const std::vector<float>& x, size_t from, size_t to)
{
    double first = -1.0, last = -1.0;
    int count = 0;
    for (size_t i = from + 1; i < to; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = static_cast<double> (i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0.0)
                first = t;
            last = t;
            ++count;
        }
    return count > 1 ? (count - 1) * fs / (last - first) : 0.0;
}

double cents (double ratio) { return 1200.0 * std::log2 (ratio); }

/** Lag (in samples) of the strongest cross-correlation of y against x, searched in [0, maxLag). */
int bestLag (const std::vector<float>& x, const std::vector<float>& y, int maxLag, size_t from, size_t length)
{
    int best = 0;
    double bestValue = -1.0e30;
    for (int lag = 0; lag < maxLag; ++lag)
    {
        double sum = 0.0;
        for (size_t i = from; i < from + length; ++i)
            sum += static_cast<double> (y[i]) * x[i - static_cast<size_t> (lag)];
        if (sum > bestValue)
        {
            bestValue = sum;
            best = lag;
        }
    }
    return best;
}
} // namespace

TEST_CASE ("Doubler: each double is detuned by its cents (left down, right up)")
{
    for (float detune : { 5.0f, 12.0f, 30.0f })
    {
        auto s = clean();
        s.detuneCents = detune;
        const auto in = measure::sine (1000.0, fs, static_cast<int> (fs) * 4, 0.5f);
        const auto out = run (s, in);
        const double left = cents (zeroCrossingHz (out.left, 48000, in.size()) / 1000.0);
        const double right = cents (zeroCrossingHz (out.right, 48000, in.size()) / 1000.0);
        std::printf ("    detune %4.1f cents: left %+6.2f cents, right %+6.2f cents\n", detune, left, right);
        EXPECT_NEAR (left, -detune, 1.0);
        EXPECT_NEAR (right, detune, 1.0);
    }
}

TEST_CASE ("Doubler: without detune and drift a double is the lead, delayed by TIME")
{
    for (float time : { 12.0f, 20.0f, 45.0f })
    {
        auto s = clean();
        s.detuneCents = 0.0f;
        s.timeMs = time;
        const auto in = noise (static_cast<int> (fs));
        const auto out = run (s, in);
        const int lagLeft = bestLag (in, out.left, 4000, 8000, 16000);
        const int lagRight = bestLag (in, out.right, 4000, 8000, 16000);
        std::printf ("    TIME %4.1f ms: left %.2f ms, right %.2f ms\n", time, lagLeft / 48.0, lagRight / 48.0);
        EXPECT_NEAR (lagLeft / 48.0, time * Doubler::specs[0].timeFactor, 0.05);
        EXPECT_NEAR (lagRight / 48.0, time * Doubler::specs[1].timeFactor, 0.05);
    }
}

TEST_CASE ("Doubler: a detuned double stays near TIME on average (its heads sweep around it)")
{
    // Clicks every 100 ms; each one comes out of the double where its head reads at that moment.
    // The heads move through the window at the detune rate, so averaged over the sweeps the lag
    // is TIME, never further from it than the window.
    for (float detune : { 6.0f, 25.0f })
    {
        auto s = clean();
        s.detuneCents = detune;
        s.timeMs = 30.0f;
        const int period = 4800;
        std::vector<float> in (static_cast<size_t> (fs) * 12, 0.0f);
        for (size_t i = 2400; i < in.size(); i += period)
            in[i] = 1.0f;
        const auto out = run (s, in);
        double sum = 0.0;
        int n = 0;
        double minLag = 1.0e9, maxLag = 0.0;
        for (size_t click = 2400; click + period <= in.size(); click += period)
        {
            size_t at = click;
            for (size_t i = click; i < click + 4000; ++i)
                if (std::abs (out.left[i]) > std::abs (out.left[at]))
                    at = i;
            const double lag = static_cast<double> (at - click) / 48.0;
            sum += lag;
            minLag = std::min (minLag, lag);
            maxLag = std::max (maxLag, lag);
            ++n;
        }
        const double average = sum / n;
        std::printf ("    %4.1f cents: lag %.1f .. %.1f ms, average %.1f ms\n", detune, minLag, maxLag, average);
        EXPECT_NEAR (average, 30.0, 2.0);
        EXPECT_TRUE (minLag > 30.0 - DoublerVoice::windowMs * DoublerVoice::centrePhase - 0.1);
        EXPECT_TRUE (maxLag < 30.0 + DoublerVoice::windowMs * (1.0 - DoublerVoice::centrePhase) + 0.1);
    }
}

TEST_CASE ("Doubler: the doubles carry the lead's level (2 and 4 voices, any width)")
{
    const auto in = noise (static_cast<int> (fs) * 2);
    const double inRms = rms (in, 0);
    for (int voices : { 2, 4 })
        for (float width : { 0.0f, 0.5f, 1.0f })
            for (float drift : { 0.0f, 1.0f })
            {
                auto s = clean();
                s.voices = voices;
                s.width = width;
                s.drift = drift;
                const auto out = run (s, in);
                const double l = db (rms (out.left, 9600) / inRms), r = db (rms (out.right, 9600) / inRms);
                if (drift == 0.0f)
                    std::printf ("    %d voices, width %.1f: left %+.2f dB, right %+.2f dB\n", voices, width, l, r);
                EXPECT_NEAR (l, 0.0, 1.0);
                EXPECT_NEAR (r, 0.0, 1.0);
            }
}

TEST_CASE ("Doubler: width 0 puts every double in the centre, width 1 spreads them")
{
    const auto in = noise (static_cast<int> (fs));
    for (int voices : { 2, 4 })
    {
        auto s = clean();
        s.voices = voices;
        s.drift = 0.7f;
        s.width = 0.0f;
        const auto mono = run (s, in);
        float maxDiff = 0.0f;
        for (size_t i = 0; i < in.size(); ++i)
            maxDiff = std::max (maxDiff, std::abs (mono.left[i] - mono.right[i]));
        EXPECT_TRUE (maxDiff < 1.0e-6f);

        s.width = 1.0f;
        const auto wide = run (s, in);
        const double c = correlation (wide, 9600);
        std::printf ("    %d voices: correlation at full width %.2f\n", voices, c);
        EXPECT_TRUE (c < 0.5);
        EXPECT_TRUE (c > -0.2); // not out of phase: the doubles hold up in mono
    }
}

TEST_CASE ("Doubler: the doubles survive a mono sum (no cancellation)")
{
    const auto in = noise (static_cast<int> (fs) * 2);
    for (int voices : { 2, 4 })
        for (float detune : { 0.0f, 12.0f, 40.0f })
        {
            auto s = clean();
            s.voices = voices;
            s.detuneCents = detune;
            s.drift = 0.5f;
            const auto out = run (s, in);
            std::vector<float> sum (in.size());
            for (size_t i = 0; i < in.size(); ++i)
                sum[i] = 0.5f * (out.left[i] + out.right[i]);
            const double stereo = std::sqrt (0.5 * (rms (out.left, 9600) * rms (out.left, 9600) + rms (out.right, 9600) * rms (out.right, 9600)));
            const double loss = db (rms (sum, 9600) / stereo);
            std::printf ("    %d voices, %4.1f cents: mono sum %+.2f dB\n", voices, detune, loss);
            EXPECT_TRUE (loss > -4.5); // uncorrelated doubles lose 3 dB in mono, no more
        }
}

TEST_CASE ("Doubler: low cut and high cut shape only the doubles, as 12 dB/oct filters")
{
    auto s = clean();
    s.detuneCents = 0.0f;
    s.lowCutHz = 300.0f;
    s.highCutHz = 4000.0f;
    Doubler reference;
    reference.setSettings (s);
    reference.prepare (fs);

    for (double hz : { 60.0, 300.0, 1000.0, 4000.0, 12000.0 })
    {
        const auto in = measure::sine (hz, fs, static_cast<int> (fs), 0.5f);
        const auto out = run (s, in);
        const double measured = db (measure::amplitudeAt (out.left, 24000, 24000, hz, fs) / 0.5);
        const double expected = db (reference.getLowCut().magnitudeAt (hz) * reference.getHighCut().magnitudeAt (hz));
        std::printf ("    %6.0f Hz: %+6.2f dB (filters %+6.2f dB)\n", hz, measured, expected);
        EXPECT_NEAR (measured, expected, 0.2);
    }
    EXPECT_NEAR (db (reference.getLowCut().magnitudeAt (300.0)), -3.0, 0.1);
    EXPECT_TRUE (db (reference.getLowCut().magnitudeAt (60.0)) < -26.0);
}

TEST_CASE ("Doubler: drift moves pitch and timing slowly, within a few cents")
{
    const auto in = measure::sine (1000.0, fs, static_cast<int> (fs) * 6, 0.5f);
    for (float drift : { 0.0f, 1.0f })
    {
        auto s = clean();
        s.detuneCents = 0.0f;
        s.drift = drift;
        const auto out = run (s, in);
        double lo = 1.0e9, hi = -1.0e9;
        for (size_t from = 9600; from + 2400 <= in.size(); from += 2400) // 50 ms windows
        {
            const double c = cents (zeroCrossingHz (out.left, from, from + 2400) / 1000.0);
            lo = std::min (lo, c);
            hi = std::max (hi, c);
        }
        std::printf ("    drift %.0f %%: pitch %+.2f .. %+.2f cents\n", drift * 100.0f, lo, hi);
        if (drift == 0.0f)
            EXPECT_TRUE (hi - lo < 0.3);
        else
        {
            EXPECT_TRUE (hi - lo > 2.0);     // audible movement
            EXPECT_TRUE (std::max (-lo, hi) < 12.0); // but no chorus wobble
        }
    }
}

TEST_CASE ("Doubler: changing TIME, detune and the voice count glides, it does not click")
{
    auto s = clean();
    s.drift = 0.5f;
    Doubler d;
    d.setSettings (s);
    d.prepare (fs);
    const auto in = measure::sine (200.0, fs, static_cast<int> (fs) * 2, 0.5f);
    // A click is a corner in the waveform: look at the second difference.
    float l1 = 0.0f, l2 = 0.0f, maxBefore = 0.0f, maxAfter = 0.0f;
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (i == 48000)
        {
            s.timeMs = 55.0f;
            s.voices = 4;
            s.detuneCents = 40.0f;
            d.setSettings (s);
        }
        float l = 0.0f, r = 0.0f;
        d.process (in[i], l, r);
        const float corner = std::abs (l - 2.0f * l1 + l2);
        l2 = l1;
        l1 = l;
        if (i > 9600)
            (i < 48000 ? maxBefore : maxAfter) = std::max (i < 48000 ? maxBefore : maxAfter, corner);
    }
    std::printf ("    largest second difference: before %.5f, after the change %.5f\n", maxBefore, maxAfter);
    EXPECT_TRUE (maxAfter < 3.0f * maxBefore);
}

TEST_CASE ("Doubler: silence in, silence out; any rate up to 192 kHz stays finite")
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Doubler::Settings s; // default low cut: a 10 Hz high-pass would ring longer than the delays
        s.voices = 4;
        s.timeMs = Doubler::maxTimeMs;
        s.detuneCents = Doubler::maxDetuneCents;
        s.drift = 1.0f;
        auto in = noise (static_cast<int> (rate) / 2);
        in.resize (in.size() * 2, 0.0f); // then silence
        const auto out = run (s, in, rate);
        bool finite = true;
        for (size_t i = 0; i < in.size(); ++i)
            finite = finite && std::isfinite (out.left[i]) && std::isfinite (out.right[i]);
        EXPECT_TRUE (finite);
        // 150 ms after the input stops, the doubles have left the delay line.
        const size_t quiet = in.size() / 2 + static_cast<size_t> (0.15 * rate);
        float tail = 0.0f;
        for (size_t i = quiet; i < in.size(); ++i)
            tail = std::max (tail, std::max (std::abs (out.left[i]), std::abs (out.right[i])));
        std::printf ("    %6.0f Hz: tail %.2g\n", rate, tail);
        EXPECT_TRUE (tail < 1.0e-4f);
    }
}
