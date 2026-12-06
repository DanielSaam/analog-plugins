// Measured tests for the mastering blocks: true-peak detection and limiting,
// loudness (EBU Tech 3341 cases), correlation, passive EQ, tape stage, stereo tools.

#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/LoudnessMeter.h>
#include <analog/dsp/PassiveEq.h>
#include <analog/dsp/StereoTools.h>
#include <analog/dsp/TapeStage.h>
#include <analog/dsp/TruePeak.h>

#include <cstdio>
#include <random>

using namespace analog::dsp;

namespace
{
double toDb (double g) { return 20.0 * std::log10 (std::max (g, 1.0e-20)); }

/** Reference true peak: 32x band-limited reconstruction with a long windowed sinc
    (independent of the 8x detector under test). */
double referenceTruePeak (const std::vector<float>& x, int from, int to)
{
    constexpr int over = 32, halfLength = 64;
    double peak = 0.0;
    for (int n = std::max (from, halfLength); n < std::min (to, static_cast<int> (x.size()) - halfLength); ++n)
    {
        for (int p = 0; p < over; ++p)
        {
            const double t = static_cast<double> (p) / over;
            double acc = 0.0;
            for (int k = -halfLength + 1; k <= halfLength; ++k)
            {
                const double d = k - t;
                const double sinc = std::abs (d) < 1.0e-12 ? 1.0 : std::sin (pi * d) / (pi * d);
                const double r = d / (halfLength + 1);
                const double window = 0.5 + 0.5 * std::cos (pi * r); // Hann
                acc += x[static_cast<size_t> (n + k)] * sinc * window;
            }
            peak = std::max (peak, std::abs (acc));
        }
    }
    return peak;
}

struct Stereo
{
    std::vector<float> l, r;
};

Stereo stereoSine (double freq, double fs, double seconds, double dbfs)
{
    const auto n = static_cast<int> (seconds * fs);
    auto s = measure::sine (freq, fs, n, static_cast<float> (std::pow (10.0, dbfs / 20.0)));
    return { s, s };
}

float integratedOf (const std::vector<Stereo>& parts, double fs, LoudnessMeter& meter)
{
    for (const auto& part : parts)
        for (size_t i = 0; i < part.l.size(); ++i)
        {
            const float frame[] { part.l[i], part.r[i] };
            meter.processFrame (frame, 2);
        }
    (void) fs;
    return meter.getIntegratedLufs();
}
} // namespace

// ---------------------------------------------------------------- true peak

TEST_CASE ("TruePeak: a quarter-rate sine between the samples reads its real peak")
{
    // fs/4 with 45 degree phase: every sample sits at 0.707 of the peak.
    constexpr double fs = 48000.0;
    TruePeakDetector d;
    float reading = 0.0f;
    for (int i = 0; i < 2000; ++i)
    {
        const float x = static_cast<float> (std::sin (2.0 * pi * 0.25 * i + pi / 4.0));
        const float frame[] { x };
        const float r = d.processFrame (frame, 1);
        if (i > 100) // past the switch-on transient
            reading = std::max (reading, r);
    }
    (void) fs;
    EXPECT_NEAR (toDb (reading), 0.0, 0.05);
}

TEST_CASE ("TruePeak: reading error stays within 0.15 dB up to 20 kHz at 44.1 kHz")
{
    constexpr double fs = 44100.0;
    double worst = 0.0;
    for (double f : { 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 18000.0, 20000.0 })
        for (double phase : { 0.0, 0.3, 0.77, 1.3 })
        {
            TruePeakDetector d;
            float reading = 0.0f;
            for (int i = 0; i < 8000; ++i)
            {
                const float x = 0.5f * static_cast<float> (std::sin (2.0 * pi * f * i / fs + phase));
                const float frame[] { x };
                const float r = d.processFrame (frame, 1);
                if (i > 100)
                    reading = std::max (reading, r);
            }
            const double err = toDb (reading / 0.5);
            worst = std::max (worst, std::abs (err));
            EXPECT_TRUE (err < 0.05 && err > -0.15);
        }
    std::printf ("    worst true-peak reading error %.3f dB\n", worst);
}

