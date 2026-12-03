#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int editorWidth = 860;
constexpr int editorHeight = 380;
constexpr int headerHeight = 56;
} // namespace

BusCompEditor::BusCompEditor (BusCompProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      meter ([this] { return processor.getGainReductionDb(); })
{
    using namespace buscomp;
    namespace c = analog::gui::colours;

    setLookAndFeel (&lookAndFeel);

    addKnob (threshold, params::threshold, "THRESHOLD", c::capRed);
    addKnob (ratio, params::ratio, "RATIO", c::capBlack);
    addKnob (attack, params::attack, "ATTACK", c::capBlue);
    addKnob (release, params::release, "RELEASE", c::capBlue);
    addKnob (makeup, params::makeup, "MAKEUP", c::capGrey);
    addKnob (hpf, params::sidechainHpf, "SC HPF", c::capBlack);
    addKnob (drive, params::drive, "DRIVE", c::capCream);
    addKnob (mix, params::mix, "MIX", c::capGrey);

    addAndMakeVisible (meter);

    setResizable (true, true);
    setResizeLimits (editorWidth * 3 / 4, editorHeight * 3 / 4, editorWidth * 2, editorHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (editorWidth) / editorHeight);
    setSize (editorWidth, editorHeight);
}

BusCompEditor::~BusCompEditor()
{
    setLookAndFeel (nullptr);
}

void BusCompEditor::addKnob (Knob& knob, const juce::String& paramId, const juce::String& name, juce::Colour cap)
{
    knob.slider.setColour (juce::Slider::rotarySliderFillColourId, cap);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    knob.slider.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    addAndMakeVisible (knob.slider);

    knob.label.setText (name, juce::dontSendNotification);
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    knob.label.setColour (juce::Label::textColourId, analog::gui::colours::textDim);
    addAndMakeVisible (knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.getState(), paramId, knob.slider);
}

void BusCompEditor::paint (juce::Graphics& g)
{
    namespace c = analog::gui::colours;
    auto bounds = getLocalBounds().toFloat();

    juce::ColourGradient panel (c::panelTop, 0.0f, 0.0f, c::panelBottom, 0.0f, bounds.getBottom(), false);
    g.setGradientFill (panel);
    g.fillAll();

    // Subtle brushed-metal lines.
    g.setColour (juce::Colours::white.withAlpha (0.015f));
    for (int y = 0; y < getHeight(); y += 3)
        g.drawHorizontalLine (y, 0.0f, bounds.getRight());

    const float scale = static_cast<float> (getWidth()) / editorWidth;
    auto header = bounds.removeFromTop (headerHeight * scale).reduced (22.0f * scale, 0.0f);

    g.setColour (c::text);
    g.setFont (juce::FontOptions (24.0f * scale, juce::Font::bold));
    g.drawText ("BUS COMP", header, juce::Justification::centredLeft);

    g.setColour (c::textDim);
    g.setFont (juce::FontOptions (12.0f * scale));
    g.drawText ("VCA STEREO BUS COMPRESSOR", header, juce::Justification::centredRight);

    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawHorizontalLine (static_cast<int> (headerHeight * scale), 18.0f * scale, bounds.getRight() - 18.0f * scale);

    // Screws in the corners.
    for (auto p : { juce::Point<float> (10, 10), juce::Point<float> (editorWidth - 10, 10),
                    juce::Point<float> (10, editorHeight - 10), juce::Point<float> (editorWidth - 10, editorHeight - 10) })
    {
        const auto centre = p * scale;
        g.setColour (juce::Colour (0xff6d7075));
        g.fillEllipse (juce::Rectangle<float> (9.0f * scale, 9.0f * scale).withCentre (centre));
        g.setColour (juce::Colour (0xff2a2b2e));
        g.drawLine (juce::Line<float> (centre.translated (-3.0f * scale, -3.0f * scale), centre.translated (3.0f * scale, 3.0f * scale)), 1.2f * scale);
    }
}

void BusCompEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / editorWidth;
    auto area = getLocalBounds().reduced (juce::roundToInt (18 * scale));
    area.removeFromTop (juce::roundToInt ((headerHeight - 8) * scale));

    // Right: meter. Left: two rows of four knobs.
    auto meterArea = area.removeFromRight (juce::roundToInt (250 * scale));
    meter.setBounds (meterArea.withSizeKeepingCentre (meterArea.getWidth(), juce::roundToInt (170 * scale)));

    area.removeFromRight (juce::roundToInt (12 * scale));

    const int labelHeight = juce::roundToInt (16 * scale);
    auto layoutRow = [&] (juce::Rectangle<int> row, std::initializer_list<Knob*> knobs)
    {
        const int w = row.getWidth() / static_cast<int> (knobs.size());
        for (auto* k : knobs)
        {
            auto cell = row.removeFromLeft (w);
            k->label.setBounds (cell.removeFromTop (labelHeight));
            k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::roundToInt (80 * scale), juce::roundToInt (18 * scale));
            k->slider.setBounds (cell);
        }
    };

    const int rowGap = juce::roundToInt (14 * scale);
    auto topRow = area.removeFromTop ((area.getHeight() - rowGap) / 2);
    area.removeFromTop (rowGap);
    layoutRow (topRow, { &threshold, &ratio, &attack, &release });
    layoutRow (area, { &makeup, &hpf, &drive, &mix });
}
