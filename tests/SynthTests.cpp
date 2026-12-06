#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/Synth.h>

#include <cstdio>
#include <vector>

using namespace analog::dsp;

namespace
{
constexpr double fs = 96000.0; // the plugin runs the engine at 2x

/** Plain settings for measuring one property: no drift, filter open, no velocity, instant envelopes. */
SynthSettings clean()
{
    SynthSettings s;
    s.drift = 0.0f;
    s.cutoffHz = 20000.0f;
    s.resonance = 0.0f;
    s.drive = 0.0f;
    s.keyTrack = 0.0f;
    s.envAmount = 0.0f;
    s.velocityToAmp = 0.0f;
    s.velocityToFilter = 0.0f;
    s.ampAttackMs = 0.5f;
    s.ampSustain = 1.0f;
    s.ampReleaseMs = 5.0f;
    return s;
}

std::vector<float> render (SynthEngine& e, int samples)
{
    std::vector<float> out (static_cast<size_t> (samples));
    for (auto& x : out)
        x = e.renderSample();
    return out;
}

double rms (const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i)
        sum += static_cast<double> (x[i]) * x[i];
    return std::sqrt (sum / static_cast<double> (to - from));
}

/** Frequency from rising zero crossings (linear interpolation) over [from, to). */
double frequencyOf (const std::vector<float>& x, size_t from, size_t to)
{
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (size_t i = from + 1; i < to; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = static_cast<double> (i - 1) + x[i - 1] / static_cast<double> (x[i - 1] - x[i]);
            if (first < 0.0)
                first = t;
            last = t;
            ++crossings;
        }
    return crossings > 1 ? (crossings - 1) * fs / (last - first) : 0.0;
}

double cents (double f, double reference) { return 1200.0 * std::log2 (f / reference); }

/** THD of a filtered sine through a ladder at a given drive, harmonics 2..9. */
double ladderThd (float drive, float amplitude)
{
    LadderFilter f;
    f.prepare (fs);
    const double f0 = 375.0;
    const auto x = measure::sine (f0, fs, 96000, amplitude);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i)
        y[i] = f.process (x[i], 20000.0f, 0.0f, dbToGain (24.0f * drive));
    const double fundamental = measure::amplitudeAt (y, 48000, 38400, f0, fs);
    double h = 0.0;
    for (int n = 2; n <= 9; ++n)
    {
        const double a = measure::amplitudeAt (y, 48000, 38400, f0 * n, fs);
        h += a * a;
    }
    return std::sqrt (h) / fundamental;
}
} // namespace

TEST_CASE ("Synth: oscillators play the note in tune (A4 = 440 Hz, every wave)")
{
    for (auto wave : { SynthOscillator::Wave::saw, SynthOscillator::Wave::square, SynthOscillator::Wave::triangle, SynthOscillator::Wave::sine })
    {
        auto s = clean();
        s.osc1Wave = wave;
        SynthEngine e;
        e.prepare (fs);
        e.setSettings (s);
        e.noteOn (69, 1.0f);
        const auto y = render (e, 48000);
        EXPECT_NEAR (cents (frequencyOf (y, 4800, 48000), 440.0), 0.0, 0.5);
    }

    // Octave, semitone and detune of OSC 2; the sub one octave below OSC 1.
    auto s = clean();
    s.osc1Level = 0.0f;
    s.osc2Level = 1.0f;
    s.osc2Wave = SynthOscillator::Wave::sine;
    s.osc2Octave = -1;
    s.osc2Semi = 7;
    s.osc2DetuneCents = 10.0f;
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);
    e.noteOn (69, 1.0f);
    auto y = render (e, 48000);
    EXPECT_NEAR (cents (frequencyOf (y, 4800, 48000), 440.0), -1200.0 + 700.0 + 10.0, 0.5);

    s.osc2Level = 0.0f;
    s.subLevel = 1.0f;
    e.setSettings (s);
    e.allSoundOff();
    e.noteOn (57, 1.0f);
    y = render (e, 48000);
    EXPECT_NEAR (frequencyOf (y, 4800, 48000), 110.0, 0.1);
}

