#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Parameter IDs are part of the saved state of every session that uses the
// plugin: never rename or remove one, only add new ones (and bump the version
// hint passed to ParameterID for new ones).

namespace subvolt::params
{

// Voice
inline constexpr auto mode = "mode";
inline constexpr auto glide = "glide";
inline constexpr auto bendRange = "bendRange";
inline constexpr auto velFilter = "velFilter";
inline constexpr auto velAmp = "velAmp";

// Oscillators
inline constexpr auto osc1Wave = "osc1Wave";
inline constexpr auto osc1Octave = "osc1Octave";
inline constexpr auto osc1Level = "osc1Level";
inline constexpr auto osc2Wave = "osc2Wave";
inline constexpr auto osc2Octave = "osc2Octave";
inline constexpr auto osc2Semi = "osc2Semi";
inline constexpr auto osc2Detune = "osc2Detune";
inline constexpr auto osc2Level = "osc2Level";
inline constexpr auto subWave = "subWave";
inline constexpr auto subLevel = "subLevel";
inline constexpr auto noise = "noise";

// Filter and its envelope
inline constexpr auto cutoff = "cutoff";
inline constexpr auto resonance = "resonance";
inline constexpr auto drive = "drive";
inline constexpr auto keyTrack = "keyTrack";
inline constexpr auto envAmount = "envAmount";
inline constexpr auto envPitch = "envPitch";
inline constexpr auto filterAttack = "filterAttack";
inline constexpr auto filterDecay = "filterDecay";
inline constexpr auto filterSustain = "filterSustain";
inline constexpr auto filterRelease = "filterRelease";

// Amp envelope
inline constexpr auto ampAttack = "ampAttack";
inline constexpr auto ampDecay = "ampDecay";
inline constexpr auto ampSustain = "ampSustain";
inline constexpr auto ampRelease = "ampRelease";

// LFO
inline constexpr auto lfoWave = "lfoWave";
inline constexpr auto lfoRate = "lfoRate";
inline constexpr auto lfoSync = "lfoSync";
inline constexpr auto lfoDivision = "lfoDivision";
inline constexpr auto lfoPitch = "lfoPitch";
inline constexpr auto lfoFilter = "lfoFilter";

// Character, effects, output
inline constexpr auto drift = "drift";
inline constexpr auto tape = "tape";
inline constexpr auto chorus = "chorus";
inline constexpr auto echoMix = "echoMix";
inline constexpr auto echoTime = "echoTime";
inline constexpr auto echoFeedback = "echoFeedback";
inline constexpr auto output = "output";

// Choices: saved sessions store the index, so never reorder; only append.
inline const juce::StringArray modeNames { "Poly", "Mono" };
inline const juce::StringArray oscWaveNames { "Saw", "Square", "Triangle", "Sine" };
inline const juce::StringArray subWaveNames { "Sine", "Square" };
inline const juce::StringArray lfoWaveNames { "Sine", "Triangle", "Saw", "Square", "S&H" };
inline const juce::StringArray lfoDivisionNames { "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/4 T",
                                                  "1/8 D", "1/4", "1/4 D", "1/2", "1 Bar", "2 Bars", "4 Bars" };
inline constexpr std::array<double, 14> lfoDivisionBeats { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0,
                                                           0.75, 1.0, 1.5, 2.0, 4.0, 8.0, 16.0 };
inline const juce::StringArray echoTimeNames { "1/16", "1/8 T", "1/8", "1/4 T", "1/8 D", "1/4", "1/4 D", "1/2" };
inline constexpr std::array<double, 8> echoTimeBeats { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0 };

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto bipolar = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)) + " %"; });
    auto db = AudioParameterFloatAttributes()
                  .withLabel ("dB")
                  .withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; });
    auto cents = AudioParameterFloatAttributes()
                     .withLabel ("ct")
                     .withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " ct"; });
    auto semis = AudioParameterFloatAttributes()
                     .withLabel ("st")
                     .withStringFromValueFunction ([] (float v, int) { return String (v, v < 2.0f ? 2 : 1) + " st"; });
    auto ms = AudioParameterFloatAttributes()
                  .withLabel ("ms")
                  .withStringFromValueFunction ([] (float v, int)
                                                { return v >= 1000.0f ? String (v / 1000.0f, 2) + " s" : String (v, v < 10.0f ? 1 : 0) + " ms"; });
    auto hz = AudioParameterFloatAttributes()
                  .withLabel ("Hz")
                  .withStringFromValueFunction ([] (float v, int)
                                                { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (v, v < 100.0f ? 1 : 0) + " Hz"; });
    auto lfoHz = AudioParameterFloatAttributes()
                     .withLabel ("Hz")
                     .withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; });
    auto octave = AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
                                                                             { return (v > 0 ? "+" : "") + String (v) + " oct"; });
    auto semitone = AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
                                                                               { return (v > 0 ? "+" : "") + String (v) + " st"; });

    const auto timeRange = [] (float lo, float hi, float centre)
    {
        NormalisableRange<float> r (lo, hi, 0.1f);
        r.setSkewForCentre (centre);
        return r;
    };
    NormalisableRange<float> glideRange (0.0f, 2000.0f, 1.0f);
    glideRange.setSkewForCentre (200.0f);
    NormalisableRange<float> cutoffRange (20.0f, 20000.0f, 1.0f);
    cutoffRange.setSkewForCentre (630.0f);
    NormalisableRange<float> envPitchRange (0.0f, 24.0f, 0.1f);
    envPitchRange.setSkewForCentre (6.0f);
    NormalisableRange<float> lfoRateRange (0.05f, 20.0f, 0.01f);
    lfoRateRange.setSkewForCentre (2.0f);
    NormalisableRange<float> lfoPitchRange (0.0f, 12.0f, 0.01f);
    lfoPitchRange.setSkewForCentre (1.0f);
    const NormalisableRange<float> unit (0.0f, 100.0f, 1.0f);

    const auto addFloat = [&layout] (const char* id, const char* name, NormalisableRange<float> range, float def,
                                     const AudioParameterFloatAttributes& a)
    { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def, a)); };
    const auto addChoice = [&layout] (const char* id, const char* name, const StringArray& names, int def)
    { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, names, def)); };
    const auto addInt = [&layout] (const char* id, const char* name, int lo, int hi, int def, const AudioParameterIntAttributes& a)
    { layout.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def, a)); };

    addChoice (mode, "Mode", modeNames, 0);
    addFloat (glide, "Glide", glideRange, 0.0f, ms);
    addInt (bendRange, "Bend Range", 1, 24, 2, semitone);
    addFloat (velFilter, "Velocity > Filter", unit, 30.0f, percent);
    addFloat (velAmp, "Velocity > Amp", unit, 50.0f, percent);

    addChoice (osc1Wave, "OSC 1 Wave", oscWaveNames, 0);
    addInt (osc1Octave, "OSC 1 Octave", -2, 2, 0, octave);
    addFloat (osc1Level, "OSC 1 Level", unit, 100.0f, percent);
    addChoice (osc2Wave, "OSC 2 Wave", oscWaveNames, 0);
    addInt (osc2Octave, "OSC 2 Octave", -2, 2, 0, octave);
    addInt (osc2Semi, "OSC 2 Semitone", -12, 12, 0, semitone);
    addFloat (osc2Detune, "OSC 2 Detune", NormalisableRange<float> (-50.0f, 50.0f, 0.1f), 7.0f, cents);
    addFloat (osc2Level, "OSC 2 Level", unit, 0.0f, percent);
    addChoice (subWave, "Sub Wave", subWaveNames, 0);
    addFloat (subLevel, "Sub Level", unit, 0.0f, percent);
    addFloat (noise, "Noise", unit, 0.0f, percent);

    addFloat (cutoff, "Cutoff", cutoffRange, 6000.0f, hz);
    addFloat (resonance, "Resonance", unit, 10.0f, percent);
    addFloat (drive, "Drive", unit, 20.0f, percent);
    addFloat (keyTrack, "Key Track", unit, 50.0f, percent);
    addFloat (envAmount, "Filter Env Amount", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 30.0f, bipolar);
    addFloat (envPitch, "Env > Pitch", envPitchRange, 0.0f, semis);
    addFloat (filterAttack, "Filter Attack", timeRange (0.5f, 10000.0f, 200.0f), 1.0f, ms);
    addFloat (filterDecay, "Filter Decay", timeRange (5.0f, 10000.0f, 600.0f), 400.0f, ms);
    addFloat (filterSustain, "Filter Sustain", unit, 30.0f, percent);
    addFloat (filterRelease, "Filter Release", timeRange (5.0f, 10000.0f, 600.0f), 300.0f, ms);

    addFloat (ampAttack, "Amp Attack", timeRange (0.5f, 10000.0f, 200.0f), 1.0f, ms);
    addFloat (ampDecay, "Amp Decay", timeRange (5.0f, 10000.0f, 600.0f), 300.0f, ms);
    addFloat (ampSustain, "Amp Sustain", unit, 100.0f, percent);
    addFloat (ampRelease, "Amp Release", timeRange (5.0f, 10000.0f, 600.0f), 200.0f, ms);

    addChoice (lfoWave, "LFO Wave", lfoWaveNames, 1);
    addFloat (lfoRate, "LFO Rate", lfoRateRange, 4.0f, lfoHz);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { lfoSync, 1 }, "LFO Sync", false));
    addChoice (lfoDivision, "LFO Division", lfoDivisionNames, 8);
    addFloat (lfoPitch, "LFO > Pitch", lfoPitchRange, 0.0f, semis);
    addFloat (lfoFilter, "LFO > Filter", unit, 0.0f, percent);

    addFloat (drift, "Drift", unit, 25.0f, percent);
    addFloat (tape, "Tape", unit, 20.0f, percent);
    addFloat (chorus, "Chorus", unit, 0.0f, percent);
    addFloat (echoMix, "Echo Mix", unit, 0.0f, percent);
    addChoice (echoTime, "Echo Time", echoTimeNames, 4);
    addFloat (echoFeedback, "Echo Feedback", NormalisableRange<float> (0.0f, 95.0f, 1.0f), 35.0f, percent);
    addFloat (output, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db);

    return layout;
}

} // namespace subvolt::params
