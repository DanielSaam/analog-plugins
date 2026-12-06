// Integration tests for the SubVolt processor: plays MIDI through the real AudioProcessor
// (pitch, silence, latency, block-size independence, mono/poly, presets, state, GUI) and
// measures the result.
// Optionally renders the editor to a PNG:  SubVoltTests --snapshot out.png

#include "../../plugins/SubVolt/Source/Parameters.h"
#include "../../plugins/SubVolt/Source/PluginEditor.h"
#include "../../plugins/SubVolt/Source/PluginProcessor.h"
#include "../../plugins/SubVolt/Source/Presets.h"

#include <analog/dsp/Math.h>

#include <juce_audio_formats/juce_audio_formats.h>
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

void setParam (SubVoltProcessor& p, const char* id, float plainValue)
{
    auto* param = p.getState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

struct Event
{
    int sample;
    juce::MidiMessage message;
};

/** Plays the events through the processor in blocks of blockSize; returns the stereo output. */
juce::AudioBuffer<float> play (SubVoltProcessor& p, const std::vector<Event>& events, int samples, int blockSize)
{
    juce::AudioBuffer<float> out (2, samples);
    out.clear();
    for (int start = 0; start < samples; start += blockSize)
    {
        const int n = juce::jmin (blockSize, samples - start);
        juce::MidiBuffer midi;
        for (const auto& e : events)
            if (e.sample >= start && e.sample < start + n)
                midi.addEvent (e.message, e.sample - start);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, start, n);
        p.processBlock (view, midi);
    }
    return out;
}

std::vector<Event> note (int number, int from, int to, float velocity = 1.0f)
{
    return { { from, juce::MidiMessage::noteOn (1, number, velocity) }, { to, juce::MidiMessage::noteOff (1, number) } };
}

std::unique_ptr<SubVoltProcessor> makeProcessor (int blockSize = 512)
{
    auto p = std::make_unique<SubVoltProcessor>();
    p->setPlayConfigDetails (0, 2, fs, blockSize);
    p->prepareToPlay (fs, blockSize);
    return p;
}

void runTest (const char* name, const std::function<void()>& body)
{
    const int before = failures;
    body();
    std::printf ("%s %s\n", failures == before ? "[ ok ]" : "[FAIL]", name);
}

double rmsDb (const juce::AudioBuffer<float>& b, int ch, int from, int to)
{
    return analog::dsp::gainToDb (b.getRMSLevel (ch, from, to - from), -200.0f);
}

double frequencyOf (const juce::AudioBuffer<float>& b, int ch, int from, int to)
{
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (int i = from + 1; i < to; ++i)
    {
        const float a = b.getSample (ch, i - 1), c = b.getSample (ch, i);
        if (a < 0.0f && c >= 0.0f)
        {
            const double t = (i - 1) + a / static_cast<double> (a - c);
            if (first < 0.0)
                first = t;
            last = t;
            ++crossings;
        }
    }
    return crossings > 1 ? (crossings - 1) * fs / (last - first) : 0.0;
}

bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;
    return true;
}

/** A sine patch for measuring pitch: no drift, open filter, no tape or effects. */
void sinePatch (SubVoltProcessor& p)
{
    using namespace subvolt;
    setParam (p, params::osc1Wave, presets::wave::sine);
    setParam (p, params::drift, 0.0f);
    setParam (p, params::tape, 0.0f);
    setParam (p, params::drive, 0.0f);
    setParam (p, params::cutoff, 20000.0f);
    setParam (p, params::resonance, 0.0f);
    setParam (p, params::envAmount, 0.0f);
    p.reset();
}

