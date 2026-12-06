// Integration tests for the TwinTrack processor: renders audio offline through the
// real AudioProcessor (doubles, mix law, mono check, presets, layouts) and measures the result.
// Optionally renders the editor to a PNG:  TwinTrackTests --snapshot out.png

#include "../../plugins/TwinTrack/Source/Parameters.h"
#include "../../plugins/TwinTrack/Source/PluginEditor.h"
#include "../../plugins/TwinTrack/Source/PluginProcessor.h"
#include "../../plugins/TwinTrack/Source/Presets.h"

#include <analog/dsp/Math.h>

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>
#include <functional>
#include <array>
#include <tuple>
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

void setParam (TwinTrackProcessor& p, const char* id, float plainValue)
{
    auto* param = p.getState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

juce::AudioBuffer<float> sineBuffer (int channels, int samples, double freq, float amplitude)
{
    juce::AudioBuffer<float> b (channels, samples);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            b.setSample (ch, i, amplitude * static_cast<float> (std::sin (2.0 * analog::dsp::pi * freq * i / fs)));
    return b;
}

/** Runs the whole buffer through the processor in blocks of blockSize, in place. */
void render (TwinTrackProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
{
    juce::MidiBuffer midi;
    for (int start = 0; start < audio.getNumSamples(); start += blockSize)
    {
        const int n = juce::jmin (blockSize, audio.getNumSamples() - start);
        juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), audio.getNumChannels(), start, n);
        p.processBlock (view, midi);
    }
}

double amplitudeAt (const juce::AudioBuffer<float>& b, int ch, int start, int len, double freq)
{
    double re = 0.0, im = 0.0, wsum = 0.0;
    for (int i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * analog::dsp::pi * i / (len - 1));
        const double ph = 2.0 * analog::dsp::pi * freq * (start + i) / fs;
        re += w * b.getSample (ch, start + i) * std::cos (ph);
        im += w * b.getSample (ch, start + i) * std::sin (ph);
        wsum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

/** Peak of (out - in delayed by latency) relative to the input peak, in dB. */
double nullDb (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, int latency, int from)
{
    float peakDiff = 0.0f;
    for (int ch = 0; ch < in.getNumChannels(); ++ch)
        for (int i = from; i < out.getNumSamples(); ++i)
            peakDiff = juce::jmax (peakDiff, std::abs (out.getSample (ch, i) - in.getSample (ch, i - latency)));

    return analog::dsp::gainToDb (peakDiff / in.getMagnitude (0, in.getNumSamples()), -200.0f);
}

bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;
    return true;
}

std::unique_ptr<TwinTrackProcessor> makeProcessor (int blockSize = 512)
{
    auto p = std::make_unique<TwinTrackProcessor>();
    p->setPlayConfigDetails (2, 2, fs, blockSize);
    p->prepareToPlay (fs, blockSize);
    return p;
}

void runTest (const char* name, const std::function<void()>& body)
{
    const int before = failures;
    body();
    std::printf ("%s %s\n", failures == before ? "[ ok ]" : "[FAIL]", name);
}

/** Noise like a voice's spectrum (one-pole lowpass), fixed seed. */
juce::AudioBuffer<float> noiseBuffer (int channels, int samples, std::uint32_t seed = 99u)
{
    juce::AudioBuffer<float> b (channels, samples);
    std::uint32_t state = seed;
    float y = 0.0f;
    for (int i = 0; i < samples; ++i)
    {
        state = state * 1664525u + 1013904223u;
        y += 0.48f * ((static_cast<float> (state >> 8) / static_cast<float> (1u << 24) * 2.0f - 1.0f) - y);
        for (int ch = 0; ch < channels; ++ch)
            b.setSample (ch, i, 0.5f * y);
    }
    return b;
}

double rmsDb (const juce::AudioBuffer<float>& b, int ch, int from)
{
    return analog::dsp::gainToDb (b.getRMSLevel (ch, from, b.getNumSamples() - from), -200.0f);
}

double correlationOf (const juce::AudioBuffer<float>& b, int from)
{
    double lr = 0.0, ll = 0.0, rr = 0.0;
    for (int i = from; i < b.getNumSamples(); ++i)
    {
        const double l = b.getSample (0, i), r = b.getSample (1, i);
        lr += l * r;
        ll += l * l;
        rr += r * r;
    }
    return lr / std::sqrt (ll * rr + 1.0e-30);
}

