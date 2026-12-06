// Integration tests for FlowVocalStrip: renders audio through the real processor
// (4x oversampled chain, crossfaded bypasses, presets) and measures the result.
// Optionally renders the editor:  FlowVocalStripTests --snapshot out.png

#include "../../plugins/FlowVocalStrip/Source/Parameters.h"
#include "../../plugins/FlowVocalStrip/Source/PluginEditor.h"
#include "../../plugins/FlowVocalStrip/Source/PluginProcessor.h"
#include "../../plugins/FlowVocalStrip/Source/Presets.h"

#include <analog/dsp/Math.h>

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>
#include <functional>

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

void setParam (FlowVocalStripProcessor& p, const char* id, float plainValue)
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

/** Vocal-like test signal: 180 Hz buzz with harmonics, syllable envelope, and "s" bursts of noise. */
juce::AudioBuffer<float> vocalLike (int samples)
{
    juce::AudioBuffer<float> b (2, samples);
    juce::Random rng (42);
    for (int i = 0; i < samples; ++i)
    {
        const double t = i / fs;
        const double syllable = 0.5 + 0.5 * std::sin (2.0 * analog::dsp::pi * 4.0 * t);
        double voice = 0.0;
        for (int h = 1; h <= 12; ++h)
            voice += std::sin (2.0 * analog::dsp::pi * 180.0 * h * t) / h;
        const bool ess = std::fmod (t, 0.5) > 0.42;
        const double noise = ess ? 0.3 * (rng.nextDouble() * 2.0 - 1.0) : 0.0;
        const float x = static_cast<float> (0.25 * syllable * voice + noise);
        b.setSample (0, i, x);
        b.setSample (1, i, x);
    }
    return b;
}

void render (FlowVocalStripProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
{
    juce::MidiBuffer midi;
    for (int start = 0; start < audio.getNumSamples(); start += blockSize)
    {
        const int n = juce::jmin (blockSize, audio.getNumSamples() - start);
        juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), audio.getNumChannels(), start, n);
        p.processBlock (view, midi);
    }
}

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

/** Largest second difference (curvature). A smooth low sine has a tiny one, level
    changes barely move it, but a discontinuity (click) makes it jump. */
float maxCurvature (const juce::AudioBuffer<float>& b, int from, int to)
{
    float m = 0.0f;
    for (int i = juce::jmax (2, from); i < to; ++i)
        m = juce::jmax (m, std::abs (b.getSample (0, i) - 2.0f * b.getSample (0, i - 1) + b.getSample (0, i - 2)));
    return m;
}

std::unique_ptr<FlowVocalStripProcessor> makeProcessor (int blockSize = 512)
{
    auto p = std::make_unique<FlowVocalStripProcessor>();
    p->setPlayConfigDetails (2, 2, fs, blockSize);
    p->prepareToPlay (fs, blockSize);
    return p;
}

void allModulesOut (FlowVocalStripProcessor& p)
{
    using namespace flow::params;
    for (auto* id : { preOn, eqOn, fetOn, optoOn, deOn })
        setParam (p, id, 0.0f);
}

void runTest (const char* name, const std::function<void()>& body)
{
    const int before = failures;
    body();
    std::printf ("%s %s\n", failures == before ? "[ ok ]" : "[FAIL]", name);
}