namespace
{
/** Runs a stereo signal through a limiter and returns (output, latency). */
Stereo limit (const Stereo& in, double fs, TruePeakLimiter::Settings settings)
{
    TruePeakLimiter lim;
    lim.prepare (fs);
    lim.setSettings (settings);
    Stereo out = in;
    for (size_t i = 0; i < in.l.size(); ++i)
    {
        float frame[] { in.l[i], in.r[i] };
        lim.processFrame (frame, 2);
        out.l[i] = frame[0];
        out.r[i] = frame[1];
    }
    return out;
}
} // namespace

TEST_CASE ("TruePeakLimiter: output true peak stays at the ceiling (32x reference)")
{
    constexpr double fs = 44100.0;
    std::mt19937 rng (7);
    std::normal_distribution<float> noise (0.0f, 1.0f);

    std::vector<std::pair<const char*, Stereo>> signals;
    signals.push_back ({ "11 kHz sine +9 dB over", stereoSine (11025.0 * 0.999, fs, 0.5, 8.0) });
    signals.push_back ({ "17 kHz sine +6 dB over", stereoSine (17000.0, fs, 0.5, 5.0) });
    signals.push_back ({ "100 Hz sine +12 dB over", stereoSine (100.0, fs, 0.5, 11.0) });

    // Drum-like bursts of loud noise over a quieter bed, band-limited to 19.5 kHz
    // like a real 44.1 kHz master (8th-order low-pass).
    Stereo bursts { std::vector<float> (static_cast<size_t> (fs)), std::vector<float> (static_cast<size_t> (fs)) };
    std::array<Svf, 4> lowPass;
    const float qs[] { 0.51f, 0.60f, 0.90f, 2.56f };
    for (size_t k = 0; k < lowPass.size(); ++k)
    {
        lowPass[k].prepare (fs);
        lowPass[k].setParameters (Svf::Type::lowPass, 19500.0f, qs[k]);
    }
    for (size_t i = 0; i < bursts.l.size(); ++i)
    {
        const float env = (i % 5000) < 300 ? 2.5f : 0.15f;
        float l = env * noise (rng), r = env * noise (rng);
        for (auto& f : lowPass)
        {
            l = f.processSample (0, l);
            r = f.processSample (1, r);
        }
        bursts.l[i] = l;
        bursts.r[i] = r;
    }
    signals.push_back ({ "noise bursts", bursts });

    // Square wave: lots of inter-sample overshoot after band limiting.
    Stereo square { std::vector<float> (static_cast<size_t> (fs / 2)), std::vector<float> (static_cast<size_t> (fs / 2)) };
    for (size_t i = 0; i < square.l.size(); ++i)
        square.l[i] = square.r[i] = (i / 37) % 2 == 0 ? 1.5f : -1.5f;
    signals.push_back ({ "square wave", square });

    for (const auto& [name, signal] : signals)
        for (float ceiling : { -1.0f, -0.1f })
        {
            const auto out = limit (signal, fs, { ceiling, 50.0f, true });
            const int from = static_cast<int> (fs * 0.05);
            const double tp = toDb (std::max (referenceTruePeak (out.l, from, static_cast<int> (out.l.size())),
                                              referenceTruePeak (out.r, from, static_cast<int> (out.r.size()))));
            std::printf ("    %-24s ceiling %.1f dBTP -> %.2f dBTP\n", name, ceiling, tp);
            EXPECT_TRUE (tp <= ceiling + 0.05);
            EXPECT_TRUE (tp > ceiling - 0.6); // it limits to the ceiling, not far below
        }
}

TEST_CASE ("TruePeakLimiter: signals below the ceiling pass unchanged, only delayed")
{
    constexpr double fs = 48000.0;
    TruePeakLimiter lim;
    lim.prepare (fs);
    lim.setSettings ({ -1.0f, 100.0f, true });
    const int latency = lim.getLatencySamples();
    EXPECT_NEAR (latency, std::lround (TruePeakLimiter::lookaheadMs * 0.001 * fs) + TruePeakDetector::latency, 0.0);

    const auto in = measure::sine (997.0, fs, 20000, 0.5f);
    double worst = 0.0;
    for (size_t i = 0; i < in.size(); ++i)
    {
        float frame[] { in[i], -in[i] };
        lim.processFrame (frame, 2);
        if (i >= static_cast<size_t> (latency))
            worst = std::max (worst, static_cast<double> (std::abs (frame[0] - in[i - static_cast<size_t> (latency)])));
    }
    EXPECT_TRUE (worst == 0.0);
}

