// Integration tests for the BusComp processor: renders audio offline through the
// real AudioProcessor (oversampling, dry/wet, parameters) and measures the result.
// Optionally renders the editor to a PNG:  BusCompTests --snapshot out.png

#include "../../plugins/BusComp/Source/Parameters.h"
#include "../../plugins/BusComp/Source/PluginEditor.h"
#include "../../plugins/BusComp/Source/PluginProcessor.h"

#include <analog/dsp/Math.h>

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>
#include <functional>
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

void setParam (BusCompProcessor& p, const char* id, float plainValue)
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
void render (BusCompProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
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

std::unique_ptr<BusCompProcessor> makeProcessor (int blockSize = 512)
{
    auto p = std::make_unique<BusCompProcessor>();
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

void runAllTests()
{
    using namespace buscomp;

    runTest ("Latency is reported and dry path at mix 0 nulls perfectly", []
    {
        auto p = makeProcessor();
        setParam (*p, params::threshold, -40.0f);
        setParam (*p, params::drive, 100.0f);
        setParam (*p, params::mix, 0.0f);
        p->prepareToPlay (fs, 512); // start with settled smoothers

        const auto in = sineBuffer (2, 48000, 997.0, 0.5f);
        auto out = in;
        render (*p, out, 512);

        const int latency = p->getLatencySamples();
        std::printf ("    latency %d samples, null %.1f dB\n", latency, nullDb (in, out, latency, 4800));
        check (latency > 0, "oversampling latency must be reported");
        check (nullDb (in, out, latency, 4800) < -120.0, "mix 0 must null against the delayed input");
    });

    runTest ("Below threshold with drive 0 the wet path is transparent and latency-aligned", []
    {
        auto p = makeProcessor();
        setParam (*p, params::threshold, 0.0f);
        p->prepareToPlay (fs, 512);

        const auto in = sineBuffer (2, 48000, 1000.0, 0.1f); // -20 dBFS
        auto out = in;
        render (*p, out, 512);

        const double nd = nullDb (in, out, p->getLatencySamples(), 4800);
        std::printf ("    null %.1f dB\n", nd);
        check (nd < -60.0, "wet path must match the delayed input (oversampling filters only)");
    });

    runTest ("4:1 at 20 dB over threshold gives about 15 dB of gain reduction", []
    {
        auto p = makeProcessor();
        setParam (*p, params::threshold, -20.0f);
        setParam (*p, params::ratio, 2.0f);   // 4:1
        setParam (*p, params::attack, 3.0f);  // 3 ms
        setParam (*p, params::release, 0.0f); // 0.1 s
        p->prepareToPlay (fs, 512);

        const auto in = sineBuffer (2, 48000, 1000.0, 1.0f);
        auto out = in;
        render (*p, out, 512);

        const double gr = analog::dsp::gainToDb (static_cast<float> (amplitudeAt (out, 0, 24000, 24000, 1000.0)));
        std::printf ("    measured gain %.2f dB\n", gr);
        check (std::abs (gr + 15.0) < 1.0, "gain should be about -15 dB");
        check (p->getGainReductionDb() > 14.0f, "meter must report the gain reduction");
    });

    runTest ("Makeup gain adds exactly its value", []
    {
        auto p = makeProcessor();
        setParam (*p, params::threshold, 0.0f);
        setParam (*p, params::makeup, 6.0f);
        p->prepareToPlay (fs, 512);

        const auto in = sineBuffer (2, 24000, 1000.0, 0.1f);
        auto out = in;
        render (*p, out, 512);

        const double gain = analog::dsp::gainToDb (static_cast<float> (amplitudeAt (out, 1, 12000, 12000, 1000.0) / 0.1));
        check (std::abs (gain - 6.0) < 0.05, "makeup should be +6 dB, got " + juce::String (gain, 3));
    });

    runTest ("Blocks larger than announced and odd block sizes are handled", []
    {
        auto p = makeProcessor (256);
        setParam (*p, params::drive, 70.0f);
        setParam (*p, params::threshold, -30.0f);

        for (int blockSize : { 4096, 1, 37, 1000 })
        {
            auto audio = sineBuffer (2, 9000, 220.0, 0.9f);
            render (*p, audio, blockSize);
            check (allFinite (audio), "output must stay finite for block size " + juce::String (blockSize));
            check (audio.getMagnitude (0, audio.getNumSamples()) > 0.01f, "output must not be silent");
        }
    });

    runTest ("Mono layout works", []
    {
        BusCompProcessor p;
        BusCompProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        check (p.setBusesLayout (mono), "mono layout must be accepted");

        p.prepareToPlay (fs, 512);
        auto audio = sineBuffer (1, 4800, 440.0, 0.8f);
        render (p, audio, 512);
        check (allFinite (audio), "mono output must be finite");
    });

    runTest ("State save and restore round-trips all parameters", []
    {
        auto a = makeProcessor();
        setParam (*a, params::threshold, -17.3f);
        setParam (*a, params::ratio, 3.0f);
        setParam (*a, params::release, 4.0f);
        setParam (*a, params::sidechainHpf, 2.0f);
        setParam (*a, params::drive, 42.0f);
        setParam (*a, params::mix, 63.0f);

        juce::MemoryBlock blob;
        a->getStateInformation (blob);

        auto b = makeProcessor();
        b->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));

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

        // A host may send any normalised value, also between the steps of a bool or choice.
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
        BusCompProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* busEditor = dynamic_cast<BusCompEditor*> (editor.get());
        check (busEditor != nullptr, "editor type");
        busEditor->setSize (BusCompEditor::baseWidth, BusCompEditor::baseHeight);
        const auto layout = busEditor->describeLayout();

        const auto image = [] (const juce::String& name)
        { return analog::gui::console::ConsoleLookAndFeel::loadImage (name.toRawUTF8()); };

        for (const auto* name : { "panel_jpg", "paint_wear_png" })
            check (image (name).isValid(), juce::String ("missing asset ") + name);
        int fontSize = 0;
        check (BinaryData::getNamedResource ("DejaVuSansCondensedBold_ttf", fontSize) != nullptr, "missing panel typeface");

        const auto panel = image ("panel_jpg");
        check (panel.getWidth() == 2 * BusCompEditor::baseWidth && panel.getHeight() == 2 * BusCompEditor::baseHeight,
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

    runTest ("GUI: paints at the smallest and largest size", []
    {
        BusCompProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (BusCompEditor::baseWidth * scale), juce::roundToInt (BusCompEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    BusCompProcessor p;
    p.prepareToPlay (fs, 512);

    // Push some gain reduction so the meter needle is not resting at 0.
    setParam (p, buscomp::params::threshold, -24.0f);
    setParam (p, buscomp::params::drive, 35.0f);
    setParam (p, buscomp::params::mix, 80.0f);
    auto audio = sineBuffer (2, 9600, 100.0, 0.9f);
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
    feeder.onTick = [&] { auto block = sineBuffer (2, 768, 100.0, 0.9f); render (p, block, 512); };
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
        BusCompProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* busEditor = dynamic_cast<BusCompEditor*> (editor.get());
        busEditor->setSize (BusCompEditor::baseWidth, BusCompEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (busEditor->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
