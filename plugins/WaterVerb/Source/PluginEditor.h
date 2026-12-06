#pragma once

#include "PluginProcessor.h"

#include <analog/gui/ConsoleLookAndFeel.h>
#include <analog/gui/VuMeter.h>

/** The plate and spring reverb in the rendered console look (same design family
    as FlowVocalStrip, BusComp and EchoDeck, its own panel colour). The panel is a Blender
    render made from this editor's layout: see describeLayout() and tools/gui-render. */
class WaterVerbEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit WaterVerbEditor (WaterVerbProcessor&);
    ~WaterVerbEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** The editor layout and panel theme in base (unscaled) coordinates, for
        tools/gui-render/flow_assets.py. Call with the editor at its base size. */
    juce::var describeLayout() const;

    static constexpr int baseWidth = 1100;
    static constexpr int baseHeight = 480;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;                 // holds the legend text and bounds; printed by drawLegends
        juce::StringArray stepLegends;     // printed at the ticks of a stepped knob (empty: tick only)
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

    void timerCallback() override;
    void addKnob (Knob&, const char* paramId, const juce::String& label, const char* style);
    void addTypeButton (Button&, const char* id, const juce::String& text, int index);
    void placeKnob (Knob&, juce::Rectangle<int> cell, int maxKnobWidth, int legendGap = 0);
    juce::Rectangle<int> scaled (juce::Rectangle<int> base) const;
    int px (float v) const;

    void paintVectorPanel (juce::Graphics&) const;
    void drawLegends (juce::Graphics&, float scale) const;
    void drawKnobScale (juce::Graphics&, const Knob&, float scale) const;
    void rebuildLegendLayer (float physicalScale);
    std::vector<const Knob*> allKnobs() const;
    std::vector<const Button*> allButtons() const;

    WaterVerbProcessor& processor;
    analog::gui::console::ConsoleLookAndFeel lookAndFeel;

    // Pre-rendered panel and the silkscreen print on top of it.
    juce::Image background, paintWear, legendLayer;
    float legendLayerScale = 0.0f;

    Knob decay, damping, preDelay, drive, lowCut, highCut, modulation, width, duck, mix, output;
    Button plate, spring; // radio pair for the type parameter
    std::unique_ptr<juce::ParameterAttachment> typeAttachment;
    analog::gui::VuMeter meter;

    std::vector<Section> sections;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaterVerbEditor)
};
