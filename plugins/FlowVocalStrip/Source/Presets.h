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
    };
    return list;
}

} // namespace flow::presets