TEST_CASE ("TruePeakLimiter: gain recovers with the release time")
{
    constexpr double fs = 48000.0;
    for (float releaseMs : { 20.0f, 200.0f })
    {
        TruePeakLimiter lim;
        lim.prepare (fs);
        lim.setSettings ({ -6.0f, releaseMs, true });
        // A loud stretch (12 dB over the ceiling's sample level) then a quiet tone.
        float grEnd = 0.0f, grAfter = 0.0f;
        const int quietStart = 24000;
        const int probe = quietStart + lim.getLatencySamples() + static_cast<int> (releaseMs * 0.001 * fs);
        for (int i = 0; i < probe + 1; ++i)
        {
            const float a = i < quietStart ? 1.0f : 0.01f;
            float frame[] { a * static_cast<float> (std::sin (2.0 * pi * 100.0 * i / fs)) };
            const float gr = lim.processFrame (frame, 1);
            if (i == quietStart + 2 * lim.getLatencySamples())
                grEnd = gr;
            if (i == probe)
                grAfter = gr;
        }
        // One-pole release in the gain domain: 63 % of the way back after releaseMs.
        const double gEnd = std::pow (10.0, -grEnd / 20.0), gAfter = std::pow (10.0, -grAfter / 20.0);
        std::printf ("    release %.0f ms: GR %.2f dB -> %.2f dB\n", releaseMs, grEnd, grAfter);
        EXPECT_NEAR ((gAfter - gEnd) / (1.0 - gEnd), 0.63, 0.06);
    }
}

TEST_CASE ("TruePeakLimiter: disabled passes everything (delayed) without gain change")
{
    constexpr double fs = 48000.0;
    TruePeakLimiter lim;
    lim.prepare (fs);
    lim.setSettings ({ -6.0f, 100.0f, false });
    float maxGr = 0.0f;
    for (int i = 0; i < 10000; ++i)
    {
        float frame[] { 1.0f, -1.0f };
        maxGr = std::max (maxGr, lim.processFrame (frame, 2));
    }
    EXPECT_NEAR (maxGr, 0.0, 0.0);
}

// ---------------------------------------------------------------- loudness

TEST_CASE ("Loudness: EBU 3341 cases 1 and 2 (steady 1 kHz, M / S / I)")
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double level : { -23.0, -33.0 })
        {
            LoudnessMeter m;
            m.prepare (fs);
            const float integrated = integratedOf ({ stereoSine (1000.0, fs, 20.0, level) }, fs, m);
            EXPECT_NEAR (integrated, level, 0.1);
            EXPECT_NEAR (m.getMomentaryLufs(), level, 0.1);
            EXPECT_NEAR (m.getShortTermLufs(), level, 0.1);
        }
}

TEST_CASE ("Loudness: EBU 3341 cases 3, 4 and 5 (gating)")
{
    constexpr double fs = 48000.0;
    const auto tone = [] (double seconds, double level) { return stereoSine (1000.0, fs, seconds, level); };
    {
        LoudnessMeter m;
        m.prepare (fs);
        EXPECT_NEAR (integratedOf ({ tone (10, -36), tone (60, -23), tone (10, -36) }, fs, m), -23.0, 0.1);
    }
    {
        LoudnessMeter m;
        m.prepare (fs);
        EXPECT_NEAR (integratedOf ({ tone (10, -72), tone (10, -36), tone (60, -23), tone (10, -36), tone (10, -72) }, fs, m), -23.0, 0.1);
    }
    {
        LoudnessMeter m;
        m.prepare (fs);
        EXPECT_NEAR (integratedOf ({ tone (20, -26), tone (20.1, -20), tone (20, -26) }, fs, m), -23.0, 0.1);
    }
}

