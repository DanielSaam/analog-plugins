#pragma once

#include "PluginProcessor.h"

#include <analog/gui/AnalogLookAndFeel.h>
#include <analog/gui/NeedleMeter.h>

class BusCompEditor : public juce::AudioProcessorEditor
{
public:
    explicit BusCompEditor (BusCompProcessor&);
    ~BusCompEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void addKnob (Knob& knob, const juce::String& paramId, const juce::String& name, juce::Colour cap);

    BusCompProcessor& processor;
    analog::gui::AnalogLookAndFeel lookAndFeel;

    Knob threshold, ratio, attack, release, makeup, hpf, drive, mix;
    analog::gui::NeedleMeter meter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BusCompEditor)
};
