#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace analog::plugin
{

// Replaces the processor state and makes sure every parameter really ends up at the
// restored value.
//
// AudioProcessorValueTreeState skips a parameter whose stored value equals its cached
// (snapped) value. A host may set a bool or choice parameter to an in-between normalised
// value such as 0.13, which snaps to the same step as the restored state, so the parameter
// would keep reporting 0.13 after the restore. pluginval's state restoration test catches
// exactly this. Afterwards each parameter is pushed to the normalised form of the value
// held by the state.
inline void replaceStateAndSync (juce::AudioProcessorValueTreeState& state, const juce::ValueTree& newState)
{
    state.replaceState (newState);

    for (auto* p : state.processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (ranged == nullptr)
            continue;

        auto* raw = state.getRawParameterValue (ranged->getParameterID());
        if (raw == nullptr)
            continue;

        const auto normalised = ranged->convertTo0to1 (raw->load());
        if (! juce::approximatelyEqual (ranged->getValue(), normalised))
            ranged->setValueNotifyingHost (normalised);
    }
}

} // namespace analog::plugin
