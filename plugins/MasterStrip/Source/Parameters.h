#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Parameter IDs are part of the saved state of every session that uses the
// plugin: never rename or remove one, only add new ones (and bump the version
// hint passed to ParameterID for new ones).

namespace masterstrip::params
{

// Input / tape
inline constexpr auto input = "input";
inline constexpr auto tapeOn = "tapeOn";
inline constexpr auto tapeDrive = "tapeDrive";

// Passive EQ
inline constexpr auto eqOn = "eqOn";
inline constexpr auto eqMode = "eqMode";
inline constexpr auto lowFreq = "lowFreq";
inline constexpr auto lowBoost = "lowBoost";
inline constexpr auto lowAtten = "lowAtten";
inline constexpr auto highFreq = "highFreq";
inline constexpr auto highBoost = "highBoost";
inline constexpr auto highAttenFreq = "highAttenFreq";
inline constexpr auto highAtten = "highAtten";

// Glue compressor
inline constexpr auto compOn = "compOn";
inline constexpr auto compThreshold = "compThreshold";
inline constexpr auto compRatio = "compRatio";
inline constexpr auto compAttack = "compAttack";
inline constexpr auto compRelease = "compRelease";
inline constexpr auto compMakeup = "compMakeup";
inline constexpr auto compScHpf = "compScHpf";
inline constexpr auto compMix = "compMix";

// Stereo
inline constexpr auto stereoOn = "stereoOn";
inline constexpr auto width = "width";
inline constexpr auto monoBass = "monoBass";

// Limiter
inline constexpr auto limiterOn = "limiterOn";
inline constexpr auto limitGain = "limitGain";
inline constexpr auto ceiling = "ceiling";
inline constexpr auto limitRelease = "limitRelease";
inline constexpr auto clip = "clip";

// Stepped controls. Saved sessions store the index: only append.
inline constexpr std::array lowFreqValues { 20.0f, 30.0f, 60.0f, 100.0f };
inline constexpr std::array highFreqValues { 3000.0f, 4000.0f, 5000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f };
inline constexpr std::array highAttenFreqValues { 5000.0f, 10000.0f, 20000.0f };
inline constexpr std::array ratioValues { 1.5f, 2.0f, 4.0f };
inline constexpr std::array attackValuesMs { 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };
inline constexpr std::array releaseValuesMs { 100.0f, 300.0f, 600.0f, 1200.0f }; // last choice: Auto
inline constexpr std::array scHpfValuesHz { 0.0f, 60.0f, 90.0f, 150.0f };          // 0 = off
inline constexpr std::array monoBassValuesHz { 0.0f, 60.0f, 90.0f, 120.0f, 150.0f, 200.0f }; // 0 = off

inline constexpr float compKneeDb = 4.0f;

inline const juce::StringArray eqModeNames { "Stereo", "Mid", "Side" };

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto db = [] (int decimals)
    {
        return AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([decimals] (float v, int) { return (v > 0.0f ? "+" : "") + String (v, decimals) + " dB"; });
    };
    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto steps = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto ms = AudioParameterFloatAttributes()
                  .withLabel ("ms")
                  .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; });

    // Input / tape
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { input, 1 }, "Input", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db (1)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { tapeOn, 1 }, "Tape In", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { tapeDrive, 1 }, "Tape Drive", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 25.0f, percent));

    // EQ
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { eqOn, 1 }, "EQ In", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { eqMode, 1 }, "EQ Mode", eqModeNames, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lowFreq, 1 }, "Low Freq", StringArray { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowBoost, 1 }, "Low Boost", NormalisableRange<float> (0.0f, 10.0f, 0.1f), 0.0f, steps));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowAtten, 1 }, "Low Atten", NormalisableRange<float> (0.0f, 10.0f, 0.1f), 0.0f, steps));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { highFreq, 1 }, "High Freq",
                                                        StringArray { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 4));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highBoost, 1 }, "High Boost", NormalisableRange<float> (0.0f, 10.0f, 0.1f), 0.0f, steps));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { highAttenFreq, 1 }, "Atten Sel", StringArray { "5 kHz", "10 kHz", "20 kHz" }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highAtten, 1 }, "High Atten", NormalisableRange<float> (0.0f, 10.0f, 0.1f), 0.0f, steps));

    // Compressor
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { compOn, 1 }, "Comp In", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { compThreshold, 1 }, "Threshold", NormalisableRange<float> (-30.0f, 0.0f, 0.1f), -10.0f, db (1)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { compRatio, 1 }, "Ratio", StringArray { "1.5:1", "2:1", "4:1" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { compAttack, 1 }, "Attack", StringArray { "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 3));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { compRelease, 1 }, "Release", StringArray { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto" }, 4));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { compMakeup, 1 }, "Makeup", NormalisableRange<float> (0.0f, 12.0f, 0.1f), 0.0f, db (1)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { compScHpf, 1 }, "SC HPF", StringArray { "Off", "60 Hz", "90 Hz", "150 Hz" }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { compMix, 1 }, "Comp Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, percent));

    // Stereo
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { stereoOn, 1 }, "Stereo In", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { width, 1 }, "Width", NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, percent));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { monoBass, 1 }, "Mono Bass",
                                                        StringArray { "Off", "60 Hz", "90 Hz", "120 Hz", "150 Hz", "200 Hz" }, 0));

    // Limiter
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { limiterOn, 1 }, "Limiter In", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { limitGain, 1 }, "Limit Gain", NormalisableRange<float> (0.0f, 18.0f, 0.1f), 0.0f, db (1)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ceiling, 1 }, "Ceiling", NormalisableRange<float> (-6.0f, 0.0f, 0.1f), -1.0f,
                                                       AudioParameterFloatAttributes()
                                                           .withLabel ("dBTP")
                                                           .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dBTP"; })));
    NormalisableRange<float> releaseRange (10.0f, 1000.0f, 1.0f);
    releaseRange.setSkewForCentre (100.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { limitRelease, 1 }, "Limit Release", releaseRange, 100.0f, ms));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { clip, 1 }, "Clip", false));

    return layout;
}

} // namespace masterstrip::params
