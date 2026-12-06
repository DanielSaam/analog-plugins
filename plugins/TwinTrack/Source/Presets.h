#pragma once

#include "Parameters.h"

#include <utility>
#include <vector>

// Factory presets. Each preset starts from the parameter defaults and changes the listed
// values (plain parameter values, choices as index, bools as 0/1). Saved sessions store the
// program index: only append new presets, never reorder.

namespace twintrack::presets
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

        // A second take tucked behind the lead: verses, tight rap doubles.
        { "Tight Double",
          { { detune, 7.0f }, { time, 14.0f }, { drift, 30.0f }, { lowCut, 150.0f }, { width, 90.0f }, { mix, 30.0f } } },

        // Hooks: four takes around the lead, wide and thick.
        { "Wide Hook",
          { { voices, 1.0f }, { detune, 14.0f }, { time, 22.0f }, { drift, 45.0f }, { lowCut, 180.0f },
            { highCut, 11000.0f }, { mix, 45.0f } } },

        // Ad-libs: further out, later and darker, so they sit behind the lead.
        { "Ad-Lib Spread",
          { { detune, 18.0f }, { time, 32.0f }, { drift, 60.0f }, { lowCut, 250.0f }, { highCut, 8000.0f }, { mix, 50.0f } } },

        // Background vocals and stacks: more detune and movement, a soft chorus.
        { "Stack Chorus",
          { { voices, 1.0f }, { detune, 26.0f }, { time, 18.0f }, { drift, 80.0f }, { lowCut, 200.0f },
            { highCut, 9500.0f }, { width, 80.0f }, { mix, 40.0f } } },

        // Just a little width on a lead that has to stay in the middle.
        { "Subtle Width",
          { { detune, 5.0f }, { time, 12.0f }, { drift, 20.0f }, { highCut, 14000.0f }, { width, 70.0f }, { mix, 22.0f } } },

        // Only the doubles, to print them on their own track and mix them there.
        { "Doubles Only", { { mix, 100.0f } } },
    };
    return list;
}

} // namespace twintrack::presets
