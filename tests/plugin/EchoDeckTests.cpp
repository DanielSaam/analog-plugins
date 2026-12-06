// Integration tests for the EchoDeck processor: renders audio offline through the
// real AudioProcessor (parameters, tempo sync, ducking, dry/wet) and measures the result.
// Optionally renders the editor to a PNG:  EchoDeckTests --snapshot out.png

#include "../../plugins/EchoDeck/Source/Parameters.h"
#include "../../plugins/EchoDeck/Source/PluginEditor.h"
#include "../../plugins/EchoDeck/Source/PluginProcessor.h"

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

void setParam (EchoDeckProcessor& p, const char* id, float plainValue)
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
void render (EchoDeckProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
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

std::unique_ptr<EchoDeckProcessor> makeProcessor (int blockSize = 512)
{
    auto p = std::make_unique<EchoDeckProcessor>();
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

/** A host play head that reports a fixed tempo. */
struct FixedTempo : juce::AudioPlayHead
{
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        return info;
    }
};

/** Clean echo: no colour, no motion, tone wide open, wet only. */
void makeClean (EchoDeckProcessor& p)
{
    using namespace echodeck;
    setParam (p, params::drive, 0.0f);
    setParam (p, params::wow, 0.0f);
    setParam (p, params::flutter, 0.0f);
    setParam (p, params::lowCut, 20.0f);
    setParam (p, params::highCut, 20000.0f);
    setParam (p, params::feedback, 0.0f);
    setParam (p, params::mix, 100.0f);
}

juce::AudioBuffer<float> impulseBuffer (int channels, int samples)
{
    juce::AudioBuffer<float> b (channels, samples);
    b.clear();
    for (int ch = 0; ch < channels; ++ch)
        b.setSample (ch, 0, 1.0f);
    return b;
}

int firstEchoAt (const juce::AudioBuffer<float>& b, int ch)
{
    int best = 0;
    for (int i = 1; i < b.getNumSamples(); ++i)
        if (std::abs (b.getSample (ch, i)) > std::abs (b.getSample (ch, best)))
            best = i;
    return best;
}

void runAllTests()
{
    using namespace echodeck;

    runTest ("Tempo sync: the note value follows the host tempo", []
    {
        for (const auto& [bpm, division, expectedMs] : { std::tuple { 120.0, 8, 500.0 },   // 1/4
                                                         std::tuple { 90.0, 6, 500.0 },     // 1/8 dotted
                                                         std::tuple { 140.0, 4, 142.857 },  // 1/8 triplet
                                                         std::tuple { 60.0, 13, 4000.0 } }) // 1/1
        {
            FixedTempo head;
            head.bpm = bpm;
            auto p = makeProcessor();
            p->setPlayHead (&head);
            makeClean (*p);
            setParam (*p, params::sync, 1.0f);
            setParam (*p, params::division, static_cast<float> (division));
            juce::AudioBuffer<float> silence (2, 512);
            silence.clear();
            render (*p, silence, 512);
            p->reset(); // start the tape at the new time

            auto audio = impulseBuffer (2, static_cast<int> (fs * 4.5));
            render (*p, audio, 512);
            const double expected = expectedMs * 0.001 * fs;
            check (std::abs (p->getTargetDelayMs() - expectedMs) < 0.01, "target time at " + juce::String (bpm) + " bpm");
            check (std::abs (firstEchoAt (audio, 0) - expected) <= 1.5,
                   "echo at " + juce::String (firstEchoAt (audio, 0)) + ", expected " + juce::String (expected));
        }
    });

    runTest ("Free time is used when sync is off, and without a host tempo sync falls back to 120 bpm", []
    {
        auto p = makeProcessor();
        makeClean (*p);
        setParam (*p, params::sync, 0.0f);
        setParam (*p, params::time, 250.0f);
        p->reset();
        auto audio = impulseBuffer (2, 24000);
        render (*p, audio, 512);
        check (std::abs (firstEchoAt (audio, 1) - 12000) <= 1, "free time 250 ms");

        auto q = makeProcessor();
        makeClean (*q);
        setParam (*q, params::sync, 1.0f);
        setParam (*q, params::division, 8.0f); // 1/4 at 120 bpm
        juce::AudioBuffer<float> silence (2, 512);
        silence.clear();
        render (*q, silence, 512);
        check (std::abs (q->getTargetDelayMs() - 500.0f) < 0.01f, "fallback tempo");
    });

    runTest ("Mix 0 passes the dry signal untouched (no latency)", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 0.0f);
        setParam (*p, params::feedback, 90.0f);
        setParam (*p, params::drive, 100.0f);
        p->reset();
        check (p->getLatencySamples() == 0, "no latency");
        const auto in = sineBuffer (2, 48000, 997.0, 0.5f);
        auto out = in;
        render (*p, out, 512);
        check (nullDb (in, out, 0, 0) < -140.0, "mix 0 must null against the input");
    });

    runTest ("Mix: dry stays at full level up to 50 %, echoes at full level from 50 %", []
    {
        const auto run = [] (float mixPercent)
        {
            auto p = makeProcessor();
            makeClean (*p);
            setParam (*p, params::sync, 0.0f);
            setParam (*p, params::time, 100.0f);
            setParam (*p, params::mix, mixPercent);
            p->reset();
            auto audio = impulseBuffer (2, 9600);
            render (*p, audio, 512);
            return std::pair { audio.getSample (0, 0), audio.getMagnitude (0, 4700, 200) };
        };
        const auto [dry100, echo100] = run (100.0f);
        const auto [dry50, echo50] = run (50.0f);
        const auto [dry25, echo25] = run (25.0f);
        check (std::abs (dry100) < 1.0e-6f && std::abs (dry50 - 1.0f) < 1.0e-6f && std::abs (dry25 - 1.0f) < 1.0e-6f,
               "dry: 0 at 100 %, full at 50 % and 25 %");
        check (std::abs (echo50 / echo100 - 1.0f) < 0.01f, "echo at full level at 50 %");
        check (std::abs (echo25 / echo100 - 0.5f) < 0.01f, "echo at half level at 25 %");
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

    runTest ("Ducking pulls the echoes down while the vocal is loud", []
    {
        const auto echoLevel = [] (float duckAmount)
        {
            auto p = makeProcessor();
            makeClean (*p);
            setParam (*p, params::sync, 0.0f);
            setParam (*p, params::time, 300.0f);
            setParam (*p, params::feedback, 50.0f);
            setParam (*p, params::duck, duckAmount);
            p->reset();
            // A steady loud "vocal": its echoes overlap it, so they are ducked.
            auto audio = sineBuffer (2, 48000, 1000.0, 0.5f);
            render (*p, audio, 512);
            return amplitudeAt (audio, 0, 36000, 12000, 1000.0);
        };
        const double open = echoLevel (0.0f), ducked = echoLevel (100.0f);
        std::printf ("    wet with duck 0: %.3f, with duck 100: %.3f\n", open, ducked);
        check (analog::dsp::gainToDb (static_cast<float> (ducked / open)) < -20.0f, "full duck must take the echoes down by >20 dB");
    });

    runTest ("Tape meter reads the record level", []
    {
        auto p = makeProcessor();
        makeClean (*p);
        auto audio = sineBuffer (2, 96000, 1000.0, 0.1259f * 1.4142f); // -18 dBFS RMS
        render (*p, audio, 512);
        const float vu = analog::dsp::gainToDb (p->getTapeVu()) - EchoDeckProcessor::vuReferenceDb;
        check (std::abs (vu) < 0.5f, "a -18 dBFS RMS sine reads 0 VU, got " + juce::String (vu, 2));
    });

    runTest ("Blocks larger than announced, odd block sizes and extreme settings stay finite", []
    {
        auto p = makeProcessor (256);
        setParam (*p, params::feedback, 110.0f);
        setParam (*p, params::drive, 100.0f);
        setParam (*p, params::wow, 100.0f);
        setParam (*p, params::flutter, 100.0f);
        setParam (*p, params::sync, 0.0f);
        setParam (*p, params::time, 10.0f);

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
            EchoDeckProcessor p;
            EchoDeckProcessor::BusesLayout layout;
            layout.inputBuses.add (in);
            layout.outputBuses.add (in == juce::AudioChannelSet::mono() ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono());
            const bool expectOk = in == juce::AudioChannelSet::mono();
            check (p.setBusesLayout (layout) == expectOk, "layout " + in.getDescription());
        }

        EchoDeckProcessor p;
        EchoDeckProcessor::BusesLayout monoToStereo;
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono());
        monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (monoToStereo);
        setParam (p, echodeck::params::pingPong, 1.0f);
        setParam (p, echodeck::params::mix, 100.0f);
        p.prepareToPlay (fs, 512);
        auto audio = sineBuffer (2, 48000, 440.0, 0.5f);
        audio.clear (1, 0, audio.getNumSamples()); // the host leaves the second channel empty
        render (p, audio, 512);
        check (allFinite (audio), "mono-to-stereo output must be finite");
        check (audio.getMagnitude (1, 0, audio.getNumSamples()) > 0.05f, "ping-pong must reach the right side");
    });

    runTest ("State save and restore round-trips all parameters", []
    {
        auto a = makeProcessor();
        setParam (*a, params::time, 777.0f);
        setParam (*a, params::sync, 0.0f);
        setParam (*a, params::division, 3.0f);
        setParam (*a, params::feedback, 87.5f);
        setParam (*a, params::pingPong, 1.0f);
        setParam (*a, params::lowCut, 333.0f);
        setParam (*a, params::duck, 42.0f);
        setParam (*a, params::send, 0.0f);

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
        EchoDeckProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* deckEditor = dynamic_cast<EchoDeckEditor*> (editor.get());
        check (deckEditor != nullptr, "editor type");
        deckEditor->setSize (EchoDeckEditor::baseWidth, EchoDeckEditor::baseHeight);
        const auto layout = deckEditor->describeLayout();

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
        check (panel.getWidth() == 2 * EchoDeckEditor::baseWidth && panel.getHeight() == 2 * EchoDeckEditor::baseHeight,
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
        EchoDeckProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (EchoDeckEditor::baseWidth * scale), juce::roundToInt (EchoDeckEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    EchoDeckProcessor p;
    p.prepareToPlay (fs, 512);

    // Some tape level so the meter needle is not resting.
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
        EchoDeckProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* deckEditor = dynamic_cast<EchoDeckEditor*> (editor.get());
        deckEditor->setSize (EchoDeckEditor::baseWidth, EchoDeckEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (deckEditor->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