TEST_CASE ("Loudness: K-weighting at 100 Hz and 10 kHz")
{
    // Gain of the BS.1770 K-weighting relative to 1 kHz, from the published 48 kHz coefficients.
    constexpr double fs = 48000.0;
    const auto shortTermOf = [] (double freq)
    {
        LoudnessMeter m;
        m.prepare (fs);
        integratedOf ({ stereoSine (freq, fs, 4.0, -20.0) }, fs, m);
        return m.getShortTermLufs();
    };
    const float ref = shortTermOf (1000.0);
    EXPECT_NEAR (shortTermOf (100.0) - ref, -1.831, 0.05);
    EXPECT_NEAR (shortTermOf (10000.0) - ref, 3.344, 0.05);
}

TEST_CASE ("Loudness: reset of the integrated measurement")
{
    constexpr double fs = 48000.0;
    LoudnessMeter m;
    m.prepare (fs);
    integratedOf ({ stereoSine (1000.0, fs, 5.0, -10.0) }, fs, m);
    m.resetIntegrated();
    EXPECT_NEAR (m.getIntegratedLufs(), LoudnessMeter::silenceLufs, 0.0);
    EXPECT_NEAR (integratedOf ({ stereoSine (1000.0, fs, 5.0, -30.0) }, fs, m), -30.0, 0.1);
}

TEST_CASE ("Correlation: mono +1, inverted -1, unrelated noise about 0")
{
    constexpr double fs = 48000.0;
    std::mt19937 rng (3);
    std::normal_distribution<float> n (0.0f, 0.3f);
    for (const auto& [kind, expected, tolerance] : { std::tuple { 0, 1.0, 1e-4 }, std::tuple { 1, -1.0, 1e-4 }, std::tuple { 2, 0.0, 0.1 } })
    {
        CorrelationMeter c;
        c.prepare (fs);
        for (int i = 0; i < 96000; ++i)
        {
            const float a = n (rng);
            const float b = kind == 0 ? a : kind == 1 ? -a : n (rng);
            c.process (a, b);
        }
        EXPECT_NEAR (c.getCorrelation(), expected, tolerance);
    }
}

// ---------------------------------------------------------------- passive EQ

namespace
{
double measuredGainDb (PassiveEq& eq, double freq, double fs, int channel = 0, bool stereoInput = false, float sideSign = 1.0f)
{
    eq.reset();
    const int n = static_cast<int> (fs * 0.5) + static_cast<int> (8.0 * fs / freq);
    const auto in = measure::sine (freq, fs, n, 0.1f);
    std::vector<float> out (in.size());
    for (size_t i = 0; i < in.size(); ++i)
    {
        float frame[] { in[i], stereoInput ? sideSign * in[i] : 0.0f };
        eq.processFrame (frame, stereoInput ? 2 : 1);
        out[i] = frame[channel];
    }
    const int len = static_cast<int> (std::max (4096.0, 6.0 * fs / freq));
    return toDb (measure::amplitudeAt (out, n - len, len, freq, fs) / 0.1);
}

PassiveEq makeEq (double fs, PassiveEq::Settings s)
{
    PassiveEq eq;
    eq.setSettings (s);
    eq.prepare (fs);
    return eq;
}
} // namespace

TEST_CASE ("PassiveEq: all controls at 0 are bit-transparent")
{
    auto eq = makeEq (48000.0, {});
    const auto in = measure::sine (440.0, 48000.0, 4096, 0.7f);
    for (float x : in)
    {
        float frame[] { x, -x };
        eq.processFrame (frame, 2);
        EXPECT_TRUE (frame[0] == x && frame[1] == -x);
    }
}

TEST_CASE ("PassiveEq: low boost and atten together give the bass lift with the low-mid dip")
{
    constexpr double fs = 48000.0;
    PassiveEq::Settings s;
    s.lowFrequency = 60.0f;
    s.lowBoost = 10.0f;
    s.lowAtten = 10.0f;
    auto eq = makeEq (fs, s);
    const double at30 = measuredGainDb (eq, 30.0, fs), at120 = measuredGainDb (eq, 120.0, fs), at1k = measuredGainDb (eq, 1000.0, fs);
    std::printf ("    boost+atten 10 @ 60 Hz: 30 Hz %+.1f dB, 120 Hz %+.1f dB, 1 kHz %+.2f dB\n", at30, at120, at1k);
    EXPECT_NEAR (at30, 3.2, 0.5);
    EXPECT_NEAR (at120, -4.7, 0.5);
    EXPECT_NEAR (at1k, 0.0, 0.3);
    EXPECT_NEAR (at120, toDb (eq.magnitudeAt (120.0)), 0.05); // the drawn curve matches the audio

    s.lowAtten = 0.0f;
    auto boostOnly = makeEq (fs, s);
    EXPECT_NEAR (measuredGainDb (boostOnly, 20.0, fs), 10.0, 0.6);
    EXPECT_NEAR (measuredGainDb (boostOnly, 2000.0, fs), 0.0, 0.1);
}

