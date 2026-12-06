#pragma once

#include "Parameters.h"

#include <initializer_list>
#include <utility>
#include <vector>

// Factory presets. Each preset starts from the parameter defaults and changes
// the listed values (plain parameter values, choices as index, bools as 0/1).
// Starting points tuned on paper for rap vocals recorded around -18 dBFS RMS;
// adjust by ear.

namespace flow::presets
{

struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<Preset>& all()
{
    using namespace params;
    static const std::vector<Preset> list {
        { "Init", {} },

        { "Rap Lead - Aggressive",
          { { preHpf, 4 }, { preCharacter, 1 }, { preDrive, 35 },
            { lfGain, -2.0f }, { lfFreq, 120 },
            { lmfGain, -3.0f }, { lmfFreq, 320 }, { lmfQ, 1.2f },
            { hmfGain, 4.0f }, { hmfFreq, 4000 }, { hmfQ, 0.9f },
            { hfGain, 3.0f }, { hfFreq, 12000 },
            { fetInput, 6.0f }, { fetOutput, 3.0f }, { fetAttack, 0.1f }, { fetRelease, 100 }, { fetRatio, 1 },
            { optoPeak, 35 }, { optoGain, 12.5f },
            { deFreq, 6500 }, { deThreshold, -32.0f } } },

        { "Rap Lead - Smooth",
          { { preHpf, 3 }, { preCharacter, 2 }, { preDrive, 25 },
            { lmfGain, -2.0f }, { lmfFreq, 280 },
            { hmfGain, 2.5f }, { hmfFreq, 3200 },
            { hfGain, 2.0f }, { hfFreq, 11000 },
            { fetInput, 0.0f }, { fetAttack, 0.3f }, { fetRelease, 200 }, { fetRatio, 0 },
            { optoPeak, 45 }, { optoGain, 13.5f },
            { deFreq, 6000 }, { deThreshold, -30.0f } } },

        { "Ad-libs",
          { { preHpf, 6 }, { preCharacter, 1 }, { preDrive, 45 },
            { lfGain, -4.0f }, { lfFreq, 150 },
            { lmfGain, -3.0f }, { lmfFreq, 400 },
            { hmfGain, 5.0f }, { hmfFreq, 3000 }, { hmfQ, 1.5f },
            { hfGain, 2.0f },
            { fetInput, 0.0f }, { fetOutput, 4.0f }, { fetAttack, 0.05f }, { fetRelease, 80 }, { fetRatio, 4 },
            { optoPeak, 20 }, { optoGain, 16.5f },
            { deFreq, 6500 }, { deThreshold, -28.0f } } },

        { "Doubles",
          { { preHpf, 5 }, { preCharacter, 2 }, { preDrive, 20 },
            { lfGain, -3.0f }, { lfFreq, 150 },
            { lmfGain, -2.0f }, { lmfFreq, 300 },
            { hmfGain, 1.0f },
            { hfGain, -1.0f }, { hfFreq, 9000 },
            { fetInput, 8.0f }, { fetOutput, 4.0f }, { fetRatio, 0 },
            { optoPeak, 50 }, { optoGain, 15.0f },
            { deFreq, 5500 }, { deThreshold, -36.0f } } },

        { "Hook",
          { { preHpf, 4 }, { preCharacter, 2 }, { preDrive, 30 },
            { lmfGain, -2.0f }, { lmfFreq, 300 },
            { hmfGain, 3.0f }, { hmfFreq, 3000 },
            { hfGain, 4.0f }, { hfFreq, 12000 },
            { fetInput, 3.0f }, { fetRatio, 0 },
            { optoPeak, 40 }, { optoGain, 12.0f },
            { deFreq, 6500 }, { deThreshold, -30.0f } } },

        // Version 2: presets that use the gate, the parallel mix and the clipper.
        // Appended so the program numbers of the older presets stay the same.

        // Fast, dense verses: hard and quick FET, the expander pulls breaths and
        // bleed down between words, the clipper catches the plosives.
        { "Rap Lead - Rapid Fire",
          { { preHpf, 5 }, { preCharacter, 1 }, { preDrive, 40 },
            { gateOn, 1 }, { gateExpander, 1 }, { gateThreshold, -50.0f }, { gateRange, 12.0f }, { gateRelease, 80 },
            { lfGain, -2.0f }, { lfFreq, 120 },
            { lmfGain, -3.0f }, { lmfFreq, 350 }, { lmfQ, 1.4f },
            { hmfGain, 4.5f }, { hmfFreq, 3800 },
            { hfGain, 3.0f }, { hfFreq, 12000 },
            { fetInput, 8.0f }, { fetOutput, 3.0f }, { fetAttack, 0.05f }, { fetRelease, 60 }, { fetRatio, 1 },
            { optoPeak, 30 }, { optoGain, 11.0f },
            { deFreq, 6800 }, { deThreshold, -30.0f },
            { clipOn, 1 }, { clipCeiling, -1.0f }, { clipSoft, 40 } } },

        // Smashed FET under the dry vocal: in your face, but the transients stay.
        { "Rap Lead - Parallel Smash",
          { { preHpf, 4 }, { preCharacter, 1 }, { preDrive, 30 },
            { lmfGain, -2.5f }, { lmfFreq, 300 },
            { hmfGain, 3.0f }, { hmfFreq, 3500 },
            { hfGain, 3.0f }, { hfFreq, 12000 },
            { fetInput, 12.0f }, { fetOutput, 6.0f }, { fetAttack, 0.02f }, { fetRelease, 50 }, { fetRatio, 4 },
            { optoPeak, 25 }, { optoGain, 13.0f },
            { dynMix, 45 }, { outGain, 2.8f },
            { deFreq, 6500 }, { deThreshold, -31.0f },
            { clipOn, 1 }, { clipCeiling, -1.0f }, { clipSoft, 60 } } },

        // Calmer verses and story parts: gentle levelling, clear and close.
        { "Verse - Storytelling",
          { { preHpf, 4 }, { preCharacter, 2 }, { preDrive, 20 },
            { gateOn, 1 }, { gateExpander, 1 }, { gateThreshold, -55.0f }, { gateRange, 8.0f }, { gateRelease, 150 },
            { lmfGain, -2.0f }, { lmfFreq, 280 },
            { hmfGain, 2.0f }, { hmfFreq, 3200 },
            { hfGain, 2.5f }, { hfFreq, 11000 },
            { fetInput, 2.0f }, { fetAttack, 0.4f }, { fetRelease, 250 }, { fetRatio, 0 },
            { optoPeak, 40 }, { optoGain, 12.8f },
            { dynMix, 80 },
            { deFreq, 6200 }, { deThreshold, -32.0f } } },

        // Stacked doubles: the gate cuts the tails so the stack ends together,
        // thin lows and dull top so the lead stays in front.
        { "Doubles - Tight",
          { { preHpf, 6 }, { preCharacter, 2 }, { preDrive, 20 },
            { gateOn, 1 }, { gateThreshold, -40.0f }, { gateRange, 30.0f }, { gateRelease, 60 },
            { lfGain, -4.0f }, { lfFreq, 180 },
            { lmfGain, -3.0f }, { lmfFreq, 400 },
            { hmfGain, 1.0f },
            { hfGain, -2.0f }, { hfFreq, 8000 },
            { fetInput, 10.0f }, { fetOutput, 4.0f }, { fetAttack, 0.2f }, { fetRelease, 100 }, { fetRatio, 2 },
            { optoPeak, 55 }, { optoGain, 17.0f },
            { deFreq, 5500 }, { deThreshold, -38.0f } } },

        // Shouted ad-libs: tube drive, honky mids, smashed and clipped.
        { "Ad-libs - Shout",
          { { preHpf, 7 }, { preCharacter, 2 }, { preDrive, 70 },
            { gateOn, 1 }, { gateExpander, 1 }, { gateThreshold, -45.0f }, { gateRange, 15.0f }, { gateRelease, 100 },
            { lfGain, -6.0f }, { lfFreq, 200 },
            { lmfGain, 3.0f }, { lmfFreq, 1200 }, { lmfQ, 0.8f },
            { hmfGain, 5.0f }, { hmfFreq, 2800 },
            { hfGain, -2.0f }, { hfFreq, 10000 },
            { fetInput, 6.0f }, { fetOutput, 6.0f }, { fetAttack, 0.05f }, { fetRelease, 80 }, { fetRatio, 4 },
            { optoPeak, 30 }, { optoGain, 15.0f },
            { deFreq, 6000 }, { deThreshold, -28.0f },
            { clipOn, 1 }, { clipCeiling, -2.0f }, { clipSoft, 70 } } },

        // Lo-fi phone band for ad-libs and intros. EQ after the dynamics, so the
        // compressors do not pump on the lows that the band removes anyway.
        { "Ad-libs - Phone",
          { { preHpf, 7 }, { preCharacter, 1 }, { preDrive, 60 },
            { eqPost, 1 },
            { lfGain, -12.0f }, { lfFreq, 350 },
            { lmfGain, 6.0f }, { lmfFreq, 1500 }, { lmfQ, 1.0f },
            { hmfGain, 3.0f }, { hmfFreq, 3000 }, { hmfQ, 2.0f },
            { hfGain, -15.0f }, { hfFreq, 4500 },
            { fetInput, 6.0f }, { fetOutput, 2.0f }, { fetRatio, 1 },
            { optoPeak, 30 }, { optoGain, 12.7f },
            { deFreq, 6000 }, { deThreshold, -24.0f } } },
    };
    return list;
}

} // namespace flow::presets
