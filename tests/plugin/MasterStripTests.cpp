// Integration tests for the MasterStrip processor: renders audio offline through the
// real AudioProcessor (all modules, latency, true-peak ceiling, loudness metering,
// state) and measures the result. Optionally renders the editor to a PNG:
//   MasterStripTests --snapshot out.png
//   MasterStripTests --dump-layout layout.json

#include "../../plugins/MasterStrip/Source/Parameters.h"
#include "../../plugins/MasterStrip/Source/PluginEditor.h"
#include "../../plugins/MasterStrip/Source/PluginProcessor.h"

#include <analog/dsp/Math.h>
#include <analog/dsp/Svf.h>

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>
#include <functional>
#include <random>
#include <vector>

namespace
{
constexpr double fs = 48000.0;
int failures = 0;

void check (bool ok, const juce::String& what)
{
    if (! ok)
    {
        ++failures;
        std::printf ("    FAIL %s\n", what.toRawUTF8());
    }
}

void setParam (MasterStripProcessor& p, const char* id, float plainValue)
{
    auto* param = p.getState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

juce::AudioBuffer<float> sineBuffer (int channels, int samples, double freq, float amplitude, double rate = fs)
{
    juce::AudioBuffer<float> b (channels, samples);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            b.setSample (ch, i, amplitude * static_cast<float> (std::sin (2.0 * analog::dsp::pi * freq * i / rate)));
    return b;
}

void render (MasterStripProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
{
    juce::MidiBuffer midi;
    for (int start = 0; start < audio.getNumSamples(); start += blockSize)
    {
        const int n = juce::jmin (blockSize, audio.getNumSamples() - start);
        juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), audio.getNumChannels(), start, n);
        p.processBlock (view, midi);
    }
}

double amplitudeAt (const juce::AudioBuffer<float>& b, int ch, int start, int len, double freq, double rate = fs)
{
    double re = 0.0, im = 0.0, wsum = 0.0;
    for (int i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * analog::dsp::pi * i / (len - 1));
        const double ph = 2.0 * analog::dsp::pi * freq * (start + i) / rate;
        re += w * b.getSample (ch, start + i) * std::cos (ph);
        im += w * b.getSample (ch, start + i) * std::sin (ph);
        wsum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

double db (double gain) { return 20.0 * std::log10 (std::max (gain, 1.0e-20)); }

bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;
    return true;
}

std::unique_ptr<MasterStripProcessor> makeProcessor (int blockSize = 512, double rate = fs)
{
    auto p = std::make_unique<MasterStripProcessor>();
    p->setPlayConfigDetails (2, 2, rate, blockSize);
    p->prepareToPlay (rate, blockSize);
    return p;
}

/** Every module out: only the oversampling filters and the limiter delay remain. */
void makeNeutral (MasterStripProcessor& p)
{
    using namespace masterstrip;
    for (auto* id : { params::tapeOn, params::eqOn, params::compOn, params::stereoOn, params::limiterOn })
        setParam (p, id, 0.0f);
    p.reset();
}

void runTest (const char* name, const std::function<void()>& body)
{
    const int before = failures;
    body();
    std::printf ("%s %s\n", failures == before ? "[ ok ]" : "[FAIL]", name);
}

/** Reference true peak: 16x band-limited reconstruction with a long windowed sinc. */
double truePeakOf (const juce::AudioBuffer<float>& b, int from)
{
    constexpr int over = 16, halfLength = 48;
    double peak = 0.0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        const float* x = b.getReadPointer (ch);
        for (int n = std::max (from, halfLength); n < b.getNumSamples() - halfLength; ++n)
        {
            // Only look closely where a peak can be.
            if (std::abs (x[n]) < 0.5f * static_cast<float> (peak))
                continue;
            for (int ph = 0; ph < over; ++ph)
            {
                const double t = static_cast<double> (ph) / over;
                double acc = 0.0;
                for (int k = -halfLength + 1; k <= halfLength; ++k)
                {
                    const double d = k - t;
                    const double sinc = std::abs (d) < 1.0e-12 ? 1.0 : std::sin (analog::dsp::pi * d) / (analog::dsp::pi * d);
                    acc += x[n + k] * sinc * (0.5 + 0.5 * std::cos (analog::dsp::pi * d / (halfLength + 1)));
                }
                peak = std::max (peak, std::abs (acc));
            }
        }
    }
    return peak;
}

