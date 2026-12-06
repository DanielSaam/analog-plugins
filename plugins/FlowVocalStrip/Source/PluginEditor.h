#pragma once

#include "PluginProcessor.h"

#include "FlowLookAndFeel.h"

#include <analog/gui/LedMeter.h>
#include <analog/gui/NeedleMeter.h>
#include <analog/gui/VuMeter.h>

class FlowVocalStripEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FlowVocalStripEditor (FlowVocalStripProcessor&);
    ~FlowVocalStripEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    /** The editor layout in base (unscaled) coordinates, for tools/gui-render/flow_assets.py,
        which renders the panel to fit it. Call with the editor at its base size. */
    juce::var describeLayout() const;

    static constexpr int baseWidth = 1318;
    static constexpr int baseHeight = 660;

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

    void addKnob (Knob&, const char* paramId, const juce::String& label, juce::Colour cap, const char* style);
    void addButton (Button&, const char* paramId, const juce::String& text, juce::Colour lamp);
    void placeKnob (Knob&, juce::Rectangle<int> cell);
    juce::Rectangle<int> scaled (int x, int y, int w, int h) const;
    int px (float v) const;

    void drawSection (juce::Graphics&, const Section&) const;
    void paintVectorPanel (juce::Graphics&);
    void drawLegends (juce::Graphics&, float scale) const;
    void drawKnobScale (juce::Graphics&, const Knob&, float scale) const;
    void rebuildLegendLayer (float physicalScale);
    std::vector<const Knob*> allKnobs() const;
    std::vector<const Button*> allButtons() const;

    FlowVocalStripProcessor& processor;
    flow::gui::FlowLookAndFeel lookAndFeel;

    // Pre-rendered panel and the silkscreen print on top of it.
    juce::Image background, paintWear, legendLayer;
    float legendLayerScale = 0.0f;
    bool legendLayerEqPost = false;

    juce::ComboBox presetBox;

    // Preamp
    Knob preGain, preDrive, preCharacter, preHpf;
    Button preOn, prePhase;
    // Gate
    Knob gateThreshold, gateRange, gateRelease;
    Button gateOn, gateExpander;
    analog::gui::LedMeter gateMeter;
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
    // Parallel mix and clipper
    Knob dynMix, clipCeiling, clipSoft;
    Button clipOn;
    analog::gui::LedMeter clipMeter;
    // Output
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> faderAttachment;
    analog::gui::LedMeter inMeter, outMeter;
    analog::gui::VuMeter vuMeter;

    std::vector<Section> sections;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlowVocalStripEditor)
};
