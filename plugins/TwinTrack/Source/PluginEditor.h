#pragma once

#include "PluginProcessor.h"

#include <analog/gui/ConsoleLookAndFeel.h>
#include <analog/gui/PhaseMeter.h>
#include <analog/gui/VuMeter.h>

#include <array>

/** The console look, plus the preset scribble strip (a piece of console tape with
    marker-pen writing, as on FlowVocalStrip). */
class TwinTrackLookAndFeel : public analog::gui::console::ConsoleLookAndFeel
{
public:
    using ConsoleLookAndFeel::ConsoleLookAndFeel;

    void drawComboBox (juce::Graphics&, int width, int height, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
};

/** The vocal doubler in the rendered console look (same design family as the other
    Flow Suite plugins, its own panel colour: petrol with rose gold). The panel is a Blender
    render made from this editor's layout: see describeLayout() and tools/gui-render. */
class TwinTrackEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TwinTrackEditor (TwinTrackProcessor&);
    ~TwinTrackEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** The editor layout and panel theme in base (unscaled) coordinates, for
        tools/gui-render/flow_assets.py. Call with the editor at its base size. */
    juce::var describeLayout() const;

    static constexpr int baseWidth = 1180;
    static constexpr int baseHeight = 480;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;                 // holds the legend text and bounds; printed by drawLegends
        juce::String minLegend, maxLegend; // printed at the ends of the scale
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
    void addVoicesButton (Button&, const char* id, const juce::String& text, int index);
    void placeKnob (Knob&, juce::Rectangle<int> cell, int maxKnobWidth);
    juce::Rectangle<int> scaled (juce::Rectangle<int> base) const;
    int px (float v) const;

    void paintVectorPanel (juce::Graphics&) const;
    void drawLegends (juce::Graphics&, float scale) const;
    void drawKnobScale (juce::Graphics&, const Knob&, float scale) const;
    void rebuildLegendLayer (float physicalScale);
    std::vector<const Knob*> allKnobs() const;
    std::vector<const Button*> allButtons() const;

    TwinTrackProcessor& processor;
    TwinTrackLookAndFeel lookAndFeel;

    // Pre-rendered panel and the silkscreen print on top of it.
    juce::Image background, paintWear, legendLayer;
    float legendLayerScale = 0.0f;

    juce::ComboBox presetBox;
    Knob detune, time, drift, lowCut, highCut, width, mix, output;
    std::array<Button, 2> voicesButtons; // radio group for the voices parameter
    Button monoCheck;
    std::unique_ptr<juce::ParameterAttachment> voicesAttachment;
    analog::gui::VuMeter doublesMeter;
    analog::gui::PhaseMeter phaseMeter;

    std::vector<Section> sections;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TwinTrackEditor)
};