TEST_CASE ("PassiveEq: high boost peaks at its frequency, atten shelf cuts the top")
{
    constexpr double fs = 48000.0;
    for (float f : { 5000.0f, 10000.0f, 16000.0f })
    {
        PassiveEq::Settings s;
        s.highFrequency = f;
        s.highBoost = 6.0f;
        auto eq = makeEq (fs, s);
        EXPECT_NEAR (measuredGainDb (eq, f, fs), 6.0, 0.15);
        EXPECT_NEAR (measuredGainDb (eq, 200.0, fs), 0.0, 0.1);
    }
    PassiveEq::Settings s;
    s.highAttenFrequency = 10000.0f;
    s.highAtten = 8.0f;
    auto eq = makeEq (fs, s);
    EXPECT_TRUE (measuredGainDb (eq, 20000.0, fs) < -6.0);
    EXPECT_NEAR (measuredGainDb (eq, 1000.0, fs), 0.0, 0.3);
}

TEST_CASE ("PassiveEq: M/S mode only touches the mid or the side")
{
    constexpr double fs = 48000.0;
    PassiveEq::Settings s;
    s.highBoost = 8.0f;
    s.highFrequency = 5000.0f;

    s.mode = PassiveEq::Mode::mid;
    auto midEq = makeEq (fs, s);
    EXPECT_NEAR (measuredGainDb (midEq, 5000.0, fs, 0, true, -1.0f), 0.0, 0.01); // pure side: untouched
    EXPECT_NEAR (measuredGainDb (midEq, 5000.0, fs, 0, true, 1.0f), 8.0, 0.15);  // pure mid: boosted

    s.mode = PassiveEq::Mode::side;
    auto sideEq = makeEq (fs, s);
    EXPECT_NEAR (measuredGainDb (sideEq, 5000.0, fs, 0, true, 1.0f), 0.0, 0.01);
    EXPECT_NEAR (measuredGainDb (sideEq, 5000.0, fs, 1, true, -1.0f), 8.0, 0.15);
}

// ---------------------------------------------------------------- tape

namespace
{
std::vector<float> tape (float drive, double freq, float amplitude, double fs)
{
    TapeStage t;
    t.setDrive (drive);
    t.prepare (fs);
    auto signal = measure::sine (freq, fs, static_cast<int> (fs / 2), amplitude);
    for (auto& x : signal)
        t.processFrame (&x, 1);
    return signal;
}

double harmonicDb (const std::vector<float>& y, double f0, int harmonic, double fs)
{
    const int len = static_cast<int> (y.size() / 2);
    return toDb (measure::amplitudeAt (y, len, len, f0 * harmonic, fs) / measure::amplitudeAt (y, len, len, f0, fs));
}
} // namespace

TEST_CASE ("TapeStage: drive 0 is bit-transparent")
{
    const auto in = measure::sine (440.0, 192000.0, 8192, 0.9f);
    const auto out = tape (0.0f, 440.0, 0.9f, 192000.0);
    bool same = true;
    for (size_t i = 0; i < in.size(); ++i)
        same = same && in[i] == out[i];
    EXPECT_TRUE (same);
}

TEST_CASE ("TapeStage: harmonics grow with drive, 2nd and 3rd present")
{
    constexpr double fs = 192000.0; // runs 4x oversampled in the plugin
    double lastH3 = -200.0;
    for (float drive : { 0.25f, 0.5f, 1.0f })
    {
        const auto y = tape (drive, 200.0, 0.5f, fs);
        const double h2 = harmonicDb (y, 200.0, 2, fs), h3 = harmonicDb (y, 200.0, 3, fs);
        std::printf ("    drive %.2f, -6 dBFS 200 Hz: H2 %.1f dB, H3 %.1f dB\n", drive, h2, h3);
        EXPECT_TRUE (h3 > lastH3);
        EXPECT_TRUE (h2 > -70.0);
        lastH3 = h3;
    }
    EXPECT_TRUE (lastH3 < -15.0); // colour, not fuzz, at full drive and -6 dBFS
}

