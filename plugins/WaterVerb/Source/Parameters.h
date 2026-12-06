#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are part of the saved state of every session that uses the
// plugin: never rename or remove one, only add new ones (and bump the version
// hint passed to ParameterID for new ones).

namespace waterverb::params
{

inline constexpr auto type = "type";
inline constexpr auto preDelay = "preDelay";
inline constexpr auto decay = "decay";
inline constexpr auto damping = "damping";
inline constexpr auto lowCut = "lowCut";
inline constexpr auto highCut = "highCut";
inline constexpr auto modulation = "modulation";
inline constexpr auto drive = "drive";
inline constexpr auto width = "width";
inline constexpr auto duck = "duck";
inline constexpr auto mix = "mix";
inline constexpr auto output = "output";

// Choices of "type": only append new tanks, saved sessions store the index.
inline const juce::StringArray typeNames { "Plate", "Spring" };

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto hz = AudioParameterFloatAttributes()
                  .withLabel ("Hz")
                  .withStringFromValueFunction ([] (float v, int)
                                                { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; });
    auto ms = AudioParameterFloatAttributes()
                  .withLabel ("ms")
                  .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; });
    auto seconds = AudioParameterFloatAttributes()
                       .withLabel ("s")
                       .withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 2 : 1) + " s"; });

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { type, 1 }, "Type", typeNames, 0));

    NormalisableRange<float> preDelayRange (0.0f, 250.0f, 1.0f);
    preDelayRange.setSkewForCentre (50.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { preDelay, 1 }, "Pre-Delay", preDelayRange, 30.0f, ms));

    NormalisableRange<float> decayRange (0.3f, 10.0f, 0.01f);
    decayRange.setSkewForCentre (2.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { decay, 1 }, "Decay", decayRange, 1.8f, seconds));

    NormalisableRange<float> dampingRange (1000.0f, 20000.0f, 10.0f);
    dampingRange.setSkewForCentre (5000.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { damping, 1 }, "Damping", dampingRange, 6000.0f, hz));

    NormalisableRange<float> lowCutRange (20.0f, 1000.0f, 1.0f);
    lowCutRange.setSkewForCentre (150.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowCut, 1 }, "Low Cut", lowCutRange, 250.0f, hz));
    NormalisableRange<float> highCutRange (1000.0f, 20000.0f, 10.0f);
    highCutRange.setSkewForCentre (6000.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highCut, 1 }, "High Cut", highCutRange, 9000.0f, hz));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { modulation, 1 }, "Modulation", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 30.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { drive, 1 }, "Drive", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 20.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { width, 1 }, "Width", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { duck, 1 }, "Duck", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 20.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { output, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    return layout;
}

} // namespace waterverb::params