void runAllTests()
{
    using namespace twintrack;

    runTest ("No latency, and mix 0 is the dry signal, bit for bit", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 0.0f);
        setParam (*p, params::voices, 1.0f);
        setParam (*p, params::detune, 50.0f);
        p->reset();
        check (p->getLatencySamples() == 0, "no latency");
        auto in = noiseBuffer (2, 48000);
        for (int i = 0; i < in.getNumSamples(); ++i)
            in.setSample (1, i, 0.3f * in.getSample (1, i)); // a stereo source stays as it is
        auto out = in;
        render (*p, out, 512);
        check (nullDb (in, out, 0, 0) < -140.0, "mix 0 must null against the input");
    });

    runTest ("Mix law: the lead stays at full level up to 50 %, then fades; 100 % is doubles only", []
    {
        const auto near = [] (float a, float b) { return std::abs (a - b) < 1.0e-6f; };
        check (near (TwinTrackProcessor::dryGainFor (0.35f), 1.0f) && near (TwinTrackProcessor::wetGainFor (0.35f), 0.7f), "35 %: lead 1, doubles 0.7");
        check (near (TwinTrackProcessor::dryGainFor (0.5f), 1.0f) && near (TwinTrackProcessor::wetGainFor (0.5f), 1.0f), "50 %: both at full level");
        check (near (TwinTrackProcessor::dryGainFor (1.0f), 0.0f) && near (TwinTrackProcessor::wetGainFor (1.0f), 1.0f), "100 %: doubles only");

        // At 100 % a click comes out only where the doubles are: nothing at the click itself.
        auto p = makeProcessor();
        setParam (*p, params::mix, 100.0f);
        p->reset();
        juce::AudioBuffer<float> audio (2, 9600);
        audio.clear();
        audio.setSample (0, 100, 1.0f);
        audio.setSample (1, 100, 1.0f);
        render (*p, audio, 512);
        float atClick = 0.0f;
        for (int i = 95; i < 105; ++i)
            atClick = juce::jmax (atClick, std::abs (audio.getSample (0, i)), std::abs (audio.getSample (1, i)));
        check (atClick < 1.0e-3f, "no dry click at 100 % mix, got " + juce::String (atClick));
        const int at = audio.findMinMax (0, 0, 9600).getEnd() > 0.1f ? 1 : 0;
        check (at == 1, "the doubles carry the click");
    });

    runTest ("The doubles widen a mono lead, and carry its level", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 100.0f);
        setParam (*p, params::lowCut, 20.0f);
        setParam (*p, params::highCut, 20000.0f);
        p->reset();
        auto in = noiseBuffer (2, 96000);
        auto out = in;
        render (*p, out, 512);
        const double c = correlationOf (out, 9600);
        const double l = rmsDb (out, 0, 9600) - rmsDb (in, 0, 9600);
        const double r = rmsDb (out, 1, 9600) - rmsDb (in, 1, 9600);
        std::printf ("    doubles only: correlation %.2f, level L %+.2f dB, R %+.2f dB\n", c, l, r);
        check (c < 0.4, "a mono lead becomes wide");
        check (std::abs (l) < 1.5 && std::abs (r) < 1.5, "doubles at the lead's level");
        check (p->getCorrelation() < 0.5f, "the phase meter reads wide");
    });

    runTest ("Mono check folds the output to mono", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 60.0f);
        setParam (*p, params::monoCheck, 1.0f);
        p->reset();
        auto audio = noiseBuffer (2, 48000);
        render (*p, audio, 512);
        float maxDiff = 0.0f;
        for (int i = 4800; i < audio.getNumSamples(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (audio.getSample (0, i) - audio.getSample (1, i)));
        check (maxDiff < 1.0e-6f, "left equals right with MONO on");
        check (p->getCorrelation() > 0.99f, "the phase meter reads mono");
    });

    runTest ("Detune knob sets the pitch of the doubles (measured on the output)", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 100.0f);
        setParam (*p, params::drift, 0.0f);
        setParam (*p, params::detune, 20.0f);
        p->reset();
        auto audio = sineBuffer (2, 48000 * 3, 1000.0, 0.3f);
        render (*p, audio, 512);
        const double down = 1000.0 * std::exp2 (-20.0 / 1200.0), up = 1000.0 * std::exp2 (20.0 / 1200.0);
        const double leftDown = amplitudeAt (audio, 0, 48000, 96000, down), leftUp = amplitudeAt (audio, 0, 48000, 96000, up);
        const double rightDown = amplitudeAt (audio, 1, 48000, 96000, down), rightUp = amplitudeAt (audio, 1, 48000, 96000, up);
        std::printf ("    left: %.3f at -20 ct, %.3f at +20 ct; right: %.3f / %.3f\n", leftDown, leftUp, rightDown, rightUp);
        check (leftDown > 10.0 * leftUp && rightUp > 10.0 * rightDown, "left double is lower, right double higher");
    });

    runTest ("Output gain adds its value", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 0.0f);
        setParam (*p, params::output, -6.0f);
        p->reset();
        auto audio = sineBuffer (2, 48000, 1000.0, 0.5f);
        render (*p, audio, 512);
        const double gain = analog::dsp::gainToDb (static_cast<float> (amplitudeAt (audio, 0, 24000, 24000, 1000.0) / 0.5), -200.0f);
        check (std::abs (gain + 6.0) < 0.02, "output -6 dB, got " + juce::String (gain, 3));
    });

    runTest ("Doubles meter reads the level of the doubles", []
    {
        auto p = makeProcessor();
        setParam (*p, params::width, 0.0f);
        setParam (*p, params::detune, 0.0f);
        setParam (*p, params::drift, 0.0f);
        setParam (*p, params::lowCut, 20.0f);
        p->reset();
        auto audio = sineBuffer (2, 96000, 1000.0, 0.17783f); // 0 VU
        render (*p, audio, 512);
        const float vu = analog::dsp::gainToDb (p->getDoublesVu()) - TwinTrackProcessor::vuReferenceDb;
        std::printf ("    0 VU lead: doubles read %+.2f VU\n", vu);
        check (vu > -4.0f && vu < 3.5f, "doubles meter near 0 VU");
    });

    runTest ("Presets load, differ, and start from the defaults", []
    {
        auto p = makeProcessor();
        check (p->getNumPrograms() == static_cast<int> (twintrack::presets::all().size()) && p->getNumPrograms() >= 6, "programs listed");
        p->setCurrentProgram (2); // Wide Hook
        check (juce::roundToInt (p->getState().getRawParameterValue (params::voices)->load()) == 1, "Wide Hook uses 4 voices");
        check (p->getProgramName (2) == "Wide Hook", "name");
        p->setCurrentProgram (5);
        check (juce::roundToInt (p->getState().getRawParameterValue (params::voices)->load()) == 0, "back to the default voices");
        check (p->getState().getRawParameterValue (params::mix)->load() < 30.0f, "Subtle Width mix");
        // Hosts re-send the current program when restoring a session: that must not reset anything.
        setParam (*p, params::mix, 77.0f);
        p->setCurrentProgram (5);
        check (std::abs (p->getState().getRawParameterValue (params::mix)->load() - 77.0f) < 0.6f, "re-sending the program keeps edits");

        for (int i = 0; i < p->getNumPrograms(); ++i)
        {
            p->setCurrentProgram (i);
            p->reset();
            auto audio = noiseBuffer (2, 24000);
            render (*p, audio, 512);
            check (allFinite (audio), "preset " + p->getProgramName (i) + " output finite");
            const double level = rmsDb (audio, 0, 4800) - rmsDb (noiseBuffer (2, 24000), 0, 4800);
            check (level > -6.0 && level < 6.0, "preset " + p->getProgramName (i) + " level " + juce::String (level, 1) + " dB");
        }
    });

    runTest ("Blocks larger than announced, odd block sizes and extreme settings stay finite", []
    {
        auto p = makeProcessor (256);
        setParam (*p, params::voices, 1.0f);
        setParam (*p, params::detune, 50.0f);
        setParam (*p, params::time, 60.0f);
        setParam (*p, params::drift, 100.0f);
        setParam (*p, params::mix, 100.0f);
        setParam (*p, params::output, 12.0f);

        for (int blockSize : { 4096, 1, 37, 1000 })
        {
            auto audio = sineBuffer (2, 48000, 55.0, 1.0f);
            render (*p, audio, blockSize);
            check (allFinite (audio), "output must stay finite for block size " + juce::String (blockSize));
            check (audio.getMagnitude (0, audio.getNumSamples()) < 10.0f, "output must stay bounded");
        }
    });

    runTest ("Layouts: mono to stereo spreads a mono track; mono and stereo work", []
    {
        {
            TwinTrackProcessor p;
            TwinTrackProcessor::BusesLayout layout;
            layout.inputBuses.add (juce::AudioChannelSet::stereo());
            layout.outputBuses.add (juce::AudioChannelSet::mono());
            check (! p.setBusesLayout (layout), "stereo in, mono out rejected");
        }
        {
            TwinTrackProcessor p;
            TwinTrackProcessor::BusesLayout layout;
            layout.inputBuses.add (juce::AudioChannelSet::mono());
            layout.outputBuses.add (juce::AudioChannelSet::stereo());
            check (p.setBusesLayout (layout), "mono in, stereo out accepted");
            setParam (p, params::mix, 100.0f);
            p.prepareToPlay (fs, 512);
            auto mono = noiseBuffer (1, 48000);
            juce::AudioBuffer<float> audio (2, 48000);
            audio.copyFrom (0, 0, mono, 0, 0, 48000);
            for (int i = 0; i < 48000; ++i)
                audio.setSample (1, i, 1000.0f); // garbage in the unused input channel must not leak
            render (p, audio, 512);
            check (allFinite (audio) && audio.getMagnitude (0, audio.getNumSamples()) < 2.0f, "the unused channel is ignored");
            check (correlationOf (audio, 9600) < 0.5, "a mono track comes out wide");
        }
        {
            TwinTrackProcessor p;
            TwinTrackProcessor::BusesLayout layout;
            layout.inputBuses.add (juce::AudioChannelSet::mono());
            layout.outputBuses.add (juce::AudioChannelSet::mono());
            check (p.setBusesLayout (layout), "mono accepted");
            p.prepareToPlay (fs, 512);
            auto audio = sineBuffer (1, 48000, 440.0, 0.5f);
            render (p, audio, 512);
            check (allFinite (audio), "mono output must be finite");
            check (audio.getMagnitude (0, 24000, 24000) > 0.1f, "mono output carries the signal");
        }
    });

    runTest ("State save and restore round-trips all parameters and the program", []
    {
        auto a = makeProcessor();
        a->setCurrentProgram (3);
        setParam (*a, params::voices, 1.0f);
        setParam (*a, params::detune, 17.3f);
        setParam (*a, params::time, 33.3f);
        setParam (*a, params::drift, 61.0f);
        setParam (*a, params::lowCut, 222.0f);
        setParam (*a, params::highCut, 7770.0f);
        setParam (*a, params::width, 44.0f);
        setParam (*a, params::mix, 61.0f);
        setParam (*a, params::output, -3.3f);
        setParam (*a, params::monoCheck, 1.0f);

        juce::MemoryBlock blob;
        a->getStateInformation (blob);

        auto b = makeProcessor();
        b->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
        check (b->getCurrentProgram() == 3, "program restored");

        for (auto* param : a->getParameters())
        {
            auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param);
            const float va = param->getValue();
            const float vb = b->getState().getParameter (withId->paramID)->getValue();
            check (std::abs (va - vb) < 1.0e-6f, "parameter " + withId->paramID + " not restored");
        }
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
                check (std::abs (param->getValue() - original) < 1.0e-4f,
                       "parameter " + withId->paramID + " not restored after an in-between value");
            }
        }
    });

    runTest ("GUI: every rendered asset the layout needs is embedded", []
    {
        // A missing image silently falls back to the plain vector look, so check them here.
        TwinTrackProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* twinEditor = dynamic_cast<TwinTrackEditor*> (editor.get());
        check (twinEditor != nullptr, "editor type");
        twinEditor->setSize (TwinTrackEditor::baseWidth, TwinTrackEditor::baseHeight);
        const auto layout = twinEditor->describeLayout();

        const auto image = [] (const juce::String& name)
        { return analog::gui::console::ConsoleLookAndFeel::loadImage (name.toRawUTF8()); };

        for (const auto& b : *layout["buttons"].getArray())
        {
            const auto rect = b["rect"];
            for (const auto* state : { "on", "off" })
                check (image ("button_" + rect[2].toString() + "x" + rect[3].toString() + "_" + state + "_png").isValid(),
                       "missing switch image for " + b["id"].toString());
        }

        for (const auto* name : { "panel_jpg", "paint_wear_png" })
            check (image (name).isValid(), juce::String ("missing asset ") + name);
        int fontSize = 0;
        check (BinaryData::getNamedResource ("DejaVuSansCondensedBold_ttf", fontSize) != nullptr, "missing panel typeface");

        const auto panel = image ("panel_jpg");
        check (panel.getWidth() == 2 * TwinTrackEditor::baseWidth && panel.getHeight() == 2 * TwinTrackEditor::baseHeight,
               "panel must be rendered at 2x the base size");

        for (const auto& knob : *layout["knobs"].getArray())
        {
            const auto style = knob["style"].toString();
            const auto colour = image ("knob_" + style + "_jpg");
            const auto alpha = image ("knob_" + style + "_alpha_png");
            check (colour.isValid() && alpha.isValid(), "missing filmstrip for knob style " + style);
            check (alpha.getWidth() == colour.getWidth() && alpha.getHeight() == colour.getWidth(),
                   "filmstrip " + style + ": alpha must be one frame of the strip's width");
            check (colour.getHeight() == colour.getWidth() * analog::gui::console::KnobGeometry::numFrames,
                   "filmstrip " + style + " must have one square frame per step");
        }
    });

    runTest ("GUI: the voice switches work as a radio group, the preset strip follows the host", []
    {
        TwinTrackProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* two = dynamic_cast<juce::Button*> (editor->findChildWithID ("voices2"));
        auto* four = dynamic_cast<juce::Button*> (editor->findChildWithID ("voices4"));
        check (two != nullptr && four != nullptr, "both switches exist");
        check (two->getToggleState() && ! four->getToggleState(), "2 voices lit by default");
        four->onClick(); // what a click does (triggerClick() would be asynchronous)
        check (juce::roundToInt (p.getState().getRawParameterValue (params::voices)->load()) == 1, "clicking 4 selects 4 voices");
        check (! two->getToggleState() && four->getToggleState(), "only 4 is lit");
        setParam (p, params::voices, 0.0f);
        check (two->getToggleState() && ! four->getToggleState(), "host automation lights 2");

        auto* box = dynamic_cast<juce::ComboBox*> (editor->findChildWithID ("preset"));
        check (box != nullptr && box->getNumItems() == p.getNumPrograms(), "preset strip lists the programs");
        box->setSelectedId (4, juce::sendNotificationSync);
        check (p.getCurrentProgram() == 3, "choosing a preset loads it");
    });

    runTest ("GUI: paints at the smallest and largest size", []
    {
        TwinTrackProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (TwinTrackEditor::baseWidth * scale), juce::roundToInt (TwinTrackEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    TwinTrackProcessor p;
    p.prepareToPlay (fs, 512);

    // A vocal-like signal, so the meter needles are not resting.
    setParam (p, twintrack::params::mix, 45.0f);
    std::uint32_t seed = 1;
    const auto music = [&seed] (int samples)
    {
        auto b = noiseBuffer (2, samples, ++seed);
        b.applyGain (0.5f);
        return b;
    };
    auto audio = music (9600);
    render (p, audio, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    editor->setSize (editor->getWidth(), editor->getHeight());

    // Keep feeding audio while the message loop runs, so the meter timer moves the needle.
    struct Feeder : juce::Timer
    {
        std::function<void()> onTick;
        int ticks = 0;
        void timerCallback() override
        {
            onTick();
            if (++ticks == 40)
            {
                stopTimer();
                juce::MessageManager::getInstance()->stopDispatchLoop();
            }
        }
    } feeder;
    feeder.onTick = [&] { auto block = music (768); render (p, block, 512); };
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
        // Layout and panel theme for tools/gui-render/flow_assets.py, at the editor's base size.
        TwinTrackProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* twinEditor = dynamic_cast<TwinTrackEditor*> (editor.get());
        twinEditor->setSize (TwinTrackEditor::baseWidth, TwinTrackEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (twinEditor->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
