#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are part of the saved state of every session that uses the
// plugin: never rename or remove one, only add new ones (and bump the version
// hint passed to ParameterID for new ones).

namespace reeldrive::params
{

inline constexpr auto input = "input";
inline constexpr auto bias = "bias";
inline constexpr auto speed = "speed";
inline constexpr auto bump = "bump";
inline constexpr auto autoGain = "autoGain";
inline constexpr auto mix = "mix";
inline constexpr auto output = "output";

// Choices of "speed": saved sessions store the index, so never reorder; only append.
inline const juce::StringArray speedNames { "7.5 ips", "15 ips", "30 ips" };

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
    auto biasText = AudioParameterFloatAttributes()
                        .withLabel ("%")
                        .withStringFromValueFunction ([] (float v, int)
                                                      {
                                                          const int r = roundToInt (v);
                                                          return r == 0 ? String ("Cal") : r < 0 ? "Under " + String (-r) + " %" : "Over " + String (r) + " %";
                                                      });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { input, 1 }, "Input", NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bias, 1 }, "Bias", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, biasText));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { speed, 1 }, "Speed", speedNames, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bump, 1 }, "Head Bump", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f, percent));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { autoGain, 1 }, "Auto Gain", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));

    return layout;
}

} // namespace reeldrive::params