TEST_CASE ("Synth: PolyBLEP saw keeps aliasing far below the harmonics")
{
    // A 2.5 kHz saw at 96 kHz: harmonic 31 (77.5 kHz) folds back to 18.5 kHz, inside the audio band.
    // A naive saw has it at 1/31 of the fundamental (-30 dB).
    SynthOscillator osc;
    const double f0 = 2500.0, dt = f0 / fs;
    std::vector<float> y (96000);
    for (auto& x : y)
        x = osc.next (SynthOscillator::Wave::saw, dt);
    const double fundamental = measure::amplitudeAt (y, 0, 96000, f0, fs);
    const double alias = measure::amplitudeAt (y, 0, 96000, fs - 31.0 * f0, fs);
    const double h3 = measure::amplitudeAt (y, 0, 96000, 3.0 * f0, fs);
    std::printf ("    saw: fundamental %.3f, 3rd %.1f dB, alias at 18.5 kHz %.1f dB\n", fundamental,
                 20.0 * std::log10 (h3 / fundamental), 20.0 * std::log10 (alias / fundamental));
    EXPECT_NEAR (fundamental, 2.0 / analog::dsp::pi, 0.03); // a saw's fundamental is 2/pi
    EXPECT_NEAR (20.0 * std::log10 (h3 / fundamental), -9.54, 0.5);
    EXPECT_TRUE (20.0 * std::log10 (alias / fundamental) < -50.0);
}

TEST_CASE ("Synth: ladder filter is a 24 dB/octave lowpass, -12 dB at the cutoff")
{
    LadderFilter f;
    f.prepare (fs);
    const auto gainAt = [&f] (double hz, float cutoff, float k)
    {
        f.reset();
        const auto x = measure::sine (hz, fs, 96000, 0.01f);
        std::vector<float> y (x.size());
        for (size_t i = 0; i < x.size(); ++i)
            y[i] = f.process (x[i], cutoff, k, 1.0f);
        return 20.0 * std::log10 (measure::amplitudeAt (y, 48000, 38400, hz, fs) / 0.01);
    };

    EXPECT_NEAR (gainAt (50.0, 1000.0f, 0.0f), 0.0, 0.1);
    EXPECT_NEAR (gainAt (1000.0, 1000.0f, 0.0f), -12.0, 0.3);
    const double slope = gainAt (8000.0, 1000.0f, 0.0f) - gainAt (4000.0, 1000.0f, 0.0f);
    EXPECT_NEAR (slope, -24.0, 1.5);

    // The measured response is the linear model's (small signals).
    for (double hz : { 200.0, 1000.0, 3000.0 })
        EXPECT_NEAR (gainAt (hz, 1000.0f, 3.0f), 20.0 * std::log10 (f.magnitudeAt (hz, 1000.0f, 3.0f)), 0.2);

    // Resonance: a peak at the cutoff; half the bass that the feedback takes is given back.
    const double peak = gainAt (1000.0, 1000.0f, 3.6f) - gainAt (50.0, 1000.0f, 3.6f);
    std::printf ("    resonance 85 %%: peak %.1f dB above the passband, passband %.1f dB\n", peak, gainAt (50.0, 1000.0f, 3.6f));
    EXPECT_TRUE (peak > 12.0);
    EXPECT_NEAR (gainAt (50.0, 1000.0f, 3.6f), 20.0 * std::log10 ((1.0 + 0.5 * 3.6) / (1.0 + 3.6)), 0.2);
}

TEST_CASE ("Synth: full resonance self-oscillates at the cutoff, with a bounded level")
{
    LadderFilter f;
    f.prepare (fs);
    std::vector<float> y (96000);
    for (size_t i = 0; i < y.size(); ++i)
        y[i] = f.process (i == 0 ? 0.5f : 0.0f, 2000.0f, LadderFilter::maxFeedback, 1.0f);
    const double level = rms (y, 48000, 96000);
    const double freq = frequencyOf (y, 48000, 96000);
    std::printf ("    self-oscillation: %.0f Hz, %.2f RMS\n", freq, level);
    EXPECT_TRUE (level > 0.03 && level < 1.0);
    EXPECT_NEAR (freq / 2000.0, 1.0, 0.05);
}