/** A dense, loud, band-limited "master": kick-like thumps, noise and a bright tone. */
juce::AudioBuffer<float> denseProgram (int samples, double rate)
{
    juce::AudioBuffer<float> b (2, samples);
    std::mt19937 rng (11);
    std::normal_distribution<float> noise (0.0f, 0.25f);
    std::array<analog::dsp::Svf, 2> lp;
    for (auto& f : lp)
    {
        f.prepare (rate);
        f.setParameters (analog::dsp::Svf::Type::lowPass, 18000.0f, 0.7071f);
    }
    for (int i = 0; i < samples; ++i)
    {
        const double t = i / rate;
        const double beat = std::fmod (t, 0.5);
        const float kick = static_cast<float> (0.9 * std::exp (-beat * 18.0) * std::sin (2.0 * analog::dsp::pi * (50.0 + 80.0 * std::exp (-beat * 40.0)) * beat));
        const float tone = 0.15f * static_cast<float> (std::sin (2.0 * analog::dsp::pi * 9000.0 * t));
        for (int ch = 0; ch < 2; ++ch)
            b.setSample (ch, i, kick + tone + lp[static_cast<size_t> (ch)].processSample (ch, noise (rng)));
    }
    return b;
}

void runAllTests()
{
    using namespace masterstrip;

    runTest ("All modules out: flat response and a clean null at the reported latency", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        const int latency = p->getLatencySamples();
        std::printf ("    latency %d samples (%.2f ms)\n", latency, latency * 1000.0 / fs);
        check (latency > 0 && latency < 400, "plausible latency");

        for (double f : { 30.0, 100.0, 1000.0, 5000.0, 12000.0, 18000.0 })
        {
            auto audio = sineBuffer (2, 24000, f, 0.25f);
            render (*p, audio, 512);
            const double gain = db (amplitudeAt (audio, 0, 12000, 12000, f) / 0.25);
            check (std::abs (gain) < 0.05, "flat at " + juce::String (f) + " Hz, got " + juce::String (gain, 3) + " dB");
        }

        p->reset();
        const auto in = sineBuffer (2, 24000, 1000.0, 0.25f);
        auto out = in;
        render (*p, out, 512);
        float diff = 0.0f;
        for (int i = 8000; i < 24000; ++i)
            diff = juce::jmax (diff, std::abs (out.getSample (0, i) - in.getSample (0, i - latency)));
        check (db (diff / 0.25) < -60.0, "null against the delayed input, got " + juce::String (db (diff / 0.25), 1) + " dB");
    });

    runTest ("Limiter holds the true-peak ceiling on a loud program (clip off and on)", []
    {
        for (const bool clipOn : { false, true })
            for (const float ceiling : { -1.0f, -0.3f })
            {
                auto p = makeProcessor();
                setParam (*p, params::limitGain, 10.0f);
                setParam (*p, params::ceiling, ceiling);
                setParam (*p, params::clip, clipOn ? 1.0f : 0.0f);
                p->reset();
                auto audio = denseProgram (static_cast<int> (fs * 3), fs);
                render (*p, audio, 512);
                const double tp = db (truePeakOf (audio, static_cast<int> (fs * 0.5)));
                std::printf ("    clip %s, ceiling %.1f dBTP: output %.2f dBTP, meter %.2f dBTP\n", clipOn ? "on " : "off", ceiling, tp,
                             p->getMeters().truePeakMax.load());
                check (tp <= ceiling + 0.1, "true peak at the ceiling");
                check (tp > ceiling - 0.5, "limits up to the ceiling");
                check (std::abs (p->getMeters().truePeakMax.load() - tp) < 0.2, "true-peak meter agrees with the measurement");
            }
    });

    runTest ("Loudness meter: -23 dBFS 1 kHz stereo reads -23 LUFS (M, S, I), reset starts over", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        auto audio = sineBuffer (2, static_cast<int> (fs * 6), 1000.0, 0.0707946f);
        render (*p, audio, 512);
        const auto& m = p->getMeters();
        check (std::abs (m.integrated.load() + 23.0f) < 0.1f, "integrated " + juce::String (m.integrated.load(), 2));
        check (std::abs (m.shortTerm.load() + 23.0f) < 0.1f, "short-term " + juce::String (m.shortTerm.load(), 2));
        check (std::abs (m.momentary.load() + 23.0f) < 0.1f, "momentary " + juce::String (m.momentary.load(), 2));
        check (std::abs (m.correlation.load() - 1.0f) < 1.0e-3f, "a mono signal correlates at +1");

        // Reset once the quieter signal has come through the plugin's latency.
        auto quieter = sineBuffer (2, static_cast<int> (fs * 4), 1000.0, 0.0223872f); // -33 dBFS
        juce::AudioBuffer<float> first (quieter.getArrayOfWritePointers(), 2, 0, 4800);
        render (*p, first, 512);
        p->resetLoudness();
        juce::AudioBuffer<float> rest (quieter.getArrayOfWritePointers(), 2, 4800, quieter.getNumSamples() - 4800);
        render (*p, rest, 512);
        check (std::abs (m.integrated.load() + 33.0f) < 0.1f, "after reset: integrated " + juce::String (m.integrated.load(), 2));
        check (std::abs (m.truePeakMax.load() + 33.0f) < 0.1f, "after reset: true peak " + juce::String (m.truePeakMax.load(), 2));
    });

    runTest ("Glue compressor: gain reduction from threshold and ratio, parallel mix", []
    {
        const auto outputDb = [] (float mixPercent)
        {
            auto p = makeProcessor();
            makeNeutral (*p);
            setParam (*p, params::compOn, 1.0f);
            setParam (*p, params::compThreshold, -20.0f);
            setParam (*p, params::compRatio, 1.0f); // 2:1
            setParam (*p, params::compScHpf, 0.0f);
            setParam (*p, params::compAttack, 0.0f);  // 0.3 ms
            setParam (*p, params::compRelease, 3.0f); // 1.2 s: little ripple on a steady tone
            setParam (*p, params::compMix, mixPercent);
            p->reset();
            auto audio = sineBuffer (2, 48000, 1000.0, 0.316228f); // -10 dBFS peak
            render (*p, audio, 512);
            return std::pair { db (amplitudeAt (audio, 0, 36000, 12000, 1000.0) / 0.316228), p->getMeters().compGr.load() };
        };
        const auto [full, gr] = outputDb (100.0f);
        const auto [half, grHalf] = outputDb (50.0f);
        std::printf ("    10 dB over a 2:1 threshold: %.2f dB (GR meter %.2f), at 50 %% mix %.2f dB\n", full, gr, half);
        check (std::abs (full + 5.0) < 0.3, "5 dB of reduction");
        check (std::abs (gr - 5.0f) < 0.3f, "the GR meter reads it");
        check (std::abs (half - db (0.5 + 0.5 * std::pow (10.0, full / 20.0))) < 0.05, "parallel mix of dry and compressed");
    });

    runTest ("Program EQ through the plugin: the bass curve, and IN out is flat again", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        setParam (*p, params::eqOn, 1.0f);
        setParam (*p, params::lowFreq, 2.0f); // 60 Hz
        setParam (*p, params::lowBoost, 10.0f);
        setParam (*p, params::lowAtten, 10.0f);
        p->reset();
        const auto gainAt = [&p] (double f)
        {
            auto audio = sineBuffer (2, 48000, f, 0.05f);
            render (*p, audio, 512);
            return db (amplitudeAt (audio, 0, 24000, 24000, f) / 0.05);
        };
        const double at30 = gainAt (30.0), at120 = gainAt (120.0);
        std::printf ("    boost + atten 10 at 60 Hz: 30 Hz %+.1f dB, 120 Hz %+.1f dB\n", at30, at120);
        check (at30 > 2.5 && at120 < -4.0, "lift below, dip above");
        setParam (*p, params::eqOn, 0.0f);
        render (*p, *std::make_unique<juce::AudioBuffer<float>> (sineBuffer (2, 4800, 100.0, 0.0f)), 512); // let it glide out
        check (std::abs (gainAt (120.0)) < 0.05, "EQ out is flat");
    });

    runTest ("Stereo: width 0 is mono, mono bass removes the side in the lows only", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        setParam (*p, params::stereoOn, 1.0f);
        setParam (*p, params::width, 0.0f);
        p->reset();
        auto audio = sineBuffer (2, 24000, 440.0, 0.3f);
        audio.applyGain (1, 0, audio.getNumSamples(), 0.2f);
        render (*p, audio, 512);
        float diff = 0.0f;
        for (int i = 12000; i < 24000; ++i)
            diff = juce::jmax (diff, std::abs (audio.getSample (0, i) - audio.getSample (1, i)));
        check (diff < 1.0e-5f, "width 0: left equals right");

        setParam (*p, params::width, 100.0f);
        setParam (*p, params::monoBass, 3.0f); // 120 Hz
        p->reset();
        const auto sideLevel = [&p] (double f)
        {
            auto side = sineBuffer (2, 48000, f, 0.3f);
            side.applyGain (1, 0, side.getNumSamples(), -1.0f);
            render (*p, side, 512);
            return db (amplitudeAt (side, 0, 24000, 24000, f) / 0.3);
        };
        const double low = sideLevel (40.0), high = sideLevel (2000.0);
        std::printf ("    side at 40 Hz %.1f dB, at 2 kHz %.2f dB\n", low, high);
        check (low < -18.0 && std::abs (high) < 0.1, "mono below 120 Hz, stereo above");
    });

    runTest ("Tape drive adds harmonics; TAPE out takes them away", []
    {
        const auto h3 = [] (bool tapeIn)
        {
            auto p = makeProcessor();
            makeNeutral (*p);
            setParam (*p, params::tapeOn, tapeIn ? 1.0f : 0.0f);
            setParam (*p, params::tapeDrive, 100.0f);
            p->reset();
            auto audio = sineBuffer (2, 48000, 200.0, 0.5f);
            render (*p, audio, 512);
            return db (amplitudeAt (audio, 0, 24000, 24000, 600.0) / amplitudeAt (audio, 0, 24000, 24000, 200.0));
        };
        const double on = h3 (true), off = h3 (false);
        std::printf ("    H3 with tape %.1f dB, without %.1f dB\n", on, off);
        check (on > -30.0 && off < -100.0, "harmonics only with the tape in");
    });

    runTest ("Limiter IN out: no gain into it and no limiting", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        setParam (*p, params::limitGain, 12.0f);
        setParam (*p, params::ceiling, -6.0f);
        p->reset();
        auto audio = sineBuffer (2, 24000, 1000.0, 0.9f);
        render (*p, audio, 512);
        check (std::abs (db (amplitudeAt (audio, 0, 12000, 12000, 1000.0) / 0.9)) < 0.05, "unchanged level");
        check (p->getMeters().limiterGr.load() <= 0.0f, "no gain reduction");
    });

    runTest ("Blocks larger than announced, odd sizes, 44.1 and 96 kHz and extreme settings stay finite", []
    {
        for (double rate : { 44100.0, 96000.0 })
        {
            auto p = makeProcessor (256, rate);
            setParam (*p, params::input, 12.0f);
            setParam (*p, params::tapeDrive, 100.0f);
            setParam (*p, params::lowBoost, 10.0f);
            setParam (*p, params::highBoost, 10.0f);
            setParam (*p, params::compThreshold, -30.0f);
            setParam (*p, params::compMakeup, 12.0f);
            setParam (*p, params::width, 200.0f);
            setParam (*p, params::limitGain, 18.0f);
            setParam (*p, params::clip, 1.0f);
            for (int blockSize : { 4096, 1, 37, 1000 })
            {
                auto audio = denseProgram (static_cast<int> (rate / 2), rate);
                render (*p, audio, blockSize);
                check (allFinite (audio), "finite output, block size " + juce::String (blockSize));
                check (audio.getMagnitude (0, audio.getNumSamples()) < 0.95f, "below the ceiling");
            }
        }
    });

    runTest ("Mono layout works", []
    {
        MasterStripProcessor p;
        MasterStripProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::mono());
        check (p.setBusesLayout (layout), "mono accepted");
        MasterStripProcessor::BusesLayout monoToStereo;
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono());
        monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        check (! p.checkBusesLayoutSupported (monoToStereo), "mono to stereo is not offered");

        p.prepareToPlay (fs, 512);
        setParam (p, masterstrip::params::limitGain, 12.0f);
        auto audio = denseProgram (24000, fs);
        juce::AudioBuffer<float> mono (1, audio.getNumSamples());
        mono.copyFrom (0, 0, audio, 0, 0, audio.getNumSamples());
        render (p, mono, 512);
        check (allFinite (mono) && mono.getMagnitude (0, mono.getNumSamples()) < 0.95f, "mono output finite and limited");
    });

    runTest ("State save and restore round-trips all parameters and the VU calibration", []
    {
        auto a = makeProcessor();
        setParam (*a, params::eqMode, 2.0f);
        setParam (*a, params::lowBoost, 4.2f);
        setParam (*a, params::compThreshold, -17.0f);
        setParam (*a, params::monoBass, 4.0f);
        setParam (*a, params::ceiling, -0.5f);
        setParam (*a, params::clip, 1.0f);
        a->setVuReferenceIndex (2);

        juce::MemoryBlock blob;
        a->getStateInformation (blob);
        auto b = makeProcessor();
        b->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));

        for (auto* param : a->getParameters())
        {
            auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param);
            check (std::abs (param->getValue() - b->getState().getParameter (withId->paramID)->getValue()) < 1.0e-6f,
                   "parameter " + withId->paramID + " not restored");
        }
        check (b->getVuReferenceIndex() == 2, "VU calibration restored");
    });

    runTest ("Restoring a state overrides in-between values a host set (pluginval state restoration)", []
    {
        auto p = makeProcessor();
        juce::MemoryBlock blob;
        p->getStateInformation (blob);
        for (auto* param : p->getParameters())
        {
            auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param);
            const float original = param->getValue();
            for (float offset : { 0.13f, -0.13f, 0.02f, -0.02f, 0.45f, -0.45f })
            {
                param->setValue (juce::jlimit (0.0f, 1.0f, original + offset));
                p->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
                check (std::abs (param->getValue() - original) < 1.0e-4f, "parameter " + withId->paramID + " not restored");
            }
        }
    });

    runTest ("GUI: every rendered asset the layout needs is embedded", []
    {
        MasterStripProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* e = dynamic_cast<MasterStripEditor*> (editor.get());
        check (e != nullptr, "editor type");
        e->setSize (MasterStripEditor::baseWidth, MasterStripEditor::baseHeight);
        const auto layout = e->describeLayout();
        const auto image = [] (const juce::String& name) { return analog::gui::console::ConsoleLookAndFeel::loadImage (name.toRawUTF8()); };

        for (const auto& b : *layout["buttons"].getArray())
        {
            const auto rect = b["rect"];
            for (const auto* st : { "on", "off" })
                check (image ("button_" + rect[2].toString() + "x" + rect[3].toString() + "_" + st + "_png").isValid(),
                       "missing switch image for " + b["id"].toString());
        }
        for (const auto* name : { "panel_jpg", "paint_wear_png" })
            check (image (name).isValid(), juce::String ("missing asset ") + name);
        int fontSize = 0;
        check (BinaryData::getNamedResource ("DejaVuSansCondensedBold_ttf", fontSize) != nullptr, "missing panel typeface");

        const auto panel = image ("panel_jpg");
        check (panel.getWidth() == 2 * MasterStripEditor::baseWidth && panel.getHeight() == 2 * MasterStripEditor::baseHeight,
               "panel must be rendered at 2x the base size");

        for (const auto& knob : *layout["knobs"].getArray())
        {
            const auto style = knob["style"].toString();
            const auto colour = image ("knob_" + style + "_jpg");
            const auto alpha = image ("knob_" + style + "_alpha_png");
            check (colour.isValid() && alpha.isValid(), "missing filmstrip for knob style " + style);
            check (colour.getHeight() == colour.getWidth() * analog::gui::console::KnobGeometry::numFrames,
                   "filmstrip " + style + " must have one square frame per step");
        }
    });

    runTest ("GUI: EQ mode switches work as a radio group, RESET restarts the measurement", []
    {
        MasterStripProcessor p;
        p.prepareToPlay (fs, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* lr = dynamic_cast<juce::Button*> (editor->findChildWithID ("modeStereo"));
        auto* mid = dynamic_cast<juce::Button*> (editor->findChildWithID ("modeMid"));
        auto* side = dynamic_cast<juce::Button*> (editor->findChildWithID ("modeSide"));
        check (lr != nullptr && mid != nullptr && side != nullptr, "three switches");
        check (lr->getToggleState() && ! mid->getToggleState() && ! side->getToggleState(), "L/R lit by default");
        side->onClick();
        check (juce::roundToInt (p.getState().getRawParameterValue (params::eqMode)->load()) == 2, "SIDE selects the side");
        check (! lr->getToggleState() && side->getToggleState(), "only SIDE lit");
        setParam (p, params::eqMode, 1.0f);
        check (mid->getToggleState() && ! side->getToggleState(), "automation lights MID");

        auto loud = sineBuffer (2, 48000, 1000.0, 0.5f);
        render (p, loud, 512);
        check (p.getMeters().integrated.load() > -20.0f, "measured something");
        auto* reset = dynamic_cast<juce::Button*> (editor->findChildWithID ("resetLoudness"));
        reset->onClick();
        auto silence = sineBuffer (2, 4800, 1000.0, 0.0f);
        render (p, silence, 512);
        check (p.getMeters().integrated.load() <= -99.0f, "RESET clears the integrated reading");
    });

    runTest ("GUI: paints at the smallest and largest size", []
    {
        MasterStripProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (MasterStripEditor::baseWidth * scale), juce::roundToInt (MasterStripEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    using namespace masterstrip;
    MasterStripProcessor p;
    p.prepareToPlay (fs, 512);
    // A setting that shows every section at work.
    setParam (p, params::lowBoost, 4.0f);
    setParam (p, params::lowAtten, 3.0f);
    setParam (p, params::highBoost, 3.0f);
    setParam (p, params::highAtten, 1.5f);
    setParam (p, params::compThreshold, -16.0f);
    setParam (p, params::compMakeup, 2.0f);
    setParam (p, params::width, 115.0f);
    setParam (p, params::monoBass, 3.0f);
    setParam (p, params::limitGain, 3.0f);

    auto program = denseProgram (static_cast<int> (fs * 4), fs);
    int position = 0;
    const auto feed = [&] (int n)
    {
        juce::AudioBuffer<float> block (2, n);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                block.setSample (ch, i, 0.4f * program.getSample (ch, (position + i) % program.getNumSamples()) * (ch == 0 ? 1.0f : 0.85f));
        position += n;
        render (p, block, 512);
    };
    feed (static_cast<int> (fs * 3));

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    editor->setSize (editor->getWidth(), editor->getHeight());

    struct Feeder : juce::Timer
    {
        std::function<void()> onTick;
        int ticks = 0;
        void timerCallback() override
        {
            onTick();
            if (++ticks == 60)
            {
                stopTimer();
                juce::MessageManager::getInstance()->stopDispatchLoop();
            }
        }
    } feeder;
    feeder.onTick = [&] { feed (768); };
    feeder.startTimer (16);
    juce::MessageManager::getInstance()->runDispatchLoop();

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat png;
    return stream.openedOk() && png.writeImageToStream (image, stream);
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    if (argc == 3 && juce::String (argv[1]) == "--snapshot")
    {
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = writeSnapshot (file);
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    if (argc == 3 && juce::String (argv[1]) == "--dump-layout")
    {
        MasterStripProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* e = dynamic_cast<MasterStripEditor*> (editor.get());
        e->setSize (MasterStripEditor::baseWidth, MasterStripEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (e->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