void runAllTests()
{
    using namespace subvolt;

    runTest ("Silent without notes; a note plays at its pitch; the release ends in silence", []
    {
        auto p = makeProcessor();
        sinePatch (*p);
        auto quiet = play (*p, {}, 24000, 512);
        check (quiet.getMagnitude (0, 24000) == 0.0f, "no notes: exact silence");

        auto out = play (*p, note (57, 1000, 48000), 72000, 512);
        const double f = frequencyOf (out, 0, 4800, 48000);
        check (std::abs (1200.0 * std::log2 (f / 220.0)) < 1.0, "A3 = 220 Hz, got " + juce::String (f));
        check (rmsDb (out, 0, 4800, 48000) > -30.0, "audible");
        check (out.getMagnitude (0, 70000, 2000) < 1.0e-5f, "silence after the release");
        check (p->getActiveVoices() == 0, "no voice left sounding");
        check (allFinite (out), "finite");
    });

    runTest ("Latency is reported (2x oversampling) and small", []
    {
        auto p = makeProcessor();
        check (p->getLatencySamples() >= 0 && p->getLatencySamples() <= 8, "latency " + juce::String (p->getLatencySamples()));
    });

    runTest ("Notes are sample accurate and the result does not depend on the block size", []
    {
        std::vector<Event> events;
        for (const auto& e : note (48, 333, 20000))
            events.push_back (e);
        for (const auto& e : note (55, 5001, 30000, 0.6f))
            events.push_back (e);
        events.push_back ({ 7000, juce::MidiMessage::pitchWheel (1, 12000) });
        events.push_back ({ 9000, juce::MidiMessage::controllerEvent (1, 1, 90) });

        auto a = makeProcessor (512);
        setParam (*a, params::chorus, 50.0f);
        setParam (*a, params::echoMix, 30.0f);
        a->reset();
        const auto big = play (*a, events, 48000, 512);
        auto b = makeProcessor (64);
        setParam (*b, params::chorus, 50.0f);
        setParam (*b, params::echoMix, 30.0f);
        b->reset();
        const auto small = play (*b, events, 48000, 61);

        float diff = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 48000; ++i)
                diff = juce::jmax (diff, std::abs (big.getSample (ch, i) - small.getSample (ch, i)));
        check (diff < 1.0e-4f, "block size changes the output by " + juce::String (diff));

        // Nothing before the first note-on (plus the oversampling latency).
        check (big.getMagnitude (0, 0, 333) == 0.0f, "silence before the note");
        check (big.getMagnitude (0, 333, 400) > 0.0f, "sound right after it");
    });

    runTest ("Mono mode: legato notes glide and come back to the held note", []
    {
        auto p = makeProcessor();
        sinePatch (*p);
        setParam (*p, params::mode, presets::mono);
        setParam (*p, params::glide, 50.0f);
        p->reset();
        std::vector<Event> events { { 0, juce::MidiMessage::noteOn (1, 45, 1.0f) },
                                    { 24000, juce::MidiMessage::noteOn (1, 57, 1.0f) },
                                    { 48000, juce::MidiMessage::noteOff (1, 57) },
                                    { 72000, juce::MidiMessage::noteOff (1, 45) } };
        auto out = play (*p, events, 96000, 512);
        const auto cents = [&out] (int from, int to, double ref) { return 1200.0 * std::log2 (frequencyOf (out, 0, from, to) / ref); };
        check (std::abs (cents (4800, 24000, 110.0)) < 1.0, "first note");
        check (std::abs (cents (36000, 48000, 220.0)) < 1.0, "slid up an octave");
        check (std::abs (cents (60000, 72000, 110.0)) < 1.0, "back to the held note");
    });

    runTest ("Poly mode plays a chord (8 voices)", []
    {
        auto p = makeProcessor();
        std::vector<Event> events;
        for (int i = 0; i < 8; ++i)
            events.push_back ({ 100, juce::MidiMessage::noteOn (1, 48 + 3 * i, 0.8f) });
        play (*p, events, 4800, 512);
        check (p->getActiveVoices() == 8, "8 voices, got " + juce::String (p->getActiveVoices()));
        play (*p, { { 0, juce::MidiMessage::allNotesOff (1) } }, 48000, 512);
        check (p->getActiveVoices() == 0, "all notes off releases them");
    });

    runTest ("Every preset plays, at a matched level, without clipping", []
    {
        constexpr double targetDb = -12.5; // Init's level: every preset sounds as loud as the default patch
        auto p = makeProcessor();
        for (int i = 0; i < p->getNumPrograms(); ++i)
        {
            p->setCurrentProgram (i);
            p->reset();
            const auto name = p->getProgramName (i);
            const bool bass = name.contains ("808") || name.contains ("Bass");
            const int base = bass ? 36 : 60;
            // Bass presets: one note. Others: a minor triad.
            std::vector<Event> events = note (base, 0, 72000, 0.8f);
            if (! bass)
                for (int n : { base + 3, base + 7 })
                    for (const auto& e : note (n, 0, 72000, 0.8f))
                        events.push_back (e);
            auto out = play (*p, events, 96000, 512);
            // Loudest 100 ms (decaying sounds are matched by their body, not their tail).
            double level = -200.0;
            for (int from = 0; from + 4800 <= 72000; from += 1200)
                level = juce::jmax (level, 0.5 * (rmsDb (out, 0, from, from + 4800) + rmsDb (out, 1, from, from + 4800)));
            const float peak = out.getMagnitude (0, 96000);
            std::printf ("    %-16s %6.1f dB RMS, peak %5.1f dBFS\n", name.toRawUTF8(), level, analog::dsp::gainToDb (peak));
            check (allFinite (out), name + ": finite");
            check (std::abs (level - targetDb) < 1.0, name + ": level " + juce::String (level, 1) + " dB, target " + juce::String (targetDb));
            check (peak < 1.0f, name + ": peak below 0 dBFS");
        }
    });

    runTest ("Presets load from their defaults; a session keeps its program and values", []
    {
        auto p = makeProcessor();
        p->setCurrentProgram (1);
        check (juce::roundToInt (p->getState().getRawParameterValue (params::mode)->load()) == 1, "808 Glide is mono");
        setParam (*p, params::cutoff, 777.0f);
        juce::MemoryBlock blob;
        p->getStateInformation (blob);

        auto q = makeProcessor();
        q->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
        check (q->getCurrentProgram() == 1, "program restored");
        check (std::abs (q->getState().getRawParameterValue (params::cutoff)->load() - 777.0f) < 1.0f, "edited value restored");
        q->setCurrentProgram (1); // a host re-sending the program must not reset the edit
        check (std::abs (q->getState().getRawParameterValue (params::cutoff)->load() - 777.0f) < 1.0f, "re-sent program keeps edits");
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

    runTest ("Extreme settings stay finite and bounded (full resonance, drive, feedback)", []
    {
        auto p = makeProcessor();
        setParam (*p, params::resonance, 100.0f);
        setParam (*p, params::drive, 100.0f);
        setParam (*p, params::tape, 100.0f);
        setParam (*p, params::echoMix, 100.0f);
        setParam (*p, params::echoFeedback, 95.0f);
        setParam (*p, params::osc2Level, 100.0f);
        setParam (*p, params::subLevel, 100.0f);
        setParam (*p, params::noise, 100.0f);
        setParam (*p, params::output, 12.0f);
        p->reset();
        std::vector<Event> events;
        for (int i = 0; i < 8; ++i)
            for (const auto& e : note (24 + 12 * i, 0, 48000))
                events.push_back (e);
        auto out = play (*p, events, 96000, 512);
        check (allFinite (out), "finite");
        check (out.getMagnitude (0, 96000) < 16.0f, "bounded, peak " + juce::String (out.getMagnitude (0, 96000)));
    });

    runTest ("Bus layouts: stereo or mono out, no input", []
    {
        SubVoltProcessor p;
        juce::AudioProcessor::BusesLayout layout;
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check (p.checkBusesLayoutSupported (layout), "stereo");
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        check (p.checkBusesLayoutSupported (layout), "mono");
        layout.inputBuses.add (juce::AudioChannelSet::stereo());
        check (! p.checkBusesLayoutSupported (layout), "no audio input");
    });

    runTest ("GUI: every rendered asset the layout needs is embedded", []
    {
        // A missing image silently falls back to the plain vector look, so check them here.
        SubVoltProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* svEditor = dynamic_cast<SubVoltEditor*> (editor.get());
        check (svEditor != nullptr, "editor type");
        svEditor->setSize (SubVoltEditor::baseWidth, SubVoltEditor::baseHeight);
        const auto layout = svEditor->describeLayout();

        const auto image = [] (const juce::String& name)
        { return analog::gui::console::ConsoleLookAndFeel::loadImage (name.toRawUTF8()); };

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
        check (panel.getWidth() == 2 * SubVoltEditor::baseWidth && panel.getHeight() == 2 * SubVoltEditor::baseHeight,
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

    runTest ("GUI: the mode switches work as a radio group, the preset strip follows the host", []
    {
        SubVoltProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* poly = dynamic_cast<juce::Button*> (editor->findChildWithID ("poly"));
        auto* mono = dynamic_cast<juce::Button*> (editor->findChildWithID ("mono"));
        check (poly != nullptr && mono != nullptr, "both switches exist");
        check (poly->getToggleState() && ! mono->getToggleState(), "poly lit by default");
        mono->onClick();
        check (juce::roundToInt (p.getState().getRawParameterValue (params::mode)->load()) == 1, "clicking MONO selects mono");
        check (! poly->getToggleState() && mono->getToggleState(), "only MONO is lit");
        setParam (p, params::mode, 0.0f);
        check (poly->getToggleState() && ! mono->getToggleState(), "host automation lights POLY");

        auto* box = dynamic_cast<juce::ComboBox*> (editor->findChildWithID ("preset"));
        check (box != nullptr && box->getNumItems() == p.getNumPrograms(), "preset strip lists the programs");
        box->setSelectedId (4, juce::sendNotificationSync);
        check (p.getCurrentProgram() == 3, "choosing a preset loads it");
    });

    runTest ("GUI: paints at the smallest and largest size", []
    {
        SubVoltProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (SubVoltEditor::baseWidth * scale), juce::roundToInt (SubVoltEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    SubVoltProcessor p;
    p.setPlayConfigDetails (0, 2, fs, 512);
    p.prepareToPlay (fs, 512);
    p.setCurrentProgram (3); // Dark Pad

    // Hold a chord so the meter needle is not resting.
    std::vector<Event> chord;
    for (int n : { 48, 55, 58, 63 })
        chord.push_back ({ 0, juce::MidiMessage::noteOn (1, n, 0.9f) });
    play (p, chord, 48000, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    editor->setSize (editor->getWidth(), editor->getHeight());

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
    feeder.onTick = [&] { play (p, {}, 768, 512); };
    feeder.startTimer (16);
    juce::MessageManager::getInstance()->runDispatchLoop();

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);

    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat png;
    return stream.openedOk() && png.writeImageToStream (image, stream);
}
/** Plays a short phrase through every preset and writes one WAV per preset (for listening). */
bool writePresetDemos (const juce::File& dir)
{
    dir.createDirectory();
    SubVoltProcessor p;
    p.setPlayConfigDetails (0, 2, fs, 512);
    p.prepareToPlay (fs, 512);
    const int beat = static_cast<int> (fs * 60.0 / 140.0); // 140 bpm
    bool ok = true;
    for (int i = 0; i < p.getNumPrograms(); ++i)
    {
        p.setCurrentProgram (i);
        p.reset();
        const auto name = p.getProgramName (i);
        std::vector<Event> events;
        const auto add = [&events] (int n, int from, int to, float v)
        {
            events.push_back ({ from, juce::MidiMessage::noteOn (1, n, v) });
            events.push_back ({ to, juce::MidiMessage::noteOff (1, n) });
        };
        if (name.contains ("808") || name.contains ("Bass"))
        {
            // A trap bass line with one slide (the second note overlaps the first).
            add (36, 0, beat * 3 / 2, 1.0f);
            add (36, beat * 2, beat * 5 / 2, 0.9f);
            add (39, beat * 3, beat * 9 / 2, 1.0f);
            add (43, beat * 4, beat * 6, 1.0f); // overlaps: slides in mono
            add (34, beat * 7, beat * 8, 0.9f);
        }
        else
        {
            // Minor chords, then a short melody.
            for (int n : { 60, 63, 67 })
                add (n, 0, beat * 2, 0.8f);
            for (int n : { 56, 60, 63 })
                add (n, beat * 2, beat * 4, 0.8f);
            const int melody[] { 72, 70, 67, 70, 75, 72 };
            for (int k = 0; k < 6; ++k)
                add (melody[k], beat * 4 + k * beat / 2, beat * 4 + k * beat / 2 + beat * 2 / 5, 0.6f + 0.06f * static_cast<float> (k));
        }
        const auto out = play (p, events, beat * 10, 512);
        const auto file = dir.getChildFile (juce::String (i).paddedLeft ('0', 2) + " " + name + ".wav");
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24));
        ok = ok && writer != nullptr && writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    }
    return ok;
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

    if (argc == 3 && juce::String (argv[1]) == "--demos")
    {
        const bool ok = writePresetDemos (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
        std::printf ("%s\n", ok ? "wrote preset demos" : "FAILED to write preset demos");
        return ok ? 0 : 1;
    }

    if (argc == 3 && juce::String (argv[1]) == "--dump-layout")
    {
        // Layout and panel theme for tools/gui-render/flow_assets.py, at the editor's base size.
        SubVoltProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* svEditor = dynamic_cast<SubVoltEditor*> (editor.get());
        svEditor->setSize (SubVoltEditor::baseWidth, SubVoltEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (svEditor->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