TEST_CASE ("Synth: filter drive adds harmonics, clean when off")
{
    const double clean0 = ladderThd (0.0f, 0.1f);
    const double driven = ladderThd (1.0f, 0.1f);
    std::printf ("    THD at -20 dBFS: drive 0 %.3f %%, drive 100 %% %.1f %%\n", 100.0 * clean0, 100.0 * driven);
    EXPECT_TRUE (clean0 < 0.002);
    EXPECT_TRUE (driven > 0.05);
}

TEST_CASE ("Synth: envelope times (attack to full, decay and release to 1 %)")
{
    AnalogEnvelope env;
    env.prepare (fs);
    env.setTimes (10.0f, 100.0f, 0.0f, 50.0f);
    env.noteOn();
    int n = 0;
    while (env.getStage() == AnalogEnvelope::Stage::attack && n < 100000)
    {
        env.next();
        ++n;
    }
    EXPECT_NEAR (n / fs * 1000.0, 10.0, 0.05);
    for (int i = 0; i < static_cast<int> (0.1 * fs); ++i)
        env.next();
    EXPECT_NEAR (env.getLevel(), 0.01, 0.001); // decay: 1 % after its time

    env.setTimes (10.0f, 100.0f, 0.5f, 50.0f);
    env.noteOn();
    for (int i = 0; i < static_cast<int> (fs); ++i)
        env.next();
    EXPECT_NEAR (env.getLevel(), 0.5, 1.0e-4); // sustain
    env.noteOff();
    for (int i = 0; i < static_cast<int> (0.05 * fs); ++i)
        env.next();
    EXPECT_NEAR (env.getLevel(), 0.005, 0.0005); // release: 1 % of where it started
    for (int i = 0; i < static_cast<int> (fs); ++i)
        env.next();
    EXPECT_TRUE (! env.isActive());

    // Retrigger starts from the current level: no step.
    env.noteOn();
    for (int i = 0; i < 200; ++i)
        env.next();
    const float before = env.getLevel();
    env.noteOn();
    EXPECT_NEAR (env.next(), before, 0.01);
}

TEST_CASE ("Synth: mono legato glides, without retrigger, and returns to the held note")
{
    auto s = clean();
    s.mono = true;
    s.glideMs = 100.0f;
    s.osc1Wave = SynthOscillator::Wave::sine;
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);

    e.noteOn (48, 1.0f);
    render (e, 9600);
    EXPECT_NEAR (e.getVoice (0).getPitch(), 48.0, 1.0e-4); // the first note does not glide in

    e.noteOn (60, 1.0f); // legato
    render (e, static_cast<int> (0.05 * fs));
    const float halfway = e.getVoice (0).getPitch();
    EXPECT_TRUE (halfway > 52.0f && halfway < 59.0f);
    render (e, static_cast<int> (0.05 * fs));
    EXPECT_NEAR (e.getVoice (0).getPitch(), 60.0 - 0.12, 0.02); // 99 % of the way after the glide time
    EXPECT_TRUE (e.getVoice (0).getAmpEnvelope().getStage() == AnalogEnvelope::Stage::decay); // not retriggered

    e.noteOff (60); // 48 still held: back to it
    render (e, static_cast<int> (0.3 * fs));
    EXPECT_NEAR (e.getVoice (0).getPitch(), 48.0, 0.01);
    EXPECT_TRUE (e.getVoice (0).isGateOn());

    e.noteOff (48);
    render (e, static_cast<int> (0.1 * fs));
    EXPECT_TRUE (e.getNumActiveVoices() == 0);

    // Detached notes do not glide.
    e.noteOn (72, 1.0f);
    render (e, 10);
    EXPECT_NEAR (e.getVoice (0).getPitch(), 72.0, 1.0e-4);
    EXPECT_TRUE (e.getNumActiveVoices() == 1);
}