void runAllTests()
{
    using namespace flow::params;

    runTest ("All modules out: transparent apart from the reported latency", []
    {
        auto p = makeProcessor();
        allModulesOut (*p);
        p->prepareToPlay (fs, 512);

        const auto in = sineBuffer (2, 48000, 997.0, 0.5f);
        auto out = in;
        render (*p, out, 512);

        const double nd = nullDb (in, out, p->getLatencySamples(), 4800);
        std::printf ("    latency %d samples, null %.1f dB\n", p->getLatencySamples(), nd);
        check (p->getLatencySamples() > 0, "latency must be reported");
        check (nd < -60.0, "bypassed chain must null against the delayed input");
    });

    runTest ("Init preset compresses a hot vocal and keeps it in a sane range", []
    {
        auto p = makeProcessor();
        auto audio = vocalLike (96000);
        const float inPeak = audio.getMagnitude (0, 0, audio.getNumSamples());
        render (*p, audio, 512);

        const float outPeak = audio.getMagnitude (0, 48000, 48000);
        std::printf ("    in peak %.2f, out peak %.2f, FET GR %.1f dB, opto GR %.1f dB\n", static_cast<double> (inPeak),
                     static_cast<double> (outPeak), static_cast<double> (p->getMeters().fetGr.load()),
                     static_cast<double> (p->getMeters().optoGr.load()));
        check (allFinite (audio), "output must be finite");
        check (outPeak > 0.05f && outPeak < 1.5f, "output level must stay sane");
        check (p->getMeters().fetGr.load() > 1.0f, "FET should be compressing a hot vocal");
    });

    runTest ("Every factory preset renders finite audio with sensible levels", []
    {
        for (int i = 0; i < static_cast<int> (flow::presets::all().size()); ++i)
        {
            auto p = makeProcessor();
            p->setCurrentProgram (i);
            p->prepareToPlay (fs, 512);

            const auto input = vocalLike (96000);
            auto audio = input;
            render (*p, audio, 512);

            // Loudness match (RMS over the second half, latency is irrelevant for RMS).
            const double inRms = input.getRMSLevel (0, 48000, 48000);
            const double outRms = audio.getRMSLevel (0, 48000, 48000);
            const double diffDb = 20.0 * std::log10 (outRms / inRms);
            std::printf ("    %-24s loudness %+5.1f dB, out peak %.2f\n", p->getProgramName (i).toRawUTF8(), diffDb,
                         static_cast<double> (audio.getMagnitude (0, 48000, 48000)));
            check (allFinite (audio), "preset " + p->getProgramName (i) + " output must be finite");

            // Named presets are gain-staged to about unity loudness for fair A/B.
            if (i > 0)
                check (std::abs (diffDb) < 2.0, "preset " + p->getProgramName (i) + " not loudness matched");
        }
    });

    runTest ("Bypass switches and moving the EQ do not click", []
    {
        auto p = makeProcessor();
        setParam (*p, lmfGain, 10.0f);
        setParam (*p, hmfGain, -10.0f);
        p->prepareToPlay (fs, 512);

        // Low sine so the compressors work but the waveform stays smooth.
        auto audio = sineBuffer (2, 48000 * 3, 150.0, 0.4f);
        juce::MidiBuffer midi;

        const char* toggles[] { eqPost, eqOn, fetOn, optoOn, preOn, deOn, eqPost };
        struct Event { const char* id; int sample; };
        std::vector<Event> events;

        int block = 0;
        for (int start = 0; start < audio.getNumSamples(); start += 512, ++block)
        {
            if (block % 20 == 10 && events.size() < std::size (toggles))
            {
                const char* id = toggles[events.size()];
                auto* param = p->getState().getParameter (id);
                param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
                events.push_back ({ id, start });
            }
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), 2, start, juce::jmin (512, audio.getNumSamples() - start));
            p->processBlock (view, midi);
        }

        // Steady-state curvature just before the first switch, as the reference.
        const float reference = maxCurvature (audio, events.front().sample - 4000, events.front().sample);
        for (const auto& e : events)
        {
            const float around = maxCurvature (audio, e.sample, e.sample + 4800);
            std::printf ("    %-8s curvature %.5f (steady %.5f)\n", e.id, static_cast<double> (around), static_cast<double> (reference));
            check (around < 4.0f * reference + 1.0e-4f, juce::String ("click when switching ") + e.id);
        }
    });

    runTest ("De-esser listen solos the sibilance band", []
    {
        auto p = makeProcessor();
        allModulesOut (*p);
        setParam (*p, deListen, 1.0f);
        setParam (*p, deFreq, 6000.0f);
        p->prepareToPlay (fs, 512);

        auto low = sineBuffer (2, 24000, 300.0, 0.5f);
        render (*p, low, 512);
        const float lowOut = low.getMagnitude (0, 12000, 12000);
        check (lowOut < 0.01f, "300 Hz must be (almost) gone in listen mode, got " + juce::String (lowOut));
    });

    runTest ("Program changes only apply on a real change (session restore safe)", []
    {
        auto p = makeProcessor();
        setParam (*p, preGain, 7.5f);
        p->setCurrentProgram (0); // host re-sends the current program
        check (std::abs (p->getState().getParameter (preGain)->convertFrom0to1 (p->getState().getParameter (preGain)->getValue()) - 7.5f) < 0.05f,
               "re-sending the current program must not reset parameters");

        p->setCurrentProgram (1);
        check (p->getCurrentProgram() == 1, "program must change");
    });

    runTest ("State save and restore round-trips all parameters and the program", []
    {
        auto a = makeProcessor();
        a->setCurrentProgram (2);
        setParam (*a, hmfFreq, 5123.0f);
        setParam (*a, fetRatio, 4.0f);

        juce::MemoryBlock blob;
        a->getStateInformation (blob);

        auto b = makeProcessor();
        b->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
        check (b->getCurrentProgram() == 2, "program index must be restored");

        for (auto* param : a->getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
                check (std::abs (param->getValue() - b->getState().getParameter (withId->paramID)->getValue()) < 1.0e-6f,
                       "parameter " + withId->paramID + " not restored");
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

    runTest ("Odd and oversized blocks, mono layout", []
    {
        auto p = makeProcessor (256);
        for (int blockSize : { 4096, 1, 37, 1000 })
        {
            auto audio = vocalLike (9000);
            render (*p, audio, blockSize);
            check (allFinite (audio), "finite output for block size " + juce::String (blockSize));
        }

        FlowVocalStripProcessor mono;
        FlowVocalStripProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::mono());
        check (mono.setBusesLayout (layout), "mono layout must be accepted");
        mono.prepareToPlay (fs, 512);
        juce::AudioBuffer<float> audio (1, 4800);
        audio.copyFrom (0, 0, vocalLike (4800), 0, 0, 4800);
        juce::MidiBuffer midi;
        mono.processBlock (audio, midi);
        check (allFinite (audio), "mono output must be finite");
    });

    runTest ("GUI: every rendered asset the layout needs is embedded", []
    {
        // A missing image silently falls back to the plain vector look, so check them here.
        FlowVocalStripProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* flowEditor = dynamic_cast<FlowVocalStripEditor*> (editor.get());
        check (flowEditor != nullptr, "editor type");
        flowEditor->setSize (FlowVocalStripEditor::baseWidth, FlowVocalStripEditor::baseHeight);
        const auto layout = flowEditor->describeLayout();

        const auto image = [] (const juce::String& name)
        { return flow::gui::FlowLookAndFeel::loadImage (name.toRawUTF8()); };

        for (const auto* name : { "panel_jpg", "paint_wear_png", "fader_cap_png" })
            check (image (name).isValid(), juce::String ("missing asset ") + name);
        int fontSize = 0;
        check (BinaryData::getNamedResource ("DejaVuSansCondensedBold_ttf", fontSize) != nullptr, "missing panel typeface");

        const auto panel = image ("panel_jpg");
        check (panel.getWidth() == 2 * FlowVocalStripEditor::baseWidth && panel.getHeight() == 2 * FlowVocalStripEditor::baseHeight,
               "panel must be rendered at 2x the base size");

        for (const auto& knob : *layout["knobs"].getArray())
        {
            const auto style = knob["style"].toString();
            const auto colour = image ("knob_" + style + "_jpg");
            const auto alpha = image ("knob_" + style + "_alpha_png");
            check (colour.isValid() && alpha.isValid(), "missing filmstrip for knob style " + style);
            check (alpha.getWidth() == colour.getWidth() && alpha.getHeight() == colour.getWidth(),
                   "filmstrip " + style + ": alpha must be one frame of the strip's width");
            check (colour.getHeight() == colour.getWidth() * flow::gui::KnobGeometry::numFrames,
                   "filmstrip " + style + " must have one square frame per step");
        }

        for (const auto& b : *layout["buttons"].getArray())
            for (const auto* state : { "_on_png", "_off_png" })
            {
                const auto name = "button_" + b["rect"][2].toString() + "x" + b["rect"][3].toString() + state;
                check (image (name).isValid(), "missing switch image " + name + " for " + b["id"].toString());
            }
    });

    runTest ("GUI: paints at the smallest and largest size", []
    {
        FlowVocalStripProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (FlowVocalStripEditor::baseWidth * scale), juce::roundToInt (FlowVocalStripEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            // The rendered panel must cover the editor: no unpainted corners.
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    FlowVocalStripProcessor p;
    p.setPlayConfigDetails (2, 2, fs, 512);
    p.prepareToPlay (fs, 512);
    p.setCurrentProgram (1);

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());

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

    int position = 0;
    const auto source = vocalLike (48000 * 4);
    feeder.onTick = [&]
    {
        juce::AudioBuffer<float> block (2, 768);
        for (int ch = 0; ch < 2; ++ch)
            block.copyFrom (ch, 0, source, ch, position, 768);
        position = (position + 768) % (source.getNumSamples() - 768);
        juce::MidiBuffer midi;
        p.processBlock (block, midi);
    };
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
        // Layout for tools/gui-render/flow_assets.py, at the editor's base size.
        FlowVocalStripProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* flowEditor = dynamic_cast<FlowVocalStripEditor*> (editor.get());
        flowEditor->setSize (FlowVocalStripEditor::baseWidth, FlowVocalStripEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (flowEditor->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