TEST_CASE ("TapeStage: highs saturate earlier than lows (emphasis)")
{
    // Gain compression of the fundamental at a hot level, against the small-signal gain:
    // the emphasis drives the highs harder into the curve.
    constexpr double fs = 192000.0;
    const auto compressionDb = [] (double freq)
    {
        const auto loud = tape (1.0f, freq, 0.7f, fs);
        const auto quiet = tape (1.0f, freq, 0.001f, fs);
        const int len = static_cast<int> (loud.size() / 2);
        return toDb (measure::amplitudeAt (loud, len, len, freq, fs) / 0.7) - toDb (measure::amplitudeAt (quiet, len, len, freq, fs) / 0.001);
    };
    const double low = compressionDb (300.0), high = compressionDb (8000.0);
    std::printf ("    compression at -3 dBFS, full drive: 300 Hz %.2f dB, 8 kHz %.2f dB\n", low, high);
    EXPECT_TRUE (high < low - 0.5);
}

TEST_CASE ("TapeStage: small-signal response is a gentle head bump and top-end loss")
{
    constexpr double fs = 192000.0;
    for (const auto& [freq, expected, tolerance] :
         { std::tuple { 80.0, static_cast<double> (TapeStage::maxBumpDb), 0.15 }, std::tuple { 1000.0, 0.0, 0.15 }, std::tuple { 20000.0, -0.6, 0.4 } })
    {
        const auto y = tape (1.0f, freq, 0.001f, fs);
        const int len = static_cast<int> (y.size() / 2);
        EXPECT_NEAR (toDb (measure::amplitudeAt (y, len, len, freq, fs) / 0.001), expected, tolerance);
    }
}

// ---------------------------------------------------------------- stereo

TEST_CASE ("StereoTools: width 1 without mono bass is bit-transparent; width 0 is mono")
{
    StereoTools st;
    st.prepare (48000.0);
    st.setSettings ({ 1.0f, 0.0f });
    float l = 0.3f, r = -0.7f;
    st.process (l, r);
    EXPECT_TRUE (l == 0.3f && r == -0.7f);

    StereoTools mono;
    mono.setSettings ({ 0.0f, 0.0f });
    mono.prepare (48000.0);
    l = 0.3f;
    r = -0.7f;
    mono.process (l, r);
    EXPECT_NEAR (l, -0.2, 1e-6);
    EXPECT_NEAR (r, -0.2, 1e-6);
}

TEST_CASE ("StereoTools: mono bass removes the side below the frequency, mid untouched")
{
    constexpr double fs = 48000.0;
    const auto sideGainDb = [] (double freq, float sign)
    {
        StereoTools st;
        st.setSettings ({ 1.0f, 120.0f });
        st.prepare (fs);
        const int n = static_cast<int> (fs);
        const auto s = measure::sine (freq, fs, n, 0.5f);
        std::vector<float> outL (s.size());
        bool midExact = true;
        for (size_t i = 0; i < s.size(); ++i)
        {
            float l = s[i], r = sign * s[i];
            st.process (l, r);
            outL[i] = l;
            if (sign > 0.0f)
                midExact = midExact && std::abs (l - s[i]) < 1.0e-7f && std::abs (r - s[i]) < 1.0e-7f;
        }
        if (sign > 0.0f)
            return midExact ? 0.0 : 99.0;
        return toDb (measure::amplitudeAt (outL, n / 2, n / 2, freq, fs) / 0.5);
    };
    EXPECT_TRUE (sideGainDb (30.0, -1.0f) < -24.0);
    EXPECT_NEAR (sideGainDb (120.0, -1.0f), -6.0, 0.2); // Linkwitz-Riley: -6 dB at the crossover
    EXPECT_NEAR (sideGainDb (1000.0, -1.0f), 0.0, 0.05);
    EXPECT_NEAR (sideGainDb (40.0, 1.0f), 0.0, 0.0); // pure mid passes untouched
}