TEST_CASE ("Synth: poly plays 8 voices, reuses a note's voice, steals the oldest")
{
    auto s = clean();
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);
    for (int i = 0; i < 8; ++i)
        e.noteOn (48 + i, 1.0f);
    render (e, 100);
    EXPECT_TRUE (e.getNumActiveVoices() == 8);

    e.noteOn (50, 1.0f); // already playing: no second voice
    int count50 = 0;
    for (int i = 0; i < 8; ++i)
        count50 += e.getVoice (i).getNote() == 50 ? 1 : 0;
    EXPECT_TRUE (count50 == 1);

    e.noteOn (70, 1.0f); // ninth note: takes the oldest (48)
    bool has48 = false, has70 = false;
    for (int i = 0; i < 8; ++i)
    {
        has48 = has48 || e.getVoice (i).getNote() == 48;
        has70 = has70 || e.getVoice (i).getNote() == 70;
    }
    EXPECT_TRUE (has70 && ! has48);

    // Releasing everything lets all voices go idle and the output reach exact silence.
    for (int n = 0; n < 128; ++n)
        e.noteOff (n);
    const auto tail = render (e, static_cast<int> (0.2 * fs));
    EXPECT_TRUE (e.getNumActiveVoices() == 0);
    EXPECT_TRUE (tail.back() == 0.0f);
}

TEST_CASE ("Synth: sustain pedal holds notes until it is released")
{
    auto s = clean();
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);
    e.setSustainPedal (true);
    e.noteOn (60, 1.0f);
    e.noteOff (60);
    render (e, static_cast<int> (0.1 * fs));
    EXPECT_TRUE (e.getNumActiveVoices() == 1);
    e.setSustainPedal (false);
    render (e, static_cast<int> (0.1 * fs));
    EXPECT_TRUE (e.getNumActiveVoices() == 0);
}

TEST_CASE ("Synth: pitch bend, velocity and key tracking")
{
    auto s = clean();
    s.osc1Wave = SynthOscillator::Wave::sine;
    s.bendRange = 12.0f;
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);
    e.setPitchBend (0.5f);
    e.noteOn (57, 1.0f);
    auto y = render (e, 48000);
    EXPECT_NEAR (cents (frequencyOf (y, 4800, 48000), 220.0), 600.0, 0.5);

    // Velocity to amp 100 %: half velocity is half the level (-6 dB).
    s.bendRange = 2.0f;
    s.velocityToAmp = 1.0f;
    e.setSettings (s);
    e.setPitchBend (0.0f);
    e.allSoundOff();
    e.noteOn (57, 1.0f);
    y = render (e, 48000);
    const double loud = rms (y, 9600, 48000);
    e.allSoundOff();
    e.noteOn (57, 0.5f);
    y = render (e, 48000);
    EXPECT_NEAR (20.0 * std::log10 (rms (y, 9600, 48000) / loud), -6.02, 0.1);

    // Key tracking 100 %: the cutoff follows the keyboard one octave per octave.
    s.keyTrack = 1.0f;
    s.cutoffHz = 1000.0f;
    EXPECT_NEAR (SynthVoice::cutoffFor (s, 72.0f, 0.0f, 1.0f, 0.0f), 2000.0, 0.01);
    s.keyTrack = 0.5f;
    EXPECT_NEAR (SynthVoice::cutoffFor (s, 84.0f, 0.0f, 1.0f, 0.0f), 2000.0, 0.01);
    // Envelope amount: +100 % is six octaves at full envelope; soft velocity darkens.
    s.keyTrack = 0.0f;
    s.envAmount = 0.5f;
    EXPECT_NEAR (SynthVoice::cutoffFor (s, 60.0f, 1.0f, 1.0f, 0.0f), 8000.0, 0.1);
    s.envAmount = 0.0f;
    s.velocityToFilter = 1.0f;
    EXPECT_NEAR (SynthVoice::cutoffFor (s, 60.0f, 0.0f, 0.0f, 0.0f), 125.0, 0.01);
}

TEST_CASE ("Synth: 808 punch: the envelope bends the pitch down into the note")
{
    auto s = clean();
    s.osc1Wave = SynthOscillator::Wave::sine;
    s.envPitch = 12.0f;
    s.filterAttackMs = 0.5f;
    s.filterDecayMs = 60.0f;
    s.filterSustain = 0.0f;
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);
    e.noteOn (48, 1.0f);
    const auto y = render (e, 96000);
    const double start = frequencyOf (y, 0, 1920);        // first 20 ms: most of an octave up
    const double settled = frequencyOf (y, 28800, 96000); // after 300 ms: on the note
    std::printf ("    punch: %.1f Hz in the first 20 ms, %.2f Hz settled\n", start, settled);
    EXPECT_TRUE (start > 1.4 * noteToHz (48.0f));
    EXPECT_NEAR (settled, noteToHz (48.0f), 0.1);
}

