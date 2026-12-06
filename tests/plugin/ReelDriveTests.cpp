// Integration tests for the ReelDrive processor: renders audio offline through the
// real AudioProcessor (input, bias, speed, head bump, auto gain, dry/wet) and measures the result.
// Optionally renders the editor to a PNG:  ReelDriveTests --snapshot out.png

#include "../../plugins/ReelDrive/Source/Parameters.h"
#include "../../plugins/ReelDrive/Source/PluginEditor.h"
#include "../../plugins/ReelDrive/Source/PluginProcessor.h"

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

void setParam (ReelDriveProcessor& p, const char* id, float plainValue)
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
void render (ReelDriveProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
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

std::unique_ptr<ReelDriveProcessor> makeProcessor (int blockSize = 512)
{
    auto p = std::make_unique<ReelDriveProcessor>();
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

/** Level (dB) of a sine at freq after the processor, relative to its input amplitude. */
double sineGainDb (ReelDriveProcessor& p, double freq, float amplitude)
{
    p.reset();
    auto audio = sineBuffer (2, 48000, freq, amplitude);
    render (p, audio, 512);
    return analog::dsp::gainToDb (static_cast<float> (amplitudeAt (audio, 0, 24000, 24000, freq) / amplitude), -200.0f);
}

/** Harmonic (2nd, 3rd ...) relative to the fundamental in dB. */
double harmonicDb (ReelDriveProcessor& p, double freq, float amplitude, int harmonic)
{
    p.reset();
    auto audio = sineBuffer (2, 48000, freq, amplitude);
    render (p, audio, 512);
    return analog::dsp::gainToDb (static_cast<float> (amplitudeAt (audio, 0, 24000, 24000, freq * harmonic)
                                                      / amplitudeAt (audio, 0, 24000, 24000, freq)), -200.0f);
}

constexpr float zeroVuPeak = 0.17783f; // -18 dBFS RMS sine

void runAllTests()
{
    using namespace reeldrive;

    runTest ("Latency is reported, and mix 0 is the dry signal, delayed by it", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 0.0f);
        setParam (*p, params::input, 24.0f);
        setParam (*p, params::bias, -100.0f);
        p->reset();
        const int latency = p->getLatencySamples();
        std::printf ("    latency %d samples\n", latency);
        check (latency > 0 && latency < 256, "4x oversampling latency is reported");
        const auto in = sineBuffer (2, 48000, 997.0, 0.5f);
        auto out = in;
        render (*p, out, 512);
        check (nullDb (in, out, latency, latency) < -120.0, "mix 0 must null against the delayed input");
    });

    runTest ("Auto gain keeps a 0 VU tone at its level at any input", []
    {
        for (float inputDb : { -12.0f, 0.0f, 6.0f, 12.0f, 24.0f })
            for (float biasPercent : { -100.0f, 0.0f, 100.0f })
            {
                auto p = makeProcessor();
                setParam (*p, params::bump, 0.0f);
                setParam (*p, params::input, inputDb);
                setParam (*p, params::bias, biasPercent);
                const double gain = sineGainDb (*p, 1000.0, zeroVuPeak);
                if (biasPercent == 0.0f)
                    std::printf ("    input %+5.1f dB: 0 VU tone %+.2f dB\n", inputDb, gain);
                check (std::abs (gain) < 0.5, "0 VU level must hold at input " + juce::String (inputDb) + " bias " + juce::String (biasPercent)
                                                  + ", got " + juce::String (gain, 2));
            }
    });

    runTest ("Without auto gain the input knob adds its gain (quiet signal)", []
    {
        auto p = makeProcessor();
        setParam (*p, params::autoGain, 0.0f);
        setParam (*p, params::bump, 0.0f);
        setParam (*p, params::input, 6.0f);
        const double gain = sineGainDb (*p, 1000.0, 0.001f);
        check (std::abs (gain - 6.0) < 0.3, "+6 dB input, got " + juce::String (gain, 2));
    });

    runTest ("The input drives the tape: harmonics rise, mostly odd with some 2nd", []
    {
        auto clean = makeProcessor();
        auto hot = makeProcessor();
        setParam (*hot, params::input, 18.0f);
        const double h3Clean = harmonicDb (*clean, 1000.0, zeroVuPeak, 3);
        const double h3Hot = harmonicDb (*hot, 1000.0, zeroVuPeak, 3);
        const double h2Hot = harmonicDb (*hot, 1000.0, zeroVuPeak, 2);
        std::printf ("    0 VU: H3 %.1f dB at input 0, H3 %.1f dB / H2 %.1f dB at input +18\n", h3Clean, h3Hot, h2Hot);
        check (h3Hot > h3Clean + 20.0, "+18 dB input must raise the 3rd harmonic by > 20 dB");
        check (h3Hot > -30.0, "audible saturation at +18");
        check (h2Hot < h3Hot && h2Hot > -60.0, "some 2nd harmonic, less than the 3rd");
    });

    runTest ("Head bump: +4 dB at the speed's bump frequency at 100 %", []
    {
        for (const auto& [speedIndex, hz] : { std::pair { 0, 45.0 }, std::pair { 1, 65.0 }, std::pair { 2, 110.0 } })
        {
            auto flat = makeProcessor();
            auto bumped = makeProcessor();
            for (auto* p : { flat.get(), bumped.get() })
                setParam (*p, params::speed, static_cast<float> (speedIndex));
            setParam (*flat, params::bump, 0.0f);
            setParam (*bumped, params::bump, 100.0f);
            const double lift = sineGainDb (*bumped, hz, 0.001f) - sineGainDb (*flat, hz, 0.001f);
            std::printf ("    speed %d: lift at %.0f Hz %.2f dB\n", speedIndex, hz, lift);
            check (std::abs (lift - 4.0) < 0.6, "head bump lift");
        }
    });

    runTest ("Lower speed is darker", []
    {
        auto slow = makeProcessor();
        auto fast = makeProcessor();
        setParam (*slow, params::speed, 0.0f);
        setParam (*fast, params::speed, 2.0f);
        const double s = sineGainDb (*slow, 14000.0, 0.001f), f = sineGainDb (*fast, 14000.0, 0.001f);
        std::printf ("    14 kHz: 7.5 ips %.1f dB, 30 ips %.1f dB\n", s, f);
        check (s < f - 3.0, "7.5 ips rolls off the highs");
    });

    runTest ("Output gain adds its value", []
    {
        auto p = makeProcessor();
        setParam (*p, params::mix, 0.0f);
        setParam (*p, params::output, -6.0f);
        const double gain = sineGainDb (*p, 1000.0, 0.5f);
        check (std::abs (gain + 6.0) < 0.02, "output -6 dB, got " + juce::String (gain, 3));
    });

    runTest ("Record meters read the level after the input knob, per channel", []
    {
        auto p = makeProcessor();
        setParam (*p, params::input, 6.0f);
        auto audio = sineBuffer (2, 96000, 1000.0, zeroVuPeak);
        audio.applyGain (1, 0, audio.getNumSamples(), 0.5f); // right channel 6 dB lower
        render (*p, audio, 512);
        const float left = analog::dsp::gainToDb (p->getRecordVu (0)) - ReelDriveProcessor::vuReferenceDb;
        const float right = analog::dsp::gainToDb (p->getRecordVu (1)) - ReelDriveProcessor::vuReferenceDb;
        check (std::abs (left - 6.0f) < 0.5f, "left reads +6 VU, got " + juce::String (left, 2));
        check (std::abs (right) < 0.5f, "right reads 0 VU, got " + juce::String (right, 2));
    });

    runTest ("Switching the speed glides without a click", []
    {
        auto p = makeProcessor();
        auto audio = sineBuffer (2, 96256, 220.0, 0.3f); // whole blocks
        juce::MidiBuffer midi;
        float maxStep = 0.0f, maxStepBefore = 0.0f;
        float last = 0.0f;
        for (int start = 0; start < audio.getNumSamples(); start += 512)
        {
            if (start == 48128)
                setParam (*p, params::speed, 0.0f);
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
        check (maxStep < 1.2f * maxStepBefore, "no jump when the speed changes");
    });

    runTest ("Blocks larger than announced, odd block sizes and extreme settings stay finite", []
    {
        auto p = makeProcessor (256);
        setParam (*p, params::input, 24.0f);
        setParam (*p, params::bias, -100.0f);
        setParam (*p, params::bump, 100.0f);
        setParam (*p, params::autoGain, 0.0f);
        setParam (*p, params::output, 12.0f);

        for (int blockSize : { 4096, 1, 37, 1000 })
        {
            auto audio = sineBuffer (2, 48000, 55.0, 1.0f);
            render (*p, audio, blockSize);
            check (allFinite (audio), "output must stay finite for block size " + juce::String (blockSize));
            check (audio.getMagnitude (0, audio.getNumSamples()) < 8.0f, "output must stay bounded, peak " + juce::String (audio.getMagnitude (0, audio.getNumSamples())));
        }
    });

    runTest ("Mono works, mono-in/stereo-out is not offered", []
    {
        {
            ReelDriveProcessor p;
            ReelDriveProcessor::BusesLayout layout;
            layout.inputBuses.add (juce::AudioChannelSet::mono());
            layout.outputBuses.add (juce::AudioChannelSet::stereo());
            check (! p.setBusesLayout (layout), "mono in, stereo out rejected");
        }

        ReelDriveProcessor p;
        ReelDriveProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        check (p.setBusesLayout (mono), "mono accepted");
        setParam (p, reeldrive::params::input, 12.0f);
        p.prepareToPlay (fs, 512);
        auto audio = sineBuffer (1, 48000, 440.0, 0.5f);
        render (p, audio, 512);
        check (allFinite (audio), "mono output must be finite");
        check (audio.getMagnitude (0, 24000, 24000) > 0.1f, "mono output carries the signal");
        check (std::abs (p.getRecordVu (0) - p.getRecordVu (1)) < 1.0e-6f, "a mono signal shows on both meters");
    });

    runTest ("State save and restore round-trips all parameters", []
    {
        auto a = makeProcessor();
        setParam (*a, params::input, 7.7f);
        setParam (*a, params::bias, -42.0f);
        setParam (*a, params::speed, 2.0f);
        setParam (*a, params::bump, 33.0f);
        setParam (*a, params::autoGain, 0.0f);
        setParam (*a, params::mix, 61.0f);
        setParam (*a, params::output, -3.3f);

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
        ReelDriveProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* reelEditor = dynamic_cast<ReelDriveEditor*> (editor.get());
        check (reelEditor != nullptr, "editor type");
        reelEditor->setSize (ReelDriveEditor::baseWidth, ReelDriveEditor::baseHeight);
        const auto layout = reelEditor->describeLayout();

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
        check (panel.getWidth() == 2 * ReelDriveEditor::baseWidth && panel.getHeight() == 2 * ReelDriveEditor::baseHeight,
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

    runTest ("GUI: the speed switches work as a radio group", []
    {
        ReelDriveProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        std::array<juce::Button*, 3> buttons {};
        int i = 0;
        for (const auto* id : { "speed75", "speed15", "speed30" })
            buttons[static_cast<size_t> (i++)] = dynamic_cast<juce::Button*> (editor->findChildWithID (id));
        check (buttons[0] != nullptr && buttons[1] != nullptr && buttons[2] != nullptr, "all three switches exist");
        check (! buttons[0]->getToggleState() && buttons[1]->getToggleState() && ! buttons[2]->getToggleState(), "15 ips is lit by default");
        buttons[2]->onClick(); // what a click does (triggerClick() would be asynchronous)
        check (juce::roundToInt (p.getState().getRawParameterValue (params::speed)->load()) == 2, "clicking 30 selects 30 ips");
        check (! buttons[1]->getToggleState() && buttons[2]->getToggleState(), "only 30 is lit");
        setParam (p, params::speed, 0.0f);
        check (buttons[0]->getToggleState() && ! buttons[2]->getToggleState(), "host automation lights 7.5");
    });

    runTest ("GUI: paints at the smallest and largest size", []
    {
        ReelDriveProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        for (const float scale : { 0.6f, 1.0f, 1.37f, 2.0f })
        {
            editor->setSize (juce::roundToInt (ReelDriveEditor::baseWidth * scale), juce::roundToInt (ReelDriveEditor::baseHeight * scale));
            const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            check (snapshot.getPixelAt (2, 2).getAlpha() == 255 && snapshot.getPixelAt (snapshot.getWidth() - 3, snapshot.getHeight() - 3).getAlpha() == 255,
                   "editor must be fully painted at scale " + juce::String (scale));
        }
    });
}

bool writeSnapshot (const juce::File& file)
{
    ReelDriveProcessor p;
    p.prepareToPlay (fs, 512);

    // Some level on the tape so the meter needles are not resting.
    setParam (p, reeldrive::params::input, 3.0f);
    const auto music = [] (int samples)
    {
        auto b = sineBuffer (2, samples, 220.0, 0.14f);
        b.applyGain (1, 0, samples, 0.8f); // the right channel a little lower, as with real material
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
        ReelDriveProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        auto* reelEditor = dynamic_cast<ReelDriveEditor*> (editor.get());
        reelEditor->setSize (ReelDriveEditor::baseWidth, ReelDriveEditor::baseHeight);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const bool ok = file.replaceWithText (juce::JSON::toString (reelEditor->describeLayout()));
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", file.getFullPathName().toRawUTF8());
        return ok ? 0 : 1;
    }

    runAllTests();
    std::printf ("\n%d failed check(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
