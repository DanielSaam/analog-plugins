#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are part of the saved state of every session that uses the
// plugin: never rename or remove one, only add new ones (and bump the version
// hint passed to ParameterID for new ones).

namespace twintrack::params
{

inline constexpr auto voices = "voices";
inline constexpr auto detune = "detune";
inline constexpr auto time = "time";
inline constexpr auto drift = "drift";
inline constexpr auto lowCut = "lowCut";
inline constexpr auto highCut = "highCut";
inline constexpr auto width = "width";
inline constexpr auto mix = "mix";
inline constexpr auto output = "output";
inline constexpr auto monoCheck = "monoCheck";

// Choices of "voices": saved sessions store the index, so never reorder; only append.
inline const juce::StringArray voiceNames { "2 Voices", "4 Voices" };

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto db = AudioParameterFloatAttributes()
                  .withLabel ("dB")
                  .withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; });
    auto cents = AudioParameterFloatAttributes()
                     .withLabel ("ct")
                     .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ct"; });
    auto ms = AudioParameterFloatAttributes()
                  .withLabel ("ms")
                  .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; });
    auto hz = AudioParameterFloatAttributes()
                  .withLabel ("Hz")
                  .withStringFromValueFunction ([] (float v, int)
                                                { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; });

    NormalisableRange<float> detuneRange (0.0f, 50.0f, 0.1f);
    detuneRange.setSkewForCentre (15.0f);
    NormalisableRange<float> lowCutRange (20.0f, 500.0f, 1.0f);
    lowCutRange.setSkewForCentre (120.0f);
    NormalisableRange<float> highCutRange (2000.0f, 20000.0f, 10.0f);
    highCutRange.setSkewForCentre (8000.0f);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { voices, 1 }, "Voices", voiceNames, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { detune, 1 }, "Detune", detuneRange, 12.0f, cents));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { time, 1 }, "Time", NormalisableRange<float> (12.0f, 60.0f, 0.1f), 20.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { drift, 1 }, "Drift", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 40.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowCut, 1 }, "Low Cut", lowCutRange, 120.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highCut, 1 }, "High Cut", highCutRange, 12000.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { width, 1 }, "Width", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 35.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { monoCheck, 1 }, "Mono Check", false));

    return layout;
}

} // namespace twintrack::params
