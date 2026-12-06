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
inline const juce::Colour capGreen { 0xff3f8a4c };
inline const juce::Colour capBrown { 0xff7a5136 };
inline const juce::Colour capYellow { 0xffd9a82e };

// Console section panels and lamps.
inline const juce::Colour sectionFill { 0xff2f3236 };
inline const juce::Colour sectionEdge { 0xff17181b };
inline const juce::Colour silkscreen { 0xffefe9dc };
inline const juce::Colour lampRed { 0xffff4a3d };
inline const juce::Colour lampGreen { 0xff52e06a };
inline const juce::Colour lampYellow { 0xffffc93d };
inline const juce::Colour lampOff { 0xff3b3d41 };
inline const juce::Colour tape { 0xffe9e1cc };
inline const juce::Colour marker { 0xff1d2a4f };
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

    // Square illuminated console push button. The lamp colour is buttonOnColourId.
    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                               bool isHighlighted, bool isDown) override
    {
        auto r = button.getLocalBounds().toFloat().reduced (1.5f);
        const bool on = button.getToggleState();
        const auto lamp = button.findColour (juce::TextButton::buttonOnColourId);

        // Bezel.
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.0f);
        g.setColour (juce::Colour (0xff121315));
        g.fillRoundedRectangle (r, 3.0f);

        // Lens.
        auto lens = r.reduced (2.5f);
        if (on)
        {
            g.setColour (lamp.withAlpha (0.35f));
            g.fillRoundedRectangle (lens.expanded (2.0f), 4.0f); // glow
            juce::ColourGradient lit (lamp.brighter (0.5f), lens.getCentreX(), lens.getY(),
                                      lamp.darker (0.3f), lens.getCentreX(), lens.getBottom(), false);
            g.setGradientFill (lit);
        }
        else
        {
            juce::ColourGradient dark (colours::lampOff.brighter (0.15f), lens.getCentreX(), lens.getY(),
                                       colours::lampOff.darker (0.4f), lens.getCentreX(), lens.getBottom(), false);
            g.setGradientFill (dark);
        }
        g.fillRoundedRectangle (lens, 2.0f);

        if (isHighlighted || isDown)
        {
            g.setColour (juce::Colours::white.withAlpha (isDown ? 0.18f : 0.08f));
            g.fillRoundedRectangle (lens, 2.0f);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool) override
    {
        const bool on = button.getToggleState();
        g.setColour (on ? juce::Colour (0xff1a1a1a) : colours::silkscreen.withAlpha (0.75f));
        g.setFont (juce::FontOptions (juce::jmin (11.5f, static_cast<float> (button.getHeight()) * 0.5f), juce::Font::bold));
        g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred);
    }

    // Long-throw console fader.
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearVertical)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
            return;
        }

        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
        const float cx = bounds.getCentreX();

        // Slot.
        auto slot = juce::Rectangle<float> (5.0f, bounds.getHeight() + 10.0f).withCentre ({ cx, bounds.getCentreY() });
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (slot, 2.5f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (slot.expanded (1.0f), 3.0f, 1.0f);

        // Cap.
        const float capW = juce::jmin (bounds.getWidth() * 0.9f, 46.0f);
        const float capH = capW * 1.35f;
        auto cap = juce::Rectangle<float> (capW, capH).withCentre ({ cx, sliderPos });

        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (cap.translated (0.0f, 3.0f), 4.0f);

        juce::ColourGradient body (juce::Colour (0xff4a4d52), cap.getX(), cap.getY(), juce::Colour (0xff1d1e21), cap.getX(), cap.getBottom(), false);
        body.addColour (0.48, juce::Colour (0xff2a2c30));
        body.addColour (0.52, juce::Colour (0xff55585e));
        g.setGradientFill (body);
        g.fillRoundedRectangle (cap, 4.0f);

        // Grip ridges and the white index line.
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        for (float t : { 0.18f, 0.30f, 0.70f, 0.82f })
            g.drawHorizontalLine (juce::roundToInt (cap.getY() + t * capH), cap.getX() + 4.0f, cap.getRight() - 4.0f);
        g.setColour (juce::Colours::white.withAlpha (slider.isEnabled() ? 0.95f : 0.4f));
        g.fillRect (juce::Rectangle<float> (cap.getWidth() - 6.0f, 2.0f).withCentre (cap.getCentre()));
    }

    int getSliderThumbRadius (juce::Slider& slider) override
    {
        if (slider.getSliderStyle() == juce::Slider::LinearVertical)
            return juce::roundToInt (juce::jmin (static_cast<float> (slider.getWidth()) * 0.9f, 46.0f) * 1.35f * 0.5f);
        return LookAndFeel_V4::getSliderThumbRadius (slider);
    }

    // Combo box drawn as a strip of console tape with marker-pen text.
    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox&) override
    {
        auto r = juce::Rectangle<int> (width, height).toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (r.translated (1.0f, 2.0f));
        g.setColour (colours::tape);
        g.fillRect (r);
        g.setColour (juce::Colours::black.withAlpha (0.06f));
        for (float xx = r.getX(); xx < r.getRight(); xx += 3.0f)
            g.drawVerticalLine (juce::roundToInt (xx), r.getY(), r.getBottom());

        // Small arrow on the right.
        juce::Path arrow;
        const float ax = r.getRight() - 14.0f, ay = r.getCentreY();
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (colours::marker.withAlpha (0.7f));
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (juce::FontOptions (static_cast<float> (box.getHeight()) * 0.55f, juce::Font::bold | juce::Font::italic));
        label.setColour (juce::Label::textColourId, colours::marker);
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
