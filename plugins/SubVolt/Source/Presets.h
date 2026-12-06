#pragma once

#include "Parameters.h"

#include <utility>
#include <vector>

// Factory presets. Each preset starts from the parameter defaults and changes the listed
// values (plain parameter values, choices as index, bools as 0/1). Saved sessions store the
// program index: only append new presets, never reorder.
// Levels are matched by a test (tests/plugin/SubVoltTests.cpp): retune "output" after DSP changes.

namespace subvolt::presets
{

struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

// Choice indices, for readability.
namespace wave
{
inline constexpr float saw = 0.0f, square = 1.0f, triangle = 2.0f, sine = 3.0f;
}
namespace lfo
{
inline constexpr float sine = 0.0f, triangle = 1.0f, saw = 2.0f, square = 3.0f, sampleHold = 4.0f;
}
inline constexpr float poly = 0.0f, mono = 1.0f;

inline const std::vector<Preset>& all()
{
    using namespace params;
    static const std::vector<Preset> list {
        { "Init", {} },

        // The trap 808: a sine with its sub, a short pitch drop for the punch, filter drive and
        // tape so it still reads on small speakers. Mono with legato glide: overlap notes to slide.
        { "808 Glide",
          { { mode, mono }, { glide, 90.0f }, { bendRange, 12.0f }, { osc1Wave, wave::sine }, { subLevel, 55.0f },
            { cutoff, 2400.0f }, { resonance, 0.0f }, { drive, 45.0f }, { keyTrack, 0.0f }, { envAmount, 0.0f },
            { envPitch, 7.0f }, { filterAttack, 0.5f }, { filterDecay, 70.0f }, { filterSustain, 0.0f },
            { ampAttack, 0.5f }, { ampDecay, 2500.0f }, { ampSustain, 0.0f }, { ampRelease, 160.0f },
            { velAmp, 20.0f }, { velFilter, 0.0f }, { drift, 10.0f }, { tape, 45.0f }, { output, 1.1f } } },

        // Drill / distorted 808: more drive and tape, a harder punch, a slower slide.
        { "808 Distorted",
          { { mode, mono }, { glide, 140.0f }, { bendRange, 12.0f }, { osc1Wave, wave::sine }, { subLevel, 40.0f },
            { cutoff, 1500.0f }, { resonance, 15.0f }, { drive, 85.0f }, { keyTrack, 0.0f }, { envAmount, 20.0f },
            { envPitch, 10.0f }, { filterAttack, 0.5f }, { filterDecay, 90.0f }, { filterSustain, 0.0f },
            { ampAttack, 0.5f }, { ampDecay, 3000.0f }, { ampSustain, 0.0f }, { ampRelease, 160.0f },
            { velAmp, 20.0f }, { velFilter, 0.0f }, { drift, 10.0f }, { tape, 80.0f }, { output, 3.7f } } },

        // Slow, dark, wide: two detuned saws through a closed filter that opens with the envelope.
        { "Dark Pad",
          { { osc2Level, 80.0f }, { osc2Detune, 12.0f }, { cutoff, 600.0f }, { resonance, 25.0f }, { keyTrack, 40.0f },
            { envAmount, 25.0f }, { filterAttack, 1200.0f }, { filterDecay, 2500.0f }, { filterSustain, 50.0f },
            { filterRelease, 2000.0f }, { ampAttack, 900.0f }, { ampDecay, 1500.0f }, { ampSustain, 85.0f },
            { ampRelease, 2200.0f }, { lfoWave, lfo::triangle }, { lfoRate, 0.3f }, { lfoFilter, 12.0f },
            { velFilter, 20.0f }, { velAmp, 30.0f }, { drift, 45.0f }, { tape, 25.0f }, { chorus, 60.0f },
            { echoMix, 15.0f }, { echoTime, 6.0f }, { echoFeedback, 45.0f }, { output, -0.5f } } },

        // Short and snappy, for melodies and counter lines: the envelope plucks a resonant filter.
        { "Pluck",
          { { osc2Wave, wave::square }, { osc2Octave, 1.0f }, { osc2Level, 40.0f }, { cutoff, 350.0f }, { resonance, 35.0f },
            { envAmount, 60.0f }, { filterAttack, 0.5f }, { filterDecay, 260.0f }, { filterSustain, 0.0f },
            { filterRelease, 200.0f }, { ampAttack, 0.5f }, { ampDecay, 650.0f }, { ampSustain, 0.0f }, { ampRelease, 300.0f },
            { velFilter, 50.0f }, { drift, 20.0f }, { tape, 20.0f }, { chorus, 25.0f }, { echoMix, 22.0f }, { echoTime, 4.0f },
            { echoFeedback, 35.0f }, { output, 4.9f } } },

        // Glassy bell: a sine with a second sine an octave and a fifth up (the 3rd harmonic), long decay.
        { "Bell Lead",
          { { osc1Wave, wave::sine }, { osc2Wave, wave::sine }, { osc2Octave, 1.0f }, { osc2Semi, 7.0f },
            { osc2Detune, 3.0f }, { osc2Level, 55.0f }, { cutoff, 5000.0f }, { resonance, 0.0f }, { envAmount, 0.0f },
            { ampAttack, 0.5f }, { ampDecay, 1400.0f }, { ampSustain, 0.0f }, { ampRelease, 900.0f }, { velAmp, 40.0f },
            { drift, 15.0f }, { tape, 15.0f }, { chorus, 30.0f }, { echoMix, 25.0f }, { echoTime, 4.0f },
            { echoFeedback, 40.0f }, { output, -1.2f } } },

        // Mono lead with legato glide; the mod wheel adds vibrato.
        { "Mono Lead",
          { { mode, mono }, { glide, 40.0f }, { osc2Wave, wave::square }, { osc2Detune, 5.0f }, { osc2Level, 70.0f },
            { cutoff, 1800.0f }, { resonance, 30.0f }, { drive, 40.0f }, { envAmount, 30.0f }, { filterDecay, 500.0f },
            { filterSustain, 40.0f }, { lfoWave, lfo::sine }, { lfoRate, 5.5f }, { drift, 25.0f }, { tape, 30.0f },
            { echoMix, 18.0f }, { echoTime, 4.0f }, { output, -0.9f } } },

        // Clean, round sub bass under a sample: triangle plus sine sub, filter tracks the keys.
        { "Sub Bass",
          { { mode, mono }, { osc1Wave, wave::triangle }, { subLevel, 80.0f }, { cutoff, 400.0f }, { resonance, 0.0f },
            { drive, 10.0f }, { keyTrack, 50.0f }, { envAmount, 0.0f }, { ampAttack, 2.0f }, { ampDecay, 300.0f },
            { ampSustain, 100.0f }, { ampRelease, 120.0f }, { velAmp, 20.0f }, { velFilter, 0.0f }, { drift, 10.0f },
            { tape, 20.0f }, { output, 2.7f } } },

        // Drill / UK bass: two saws an octave down beating against each other, a slow synced filter wobble.
        { "Reese Bass",
          { { mode, mono }, { glide, 60.0f }, { osc1Octave, -1.0f }, { osc2Octave, -1.0f }, { osc2Detune, 22.0f },
            { osc2Level, 100.0f }, { subLevel, 50.0f }, { cutoff, 700.0f }, { resonance, 20.0f }, { drive, 50.0f },
            { keyTrack, 30.0f }, { envAmount, 0.0f }, { lfoWave, lfo::sine }, { lfoSync, 1.0f }, { lfoDivision, 10.0f },
            { lfoFilter, 15.0f }, { velFilter, 10.0f }, { drift, 30.0f }, { tape, 40.0f }, { output, 0.4f } } },

        // Brass stab for hooks: fat saws, a filter that swells and settles.
        { "Brass Stab",
          { { osc2Level, 90.0f }, { osc2Detune, 8.0f }, { cutoff, 500.0f }, { resonance, 15.0f }, { drive, 30.0f },
            { envAmount, 55.0f }, { filterAttack, 30.0f }, { filterDecay, 300.0f }, { filterSustain, 40.0f },
            { ampAttack, 10.0f }, { ampDecay, 400.0f }, { ampSustain, 70.0f }, { ampRelease, 200.0f }, { velFilter, 40.0f },
            { drift, 30.0f }, { tape, 30.0f }, { chorus, 20.0f }, { output, 0.2f } } },

        // Soft keys for soul and boom-bap loops: triangle with a quiet sine above, chorus and tape.
        { "Dusty Keys",
          { { osc1Wave, wave::triangle }, { osc2Wave, wave::sine }, { osc2Octave, 1.0f }, { osc2Level, 30.0f },
            { cutoff, 2500.0f }, { resonance, 0.0f }, { envAmount, 15.0f }, { filterDecay, 900.0f }, { filterSustain, 20.0f },
            { ampAttack, 1.0f }, { ampDecay, 1800.0f }, { ampSustain, 20.0f }, { ampRelease, 500.0f }, { velAmp, 70.0f },
            { velFilter, 40.0f }, { lfoWave, lfo::sine }, { lfoRate, 4.5f }, { lfoPitch, 0.06f }, { drift, 50.0f },
            { tape, 45.0f }, { chorus, 50.0f }, { output, 2.5f } } },

        // Wide strings for dark intros: detuned saws, slow attack, a lot of chorus.
        { "Night Strings",
          { { osc2Level, 85.0f }, { osc2Detune, 15.0f }, { cutoff, 2200.0f }, { resonance, 5.0f }, { keyTrack, 60.0f },
            { envAmount, 10.0f }, { ampAttack, 600.0f }, { ampDecay, 1000.0f }, { ampSustain, 90.0f }, { ampRelease, 1500.0f },
            { velAmp, 30.0f }, { lfoWave, lfo::sine }, { lfoRate, 5.0f }, { lfoPitch, 0.05f }, { drift, 40.0f },
            { tape, 20.0f }, { chorus, 80.0f }, { echoMix, 12.0f }, { echoTime, 6.0f }, { echoFeedback, 40.0f },
            { output, -2.0f } } },
    };
    return list;
}

} // namespace subvolt::presets
