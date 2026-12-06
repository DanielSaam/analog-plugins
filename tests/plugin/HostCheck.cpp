// Minimal VST3 host smoke test: loads a built .vst3 the way a DAW does, processes
// audio, saves state and opens the editor.
// Usage: HostCheck path/to/Plugin.vst3 [manufacturer version uid]
// With the optional arguments it also checks what the DAW sees: the maker ("Flow"), the
// suite version, and the plugin's ID. The ID is how FL Studio and Ableton find the plugin
// again in a saved session, so it must never change (see PLUGIN_CODE in the plugin's CMakeLists).

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>

namespace
{
int fail (const char* what)
{
    std::printf ("[FAIL] %s\n", what);
    return 1;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc != 2 && argc != 5)
        return fail ("usage: HostCheck <plugin.vst3> [manufacturer version uid]");

    juce::ScopedJuceInitialiser_GUI juceInit;

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, argv[1]);

    if (found.isEmpty())
        return fail ("no plugin found in bundle");

    const auto& desc = *found.getFirst();
    std::printf ("found: %s by %s (%s), category %s\n", desc.name.toRawUTF8(), desc.manufacturerName.toRawUTF8(),
                 desc.version.toRawUTF8(), desc.category.toRawUTF8());
    const auto uid = juce::String::toHexString (desc.uniqueId).paddedLeft ('0', 8);
    std::printf ("uid: %s\n", uid.toRawUTF8());

    if (argc == 5)
    {
        if (desc.manufacturerName != argv[2])
            return fail ("unexpected manufacturer name");
        if (desc.version != argv[3])
            return fail ("version does not match the project version");
        if (uid != juce::String (argv[4]).toLowerCase())
            return fail ("plugin ID changed: saved sessions would no longer find this plugin");
    }

    constexpr double fs = 48000.0;
    constexpr int blockSize = 512;

    juce::String error;
    auto instance = format.createInstanceFromDescription (desc, fs, blockSize, error);
    if (instance == nullptr)
        return fail (("could not instantiate: " + error).toRawUTF8());

    // An instrument (SubVolt) has no audio input: it gets a held note instead.
    const bool instrument = desc.isInstrument;
    instance->setPlayConfigDetails (instrument ? 0 : 2, 2, fs, blockSize);
    instance->prepareToPlay (fs, blockSize);
    std::printf ("parameters: %d, latency: %d samples\n", instance->getParameters().size(), instance->getLatencySamples());

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    bool finite = true;

    for (int block = 0; block < 200; ++block)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, 0.8f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f
                                                          * static_cast<float> (block * blockSize + i) / static_cast<float> (fs)));

        midi.clear();
        if (instrument && block == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0);
        instance->processBlock (buffer, midi);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                finite = finite && std::isfinite (buffer.getSample (ch, i));

        peak = juce::jmax (peak, buffer.getMagnitude (0, blockSize));
    }

    if (! finite)
        return fail ("non-finite output");
    if (peak < 0.01f)
        return fail ("output is silent");

    juce::MemoryBlock state;
    instance->getStateInformation (state);
    if (state.getSize() == 0)
        return fail ("empty state");
    instance->setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    if (instance->hasEditor())
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (instance->createEditorAndMakeActive());
        if (editor == nullptr)
            return fail ("editor could not be created");
        std::printf ("editor: %d x %d\n", editor->getWidth(), editor->getHeight());
    }

    instance->releaseResources();
    std::printf ("[ ok ] host check passed (output peak %.3f, state %d bytes)\n", static_cast<double> (peak),
                 static_cast<int> (state.getSize()));
    return 0;
}
