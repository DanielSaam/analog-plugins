#pragma once

// Console-style look shared by all plugins: dark steel panel, black knobs with
// a coloured cap and a white pointer, tick marks around each knob (one per
// step for stepped knobs).

#include <juce_gui_basics/juce_gui_basics.h>

namespace analog::gui
{

namespace colours
{
inline const juce::Colour panelTop { 0xff3a3d42 };
inline const juce::Colour panelBottom { 0xff26282c };
inline const juce::Colour text { 0xffe8e2d4 };
inline const juce::Colour textDim { 0xff9a968c };
inline const juce::Colour tick { 0xffcfc8b8 };
inline const juce::Colour knobBody { 0xff15161a };

// Cap colours, like the colour-coded knobs on a console.
inline const juce::Colour capRed { 0xffc8382e };
inline const juce::Colour capBlue { 0xff2f6fb5 };
inline const juce::Colour capGrey { 0xff8a8d92 };
inline const juce::Colour capBlack { 0xff2a2b2f };
inline const juce::Colour capCream { 0xffe5dcc3 };
} // namespace colours

class AnalogLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AnalogLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, colours::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, colours::text);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
        const float outerRadius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float knobRadius = outerRadius * 0.72f;
        const auto centre = bounds.getCentre();

        drawTicks (g, centre, outerRadius, knobRadius, startAngle, endAngle, slider);

        // Drop shadow.
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (juce::Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre.translated (0.0f, 2.5f)));

        // Knurled black body.
        juce::ColourGradient body (colours::knobBody.brighter (0.35f), centre.x, centre.y - knobRadius,
                                   colours::knobBody, centre.x, centre.y + knobRadius, false);
        g.setGradientFill (body);
        g.fillEllipse (juce::Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre));

        g.setColour (juce::Colours::black.withAlpha (0.6f));
        for (int i = 0; i < 36; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * static_cast<float> (i) / 36.0f;
            g.drawLine (juce::Line<float> (centre.getPointOnCircumference (knobRadius * 0.9f, a),
                                           centre.getPointOnCircumference (knobRadius, a)), 1.0f);
        }

        // Coloured cap.
        const float capRadius = knobRadius * 0.62f;
        const auto cap = slider.findColour (juce::Slider::rotarySliderFillColourId);
        juce::ColourGradient capGradient (cap.brighter (0.4f), centre.x - capRadius * 0.4f, centre.y - capRadius,
                                          cap.darker (0.4f), centre.x + capRadius * 0.4f, centre.y + capRadius, false);
        g.setGradientFill (capGradient);
        g.fillEllipse (juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f).withCentre (centre));

        // Pointer.
        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        g.setColour (juce::Colours::white.withAlpha (slider.isEnabled() ? 0.95f : 0.4f));
        g.drawLine (juce::Line<float> (centre.getPointOnCircumference (knobRadius * 0.25f, angle),
                                       centre.getPointOnCircumference (knobRadius * 0.95f, angle)),
                    juce::jmax (2.0f, knobRadius * 0.08f));
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* label = LookAndFeel_V4::createSliderTextBox (slider);
        label->setFont (juce::FontOptions (12.5f));
        label->setColour (juce::Label::textColourId, colours::text);
        label->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        label->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        return label;
    }

private:
    static void drawTicks (juce::Graphics& g, juce::Point<float> centre, float outerRadius, float knobRadius,
                           float startAngle, float endAngle, const juce::Slider& slider)
    {
        const auto range = slider.getRange();
        const double interval = slider.getInterval();
        const bool stepped = interval > 0.0 && range.getLength() / interval <= 12.0;
        const int numTicks = stepped ? static_cast<int> (std::round (range.getLength() / interval)) + 1 : 11;

        g.setColour (colours::tick);
        for (int i = 0; i < numTicks; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (numTicks - 1);
            const float a = startAngle + t * (endAngle - startAngle);
            const bool major = stepped || i == 0 || i == numTicks - 1 || i == numTicks / 2;
            const float inner = knobRadius + outerRadius * 0.08f;
            const float outer = inner + outerRadius * (major ? 0.14f : 0.08f);
            g.drawLine (juce::Line<float> (centre.getPointOnCircumference (inner, a),
                                           centre.getPointOnCircumference (outer, a)),
                        major ? 1.6f : 1.0f);
        }
    }
};

} // namespace analog::gui
