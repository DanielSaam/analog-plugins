#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Parameter IDs are stored in users' sessions: never rename or remove one.

namespace flow::params
{

// Preamp
inline constexpr auto preOn = "preOn";
inline constexpr auto preGain = "preGain";
inline constexpr auto prePhase = "prePhase";
inline constexpr auto preHpf = "preHpf";
inline constexpr auto preCharacter = "preChar";
inline constexpr auto preDrive = "preDrive";

// Gate (added in version 2)
inline constexpr auto gateOn = "gateOn";
inline constexpr auto gateThreshold = "gateThresh";
inline constexpr auto gateRange = "gateRange";
inline constexpr auto gateRelease = "gateRelease";
inline constexpr auto gateExpander = "gateExp";

// EQ
inline constexpr auto eqOn = "eqOn";
inline constexpr auto eqPost = "eqPost";
inline constexpr auto lfGain = "lfGain";
inline constexpr auto lfFreq = "lfFreq";
inline constexpr auto lmfGain = "lmfGain";
inline constexpr auto lmfFreq = "lmfFreq";
inline constexpr auto lmfQ = "lmfQ";
inline constexpr auto hmfGain = "hmfGain";
inline constexpr auto hmfFreq = "hmfFreq";
inline constexpr auto hmfQ = "hmfQ";
inline constexpr auto hfGain = "hfGain";
inline constexpr auto hfFreq = "hfFreq";

// FET compressor
inline constexpr auto fetOn = "fetOn";
inline constexpr auto fetInput = "fetInput";
inline constexpr auto fetOutput = "fetOutput";
inline constexpr auto fetAttack = "fetAttack";
inline constexpr auto fetRelease = "fetRelease";
inline constexpr auto fetRatio = "fetRatio";

// Opto compressor
inline constexpr auto optoOn = "optoOn";
inline constexpr auto optoPeak = "optoPeak";
inline constexpr auto optoGain = "optoGain";

// De-esser
inline constexpr auto deOn = "deOn";
inline constexpr auto deFreq = "deFreq";
inline constexpr auto deThreshold = "deThresh";
inline constexpr auto deListen = "deListen";

// Output
inline constexpr auto outGain = "outGain";
inline constexpr auto dynMix = "dynMix";       // parallel mix of FET + Opto (version 2)
inline constexpr auto clipOn = "clipOn";       // version 2
inline constexpr auto clipCeiling = "clipCeil";
inline constexpr auto clipSoft = "clipSoft";

inline constexpr std::array hpfValuesHz { 0.0f, 40.0f, 60.0f, 80.0f, 100.0f, 120.0f, 150.0f, 200.0f };
inline constexpr std::array fetRatioValues { 4.0f, 8.0f, 12.0f, 20.0f }; // index 4 = Smash

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto db = AudioParameterFloatAttributes()
                        .withLabel ("dB")
                        .withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; });
    const auto hz = AudioParameterFloatAttributes()
                        .withLabel ("Hz")
                        .withStringFromValueFunction ([] (float v, int)
                                                      { return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                                                                            : String (roundToInt (v)) + " Hz"; });
    const auto plain = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2); });
    const auto percent = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    const auto msText = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                                                                    { return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " us"
                                                                                                      : String (roundToInt (v)) + " ms"; });

    auto logRange = [] (float lo, float hi, float step = 0.0f)
    {
        NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    };

    auto addBool = [&] (const char* id, const char* name, bool def)
    { layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    // Preamp
    addBool (preOn, "Preamp On", true);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { preGain, 1 }, "Preamp Gain", NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 0.0f, db));
    addBool (prePhase, "Phase Invert", false);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { preHpf, 1 }, "HPF",
                                                        StringArray { "Off", "40 Hz", "60 Hz", "80 Hz", "100 Hz", "120 Hz", "150 Hz", "200 Hz" }, 3));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { preCharacter, 1 }, "Character", StringArray { "Clean", "Iron", "Tube" }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { preDrive, 1 }, "Drive", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 20.0f, percent));

    // Gate: version hint 2, these parameters came after the first release.
    auto addBool2 = [&] (const char* id, const char* name, bool def)
    { layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 2 }, name, def)); };
    addBool2 (gateOn, "Gate On", false);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { gateThreshold, 2 }, "Gate Threshold", NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -45.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { gateRange, 2 }, "Gate Range", NormalisableRange<float> (0.0f, 80.0f, 0.1f), 20.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
                                                                                                                                    { return String (v, 1) + " dB"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { gateRelease, 2 }, "Gate Release", logRange (10.0f, 2000.0f, 1.0f), 150.0f, msText));
    addBool2 (gateExpander, "Gate Expander Mode", false);

    // EQ
    addBool (eqOn, "EQ On", true);
    addBool (eqPost, "EQ Post Dynamics", false);
    const NormalisableRange<float> eqGain (-15.0f, 15.0f, 0.1f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfGain, 1 }, "LF Gain", eqGain, 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfFreq, 1 }, "LF Freq", logRange (30.0f, 450.0f, 1.0f), 100.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lmfGain, 1 }, "LMF Gain", eqGain, 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lmfFreq, 1 }, "LMF Freq", logRange (100.0f, 2000.0f, 1.0f), 300.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lmfQ, 1 }, "LMF Q", logRange (0.4f, 4.0f, 0.01f), 1.0f, plain));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { hmfGain, 1 }, "HMF Gain", eqGain, 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { hmfFreq, 1 }, "HMF Freq", logRange (600.0f, 8000.0f, 1.0f), 3500.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { hmfQ, 1 }, "HMF Q", logRange (0.4f, 4.0f, 0.01f), 1.0f, plain));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { hfGain, 1 }, "HF Gain", eqGain, 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { hfFreq, 1 }, "HF Freq", logRange (2000.0f, 18000.0f, 1.0f), 10000.0f, hz));

    // FET
    addBool (fetOn, "FET On", true);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { fetInput, 1 }, "FET Input", NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { fetOutput, 1 }, "FET Output", NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 4.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { fetAttack, 1 }, "FET Attack", logRange (0.02f, 0.8f, 0.001f), 0.2f, msText));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { fetRelease, 1 }, "FET Release", logRange (50.0f, 1100.0f, 1.0f), 150.0f, msText));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { fetRatio, 1 }, "FET Ratio", StringArray { "4:1", "8:1", "12:1", "20:1", "Smash" }, 0));

    // Opto
    addBool (optoOn, "Opto On", true);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { optoPeak, 1 }, "Peak Reduction", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 30.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { optoGain, 1 }, "Opto Gain", NormalisableRange<float> (0.0f, 24.0f, 0.1f), 9.0f, db));

    // De-esser
    addBool (deOn, "De-Esser On", true);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { deFreq, 1 }, "De-Ess Freq", logRange (3000.0f, 10000.0f, 1.0f), 6000.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { deThreshold, 1 }, "De-Ess Threshold", NormalisableRange<float> (-50.0f, 0.0f, 0.1f), -30.0f, db));
    addBool (deListen, "De-Ess Listen", false);

    // Output
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { outGain, 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { dynMix, 2 }, "Parallel Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, percent));
    addBool2 (clipOn, "Clipper On", false);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { clipCeiling, 2 }, "Clip Ceiling", NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -1.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { clipSoft, 2 }, "Clip Softness", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f, percent));

    return layout;
}

} // namespace flow::params
