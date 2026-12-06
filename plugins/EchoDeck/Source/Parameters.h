#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Parameter IDs are part of the saved state of every session that uses the
// plugin: never rename or remove one, only add new ones (and bump the version
// hint passed to ParameterID for new ones).

namespace echodeck::params
{

inline constexpr auto time = "time";
inline constexpr auto sync = "sync";
inline constexpr auto division = "division";
inline constexpr auto feedback = "feedback";
inline constexpr auto pingPong = "pingPong";
inline constexpr auto drive = "drive";
inline constexpr auto wow = "wow";
inline constexpr auto flutter = "flutter";
inline constexpr auto lowCut = "lowCut";
inline constexpr auto highCut = "highCut";
inline constexpr auto duck = "duck";
inline constexpr auto send = "send";
inline constexpr auto mix = "mix";
inline constexpr auto output = "output";

inline constexpr float maxDelayMs = 4000.0f;

// Note values for tempo sync, in quarter notes (T = triplet, D = dotted).
inline constexpr std::array divisionBeats { 0.125f, 0.25f * 2.0f / 3.0f, 0.25f, 0.375f, 0.5f * 2.0f / 3.0f, 0.5f, 0.75f,
                                            2.0f / 3.0f, 1.0f, 1.5f, 4.0f / 3.0f, 2.0f, 3.0f, 4.0f };
inline const juce::StringArray divisionNames { "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D",
                                               "1/4T", "1/4", "1/4D", "1/2T", "1/2", "1/2D", "1/1" };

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
                  .withStringFromValueFunction ([] (float v, int)
                                                { return v >= 1000.0f ? String (v / 1000.0f, 2) + " s" : String (roundToInt (v)) + " ms"; });

    NormalisableRange<float> timeRange (10.0f, 2000.0f, 1.0f);
    timeRange.setSkewForCentre (300.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { time, 1 }, "Time", timeRange, 375.0f, ms));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { sync, 1 }, "Sync", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { division, 1 }, "Note", divisionNames, 6)); // 1/8D

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { feedback, 1 }, "Feedback", NormalisableRange<float> (0.0f, 110.0f, 0.5f), 35.0f, percent));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pingPong, 1 }, "Ping-Pong", false));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { drive, 1 }, "Drive", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 30.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { wow, 1 }, "Wow", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 20.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { flutter, 1 }, "Flutter", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 20.0f, percent));

    NormalisableRange<float> lowCutRange (20.0f, 1000.0f, 1.0f);
    lowCutRange.setSkewForCentre (150.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowCut, 1 }, "Low Cut", lowCutRange, 150.0f, hz));
    NormalisableRange<float> highCutRange (1000.0f, 20000.0f, 10.0f);
    highCutRange.setSkewForCentre (5000.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highCut, 1 }, "High Cut", highCutRange, 5000.0f, hz));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { duck, 1 }, "Duck", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, percent));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { send, 1 }, "Send", true));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 30.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { output, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    return layout;
}

} // namespace echodeck::params
