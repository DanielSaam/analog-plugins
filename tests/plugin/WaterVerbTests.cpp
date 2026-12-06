// Integration tests for the WaterVerb processor: renders audio offline through the
// real AudioProcessor (parameters, type switch, ducking, dry/wet) and measures the result.
// Optionally renders the editor to a PNG:  WaterVerbTests --snapshot out.png

#include "../../plugins/WaterVerb/Source/Parameters.h"
#include "../../plugins/WaterVerb/Source/PluginEditor.h"
#include "../../plugins/WaterVerb/Source/PluginProcessor.h"

#include <analog/dsp/Math.h>

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>
#include <functional>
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

void setParam (WaterVerbProcessor& p, const char* id, float plainValue)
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
void render (WaterVerbProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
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

std::unique_ptr<WaterVerbProcessor> makeProcessor (int blockSize = 512)
{
    auto p = std::make_unique<WaterVerbProcessor>();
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

/** Neutral reverb: no pre-delay, send EQ and damping open, clean driver, wet only. */
void makeNeutral (WaterVerbProcessor& p)
{
    using namespace waterverb;
    setParam (p, params::preDelay, 0.0f);
    setParam (p, params::lowCut, 20.0f);
    setParam (p, params::highCut, 20000.0f);
    setParam (p, params::damping, 20000.0f);
    setParam (p, params::modulation, 0.0f);
    setParam (p, params::drive, 0.0f);
    setParam (p, params::mix, 100.0f);
}

juce::AudioBuffer<float> impulseBuffer (int channels, int samples, float amplitude = 0.5f)
{
    juce::AudioBuffer<float> b (channels, samples);
    b.clear();
    for (int ch = 0; ch < channels; ++ch)
        b.setSample (ch, 0, amplitude);
    return b;
}

/** RT60 from Schroeder's backward integration, fitted between -5 and -35 dB. */
double rt60 (const juce::AudioBuffer<float>& b)
{
    std::vector<double> energy (static_cast<size_t> (b.getNumSamples()));
    double sum = 0.0;
    for (int i = b.getNumSamples(); i-- > 0;)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            sum += static_cast<double> (b.getSample (ch, i)) * b.getSample (ch, i);
        energy[static_cast<size_t> (i)] = sum;
    }
    const auto timeAt = [&] (double db)
    {
        for (size_t i = 0; i < energy.size(); ++i)
            if (energy[i] < sum * std::pow (10.0, db / 10.0))
                return static_cast<double> (i) / fs;
        return static_cast<double> (energy.size()) / fs;
    };
    return 2.0 * (timeAt (-35.0) - timeAt (-5.0));
}

void runAllTests()
{
    using namespace waterverb;

    runTest ("Decay sets the reverb time of plate and spring", []
    {
        for (const auto& [type, decay] : { std::pair { 0.0f, 1.0f }, std::pair { 0.0f, 4.0f }, std::pair { 1.0f, 2.0f } })
        {
            auto p = makeProcessor();
            makeNeutral (*p);
            setParam (*p, params::type, type);
            setParam (*p, params::decay, decay);
            setParam (*p, params::lowCut, 800.0f);  // keep the measurement in the mids, where the spring's decay is set
            setParam (*p, params::highCut, 1200.0f);
            p->reset();
            auto audio = impulseBuffer (2, static_cast<int> (fs * (decay * 1.6 + 1.0)));
            render (*p, audio, 512);
            const double measured = rt60 (audio);
            std::printf ("    %s %.1f s -> RT60 %.2f s\n", type > 0.5f ? "spring" : "plate", decay, measured);
            check (std::abs (measured - decay) < 0.2 * decay, "RT60 must follow the decay knob");
        }
    });

    runTest ("Pre-delay holds the reverb back", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        setParam (*p, params::preDelay, 100.0f);
        p->reset();
        auto audio = impulseBuffer (2, 24000);
        render (*p, audio, 512);
        check (audio.getMagnitude (0, 1, 4800) < 1.0e-6f, "nothing within the first 100 ms");
        check (audio.getMagnitude (0, 4800, 4800) > 1.0e-3f, "the reverb after it");
    });

    runTest ("Switching the type crossfades without a click", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        setParam (*p, params::mix, 50.0f);
        auto audio = sineBuffer (2, 96256, 220.0, 0.3f); // whole blocks
        juce::MidiBuffer midi;
        float maxStep = 0.0f, maxStepBefore = 0.0f;
        float last = 0.0f;
        for (int start = 0; start < audio.getNumSamples(); start += 512)
        {
            if (start == 48128)
                setParam (*p, params::type, 1.0f);
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), 2, start, 512);
            p->processBlock (view, midi);
            for (int i = 0; i < 512; ++i)
            {
                const float step = std::abs (view.getSample (0, i) - last);
                last = view.getSample (0, i);
                if (start + i > 24000)
                    (start < 48128 ? maxStepBefore : maxStep) = juce::jmax (start < 48128 ? maxStepBefore : maxStep, step);
            }
        }
        std::printf ("    largest sample step: before %.4f, around the switch %.4f\n", maxStepBefore, maxStep);
        check (maxStep < 1.5f * maxStepBefore, "no jump when the type changes");
    });

    runTest ("Mix 0 passes the dry signal untouched (no latency)", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 0.0f);
        setParam (*p, params::decay, 10.0f);
        setParam (*p, params::drive, 100.0f);
        p->reset();
        check (p->getLatencySamples() == 0, "no latency");
        const auto in = sineBuffer (2, 48000, 997.0, 0.5f);
        auto out = in;
        render (*p, out, 512);
        check (nullDb (in, out, 0, 0) < -140.0, "mix 0 must null against the input");
    });

    runTest ("Mix: dry stays at full level up to 50 %, the reverb at full level from 50 %", []
    {
        const auto run = [] (float mixPercent)
        {
            auto p = makeProcessor();
            makeNeutral (*p);
            setParam (*p, params::mix, mixPercent);
            p->reset();
            auto audio = impulseBuffer (2, 48000);
            render (*p, audio, 512);
            return std::pair { audio.getSample (0, 0), audio.getRMSLevel (0, 4800, 24000) };
        };
        const auto [dry100, wet100] = run (100.0f);
        const auto [dry50, wet50] = run (50.0f);
        const auto [dry25, wet25] = run (25.0f);
        check (std::abs (dry100) < 1.0e-6f && std::abs (dry50 - 0.5f) < 1.0e-6f && std::abs (dry25 - 0.5f) < 1.0e-6f,
               "dry: 0 at 100 %, full at 50 % and 25 %");
        check (std::abs (wet50 / wet100 - 1.0f) < 0.01f, "reverb at full level at 50 %");
        check (std::abs (wet25 / wet100 - 0.5f) < 0.01f, "reverb at half level at 25 %");
    });

    runTest ("Output gain adds its value", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 0.0f);
        setParam (*p, params::output, -6.0f);
        p->reset();
        const auto in = sineBuffer (2, 24000, 1000.0, 0.5f);
        auto out = in;
        render (*p, out, 512);
        const double gain = analog::dsp::gainToDb (static_cast<float> (amplitudeAt (out, 0, 12000, 12000, 1000.0) / 0.5));
        check (std::abs (gain + 6.0) < 0.02, "output -6 dB, got " + juce::String (gain, 3));
    });

    runTest ("Ducking pulls the reverb down while the vocal is loud", []
    {
        const auto wetLevel = [] (float duckAmount)
        {
            auto p = makeProcessor();
            makeNeutral (*p);
            setParam (*p, params::duck, duckAmount);
            p->reset();
            // A steady loud "vocal": the reverb overlaps it, so it is ducked.
            auto audio = sineBuffer (2, 48000, 1000.0, 0.5f);
            render (*p, audio, 512);
            return amplitudeAt (audio, 0, 36000, 12000, 1000.0);
        };
        const double open = wetLevel (0.0f), ducked = wetLevel (100.0f);
        std::printf ("    wet with duck 0: %.3f, with duck 100: %.3f\n", open, ducked);
        check (analog::dsp::gainToDb (static_cast<float> (ducked / open)) < -20.0f, "full duck must take the reverb down by >20 dB");
    });

    runTest ("Driver meter reads the level into the tank", []
    {
        auto p = makeProcessor();
        makeNeutral (*p);
        setParam (*p, params::lowCut, 20.0f);
        auto audio = sineBuffer (2, 96000, 1000.0, 0.1259f * 1.4142f); // -18 dBFS RMS
        render (*p, audio, 512);
        const float vu = analog::dsp::gainToDb (p->getDriveVu()) - WaterVerbProcessor::vuReferenceDb;
        check (std::abs (vu) < 0.5f, "a -18 dBFS RMS sine reads 0 VU, got " + juce::String (vu, 2));
    });

    runTest ("Blocks larger than announced, odd block sizes and extreme settings stay finite", []
    {
        auto p = makeProcessor (256);
        setParam (*p, params::decay, 10.0f);
        setParam (*p, params::drive, 100.0f);
        setParam (*p, params::modulation, 100.0f);
        setParam (*p, params::damping, 20000.0f);
        setParam (*p, params::preDelay, 0.0f);

        for (int blockSize : { 4096, 1, 37, 1000 })
        {
            auto audio = sineBuffer (2, 48000, 220.0, 1.0f);
            render (*p, audio, blockSize);
            check (allFinite (audio), "output must stay finite for block size " + juce::String (blockSize));
            check (audio.getMagnitude (0, audio.getNumSamples()) < 4.0f, "output must stay bounded");
        }
    });

    runTest ("Mono and mono-to-stereo layouts work", []
    {
        for (const auto& in : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
        {
            WaterVerbProcessor p;
            WaterVerbProcessor::BusesLayout layout;
            layout.inputBuses.add (in);
            layout.outputBuses.add (in == juce::AudioChannelSet::mono() ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono());
            const bool expectOk = in == juce::AudioChannelSet::mono();
            check (p.setBusesLayout (layout) == expectOk, "layout " + in.getDescription());
        }

        WaterVerbProcessor p;
        WaterVerbProcessor::BusesLayout monoToStereo;
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono());
        monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (monoToStereo);
        setParam (p, waterverb::params::mix, 100.0f);
        p.prepareToPlay (fs, 512);
        auto audio = sineBuffer (2, 48000, 440.0, 0.5f);
        audio.clear (1, 0, audio.getNumSamples()); // the host leaves the second channel empty
        render (p, audio, 512);
        check (allFinite (audio), "mono-to-stereo output must be finite");
        check (audio.getMagnitude (1, 0, audio.getNumSamples()) > 0.05f, "the reverb must reach the right side");
        check (std::abs (audio.getSample (0, 30000) - audio.getSample (1, 30000)) > 1.0e-4f, "and be stereo");
    });

    runTest ("State save and restore round-trips all parameters", []
    {
        auto a = makeProcessor();
        setParam (*a, params::type, 1.0f);
        setParam (*a, params::preDelay, 77.0f);
        setParam (*a, params::decay, 3.3f);
        setParam (*a, params::damping, 4440.0f);
        setParam (*a, params::lowCut, 333.0f);
        setParam (*a, params::width, 42.0f);
        setParam (*a, params::duck, 42.0f);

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
        WaterVerbProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* tankEditor = dynamic_cast<WaterVerbEditor*> (editor.get());
        check (tankEditor != nullptr, "editor type");
        tankEditor->setSize (WaterVerbEditor::baseWidth, WaterVerbEditor::baseHeight);
        const auto layout = tankEditor->describeLayout();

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
        check (panel.getWidth() == 2 * WaterVerbEditor::baseWidth && panel.getHeight() == 2 * WaterVerbEditor::baseHeight,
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

    runTest ("GUI: the type switches work as a radio pair", []
    {
        WaterVerbProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* plateButton = dynamic_cast<juce::Button*> (editor->findChildWithID ("typePlate"));
        auto* springButton = dynamic_cast<juce::Button*> (editor->findChildWithID ("typeSpring"));
        check (plateButton != nullptr && springButton != nullptr, "both switches exist");
        check (plateButton->getToggleState() && ! springButton->getToggleState(), "plate is lit by default");
        springButton->onClick(); // what a click does (triggerClick() would be asynchronous)
        check (p.getState().getRawParameterValue (params::type)->load() > 0.5f, "clicking SPRING selects the spring");
        check (! plateButton->getToggleState() && springButton->getToggleState(), "only SPRING is lit");
        springButton->onClick(); // what a click does (triggerClick() would be asynchronous)
        check (springButton->getToggleState(), "clicking the lit switch again keeps it");
        setParam (p, params::type, 0.0f);
        check (plateButton->getToggleState() && ! springButton->getToggleState(), "host automation lights PLATE again");
    });

    runTest ("GUI: paints at the smallest and largest size", []
    {
        WaterVerbProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (WaterVerbEditor::baseWidth * scale), juce::roundToInt (WaterVerbEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    WaterVerbProcessor p;
    p.prepareToPlay (fs, 512);

    // Some level into the tank so the meter needle is not resting.
    auto audio = sineBuffer (2, 9600, 220.0, 0.2f);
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
    feeder.onTick = [&] { auto block = sineBuffer (2, 768, 220.0, 0.2f); render (p, block, 512); };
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
        WaterVerbProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* tankEditor = dynamic_cast<WaterVerbEditor*> (editor.get());
        tankEditor->setSize (WaterVerbEditor::baseWidth, WaterVerbEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (tankEditor->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
