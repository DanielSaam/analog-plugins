#pragma once

#include "PluginProcessor.h"

#include <analog/gui/AnalogLookAndFeel.h>
#include <analog/gui/LedMeter.h>
#include <analog/gui/NeedleMeter.h>

class FlowVocalStripEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FlowVocalStripEditor (FlowVocalStripProcessor&);
    ~FlowVocalStripEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    struct Button
    {
        juce::TextButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    struct Section
    {
        juce::String title;
        juce::Rectangle<int> bounds;
    };

    void timerCallback() override;

    void addKnob (Knob&, const char* paramId, const juce::String& label, juce::Colour cap);
    void addButton (Button&, const char* paramId, const juce::String& text, juce::Colour lamp);
    void placeKnob (Knob&, juce::Rectangle<int> cell);
    juce::Rectangle<int> scaled (int x, int y, int w, int h) const;
    int px (float v) const;

    void drawSection (juce::Graphics&, const Section&) const;

    FlowVocalStripProcessor& processor;
    analog::gui::AnalogLookAndFeel lookAndFeel;

    juce::ComboBox presetBox;

    // Preamp
    Knob preGain, preDrive, preCharacter, preHpf;
    Button preOn, prePhase;
    // EQ
    Knob hfGain, hfFreq, hmfGain, hmfFreq, hmfQ, lmfGain, lmfFreq, lmfQ, lfGain, lfFreq;
    Button eqOn, eqPost;
    juce::Label hfName, hmfName, lmfName, lfName;
    // FET
    Knob fetInput, fetOutput, fetRatio, fetAttack, fetRelease;
    Button fetOn;
    analog::gui::NeedleMeter fetMeter;
    // Opto
    Knob optoPeak, optoGain;
    Button optoOn;
    analog::gui::NeedleMeter optoMeter;
    // De-esser
    Knob deFreq, deThreshold;
    Button deOn, deListen;
    analog::gui::LedMeter deMeter;
    juce::Label deMeterLabel;
    // Output
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> faderAttachment;
    analog::gui::LedMeter outMeter;

    std::vector<Section> sections;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlowVocalStripEditor)
};
