#pragma once

#include "LoudnessDisplay.h"
#include "PluginProcessor.h"

#include <analog/gui/ConsoleLookAndFeel.h>
#include <analog/gui/LedMeter.h>
#include <analog/gui/NeedleMeter.h>
#include <analog/gui/VuMeter.h>

/** The mastering strip in the rendered console look (same design family as
    FlowVocalStrip, BusComp, EchoDeck and WaterVerb, its own panel colour), as a wide
    rack panel. The panel is a Blender render made from this editor's layout: see
    describeLayout() and tools/gui-render. */
class MasterStripEditor : public juce::AudioProcessorEditor
{
public:
    explicit MasterStripEditor (MasterStripProcessor&);
    ~MasterStripEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** The editor layout and panel theme in base (unscaled) coordinates, for
        tools/gui-render/flow_assets.py. Call with the editor at its base size. */
    juce::var describeLayout() const;

    static constexpr int baseWidth = 1500;
    static constexpr int baseHeight = 600;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;                 // holds the legend text and bounds; printed by drawLegends
        juce::StringArray stepLegends;     // printed at the ticks of a stepped knob
        juce::String minLegend, maxLegend; // printed at the ends of a continuous knob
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

    void addKnob (Knob&, const char* paramId, const juce::String& label, const char* style);
    void addToggle (Button&, const char* paramId, const juce::String& text);
    void addModeButton (Button&, const char* id, const juce::String& text, int index);
    void placeKnob (Knob&, juce::Rectangle<int> cell, int maxKnobWidth, int legendGap = 0);
    juce::Rectangle<int> scaled (juce::Rectangle<int> base) const;
    int px (float v) const;

    void paintVectorPanel (juce::Graphics&) const;
    void drawLegends (juce::Graphics&, float scale) const;
    void drawKnobScale (juce::Graphics&, const Knob&, float scale) const;
    void rebuildLegendLayer (float physicalScale);
    std::vector<const Knob*> allKnobs() const;
    std::vector<const Button*> allButtons() const;

    MasterStripProcessor& processor;
    analog::gui::console::ConsoleLookAndFeel lookAndFeel;

    // Pre-rendered panel and the silkscreen print on top of it.
    juce::Image background, paintWear, legendLayer;
    float legendLayerScale = 0.0f;

    Knob input, tapeDrive;
    Knob lowFreq, lowBoost, lowAtten, highFreq, highBoost, highAttenFreq, highAtten;
    Knob threshold, ratio, attack, release, makeup, scHpf, compMix;
    Knob width, monoBass;
    Knob limitGain, ceiling, limitRelease;

    Button tapeOn, eqOn, compOn, stereoOn, limiterOn, clip;
    Button modeStereo, modeMid, modeSide; // radio group for the EQ mode
    Button resetButton;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;

    analog::gui::NeedleMeter compMeter;
    analog::gui::LedMeter limiterMeter;
    analog::gui::VuMeter vuLeft, vuRight;
    masterstrip::LoudnessReadout readout;
    masterstrip::CorrelationBar correlationBar;

    std::vector<Section> sections;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterStripEditor)
};
