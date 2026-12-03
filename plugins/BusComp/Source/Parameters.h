#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Parameter IDs are part of the saved state of every session that uses the
// plugin: never rename or remove one, only add new ones (and bump the version
// hint passed to ParameterID for new ones).

namespace buscomp::params
{

inline constexpr auto threshold = "threshold";
inline constexpr auto ratio = "ratio";
inline constexpr auto attack = "attack";
inline constexpr auto release = "release";
inline constexpr auto makeup = "makeup";
inline constexpr auto sidechainHpf = "scHpf";
inline constexpr auto drive = "drive";
inline constexpr auto mix = "mix";

// Stepped controls, like the rotary switches of a hardware bus compressor.
inline constexpr std::array ratioValues { 1.5f, 2.0f, 4.0f, 10.0f };
inline constexpr std::array attackValuesMs { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };
inline constexpr std::array releaseValuesMs { 100.0f, 300.0f, 600.0f, 1200.0f }; // last choice: Auto
inline constexpr std::array hpfValuesHz { 0.0f, 60.0f, 90.0f, 150.0f, 250.0f };   // 0 = off

inline constexpr float kneeDb = 2.0f;

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttributes = AudioParameterFloatAttributes().withLabel ("dB");

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { threshold, 1 }, "Threshold", NormalisableRange<float> (-40.0f, 0.0f, 0.1f), -10.0f, dbAttributes));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ratio, 1 }, "Ratio", StringArray { "1.5:1", "2:1", "4:1", "10:1" }, 2));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { attack, 1 }, "Attack", StringArray { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 3));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { release, 1 }, "Release", StringArray { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto" }, 4));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { makeup, 1 }, "Makeup", NormalisableRange<float> (0.0f, 20.0f, 0.1f), 0.0f, dbAttributes));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { sidechainHpf, 1 }, "SC HPF", StringArray { "Off", "60 Hz", "90 Hz", "150 Hz", "250 Hz" }, 0));

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { drive, 1 }, "Drive", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, percent));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, percent));

    return layout;
}

} // namespace buscomp::params