TEST_CASE ("Synth: LFO rate, waves, vibrato depth")
{
    SynthLfo lfo;
    lfo.prepare (1000.0);
    lfo.setRate (2.0f);
    lfo.setWave (SynthLfo::Wave::sine);
    std::vector<float> y (2000);
    for (auto& x : y)
        x = lfo.next();
    EXPECT_NEAR (y[125], 1.0, 1.0e-3); // a quarter of a 2 Hz cycle at 1 kHz
    EXPECT_NEAR (y[375], -1.0, 1.0e-3);
    lfo.setWave (SynthLfo::Wave::triangle);
    lfo.setPhase (0.25);
    EXPECT_NEAR (lfo.next(), 1.0, 1.0e-6);
    lfo.setWave (SynthLfo::Wave::sampleHold);
    float first = lfo.next();
    bool stepped = false;
    for (int i = 0; i < 600; ++i)
    {
        const float v = lfo.next();
        stepped = stepped || v != first;
        EXPECT_TRUE (v >= -1.0f && v <= 1.0f);
        first = i < 100 ? v : first;
    }
    EXPECT_TRUE (stepped);

    // Vibrato: 1 semitone of LFO swings the pitch by +-100 cents.
    auto s = clean();
    s.osc1Wave = SynthOscillator::Wave::sine;
    s.lfoWave = SynthLfo::Wave::square;
    s.lfoRateHz = 1.0f;
    s.lfoPitch = 1.0f;
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);
    e.noteOn (69, 1.0f);
    const auto out = render (e, 96000);
    EXPECT_NEAR (cents (frequencyOf (out, 4800, 43200), 440.0), 100.0, 1.0);
    EXPECT_NEAR (cents (frequencyOf (out, 52800, 91200), 440.0), -100.0, 1.0);
}

TEST_CASE ("Synth: drift moves pitch a few cents, off means exactly in tune")
{
    auto s = clean();
    s.osc1Wave = SynthOscillator::Wave::sine;
    s.drift = 1.0f;
    SynthEngine e;
    e.prepare (fs);
    e.setSettings (s);
    e.noteOn (69, 1.0f);
    const auto y = render (e, 4 * 96000);
    double lo = 1.0e9, hi = -1.0e9;
    for (size_t from = 0; from + 19200 <= y.size(); from += 19200)
    {
        const double c = cents (frequencyOf (y, from, from + 19200), 440.0);
        lo = std::min (lo, c);
        hi = std::max (hi, c);
    }
    std::printf ("    drift 100 %%: %.1f .. %.1f cents\n", lo, hi);
    EXPECT_TRUE (hi - lo > 0.5);
    EXPECT_TRUE (lo > -10.0 && hi < 10.0);
}

TEST_CASE ("Synth: chorus is transparent at 0, wide but mono-compatible when on")
{
    SynthChorus c;
    c.prepare (48000.0);
    const auto x = measure::sine (440.0, 48000.0, 48000, 0.5f);
    bool exact = true;
    for (float v : x)
    {
        float l = 0.0f, r = 0.0f;
        c.process (v, l, r);
        exact = exact && l == v && r == v;
    }
    EXPECT_TRUE (exact);

    c.setAmount (1.0f);
    c.reset();
    std::vector<float> left (x.size()), right (x.size()), sum (x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        c.process (x[i], left[i], right[i]);
        sum[i] = 0.5f * (left[i] + right[i]);
    }
    double diff = 0.0;
    for (size_t i = 24000; i < x.size(); ++i)
        diff = std::max (diff, static_cast<double> (std::abs (left[i] - right[i])));
    EXPECT_TRUE (diff > 0.05);
    const double monoDb = 20.0 * std::log10 (rms (sum, 4800, 48000) / rms (x, 4800, 48000));
    std::printf ("    chorus: L-R peak %.2f, mono sum %.1f dB\n", diff, monoDb);
    EXPECT_NEAR (monoDb, 0.0, 2.0);
}
