#pragma once

// Readouts for the metering section, drawn into dark windows of the rendered panel:
// the loudness display (momentary, short-term, integrated LUFS and the true-peak
// maximum, like the lit numerals of a hardware loudness meter) and a correlation
// bar of lens LEDs from -1 to +1.

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace masterstrip
{

class LoudnessReadout : public juce::Component, private juce::Timer
{
public:
    struct Reading
    {
        juce::String caption, unit;
        std::function<float()> value;
        float warnAbove = 1000.0f; // value turns red above this (e.g. true peak over the ceiling)
    };

    LoudnessReadout (std::vector<Reading> r, juce::Colour litColour)
        : readings (std::move (r)), lit (litColour)
    {
        shown.resize (readings.size(), -100.0f);
        startTimerHz (10); // numerals change 10 times a second, slow enough to read
    }

    /** Current text of a reading (for tests). */
    juce::String textOf (size_t i) const { return format (shown[i]); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float w = r.getWidth() / static_cast<float> (readings.size());
        const float k = r.getHeight() / 52.0f;

        for (size_t i = 0; i < readings.size(); ++i)
        {
            auto cell = juce::Rectangle<float> (r.getX() + w * static_cast<float> (i), r.getY(), w, r.getHeight()).reduced (6.0f * k, 4.0f * k);

            if (i > 0)
            {
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.fillRect (juce::Rectangle<float> (cell.getX() - 6.0f * k, r.getY() + 6.0f * k, 1.0f, r.getHeight() - 12.0f * k));
            }

            const auto caption = cell.removeFromTop (12.0f * k);
            const bool warn = shown[i] > readings[i].warnAbove;
            const auto colour = warn ? juce::Colour (0xffff4a3d) : lit;

            g.setColour (colour.withAlpha (0.55f));
            g.setFont (juce::FontOptions (9.0f * k, juce::Font::bold));
            g.drawText (readings[i].caption, caption, juce::Justification::centredLeft);
            g.drawText (readings[i].unit, caption, juce::Justification::centredRight);

            // The lit value with a soft glow.
            const auto digits = cell;
            g.setFont (juce::FontOptions (25.0f * k, juce::Font::bold));
            const auto text = format (shown[i]);
            g.setColour (colour.withAlpha (0.22f));
            g.drawText (text, digits.translated (0.0f, 0.6f * k).expanded (0.8f * k), juce::Justification::centredRight);
            g.setColour (colour);
            g.drawText (text, digits, juce::Justification::centredRight);
        }
    }

private:
    static juce::String format (float v)
    {
        if (v <= -99.0f)
            return "--.-";
        return juce::String (v, 1);
    }

    void timerCallback() override
    {
        bool changed = false;
        for (size_t i = 0; i < readings.size(); ++i)
        {
            const float v = std::round (readings[i].value() * 10.0f) / 10.0f;
            if (! juce::approximatelyEqual (v, shown[i]))
            {
                shown[i] = v;
                changed = true;
            }
        }
        if (changed)
            repaint();
    }

    std::vector<Reading> readings;
    std::vector<float> shown;
    juce::Colour lit;
};

class CorrelationBar : public juce::Component, private juce::Timer
{
public:
    static constexpr int numLeds = 21;

    CorrelationBar (std::function<float()> source, juce::Colour litColour)
        : getValue (std::move (source)), lit (litColour)
    {
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const float gap = 2.0f;
        const float w = (r.getWidth() - gap * (numLeds - 1)) / numLeds;
        const float position = (displayed + 1.0f) * 0.5f * (numLeds - 1);

        for (int i = 0; i < numLeds; ++i)
        {
            const auto seg = juce::Rectangle<float> (r.getX() + static_cast<float> (i) * (w + gap), r.getY(), w, r.getHeight());
            // The reading lights the LED it sits on and fades into the neighbours.
            const float glow = juce::jlimit (0.0f, 1.0f, 1.2f - std::abs (static_cast<float> (i) - position));
            const auto colour = i < (numLeds - 1) / 2 ? juce::Colour (0xffff4a3d) : lit;
            const auto off = colour.withMultipliedBrightness (0.22f).withMultipliedSaturation (0.55f);
            const auto on = colour.brighter (0.4f);
            const float corner = juce::jmin (seg.getWidth(), seg.getHeight()) * 0.3f;
            if (glow > 0.0f)
            {
                g.setColour (colour.withAlpha (0.25f * glow));
                g.fillRoundedRectangle (seg.expanded (1.2f), corner + 1.0f);
            }
            g.setColour (off.interpolatedWith (on, glow));
            g.fillRoundedRectangle (seg, corner);
            g.setColour (juce::Colours::white.withAlpha (0.08f + 0.25f * glow));
            g.fillRoundedRectangle (seg.withTrimmedBottom (seg.getHeight() * 0.6f).reduced (seg.getWidth() * 0.18f, 0.5f), corner * 0.5f);
        }
    }

private:
    void timerCallback() override
    {
        const float target = juce::jlimit (-1.0f, 1.0f, getValue());
        const float next = displayed + 0.3f * (target - displayed);
        if (std::abs (next - displayed) > 0.002f)
        {
            displayed = next;
            repaint();
        }
    }

    std::function<float()> getValue;
    juce::Colour lit;
    float displayed = 0.0f;
};

} // namespace masterstrip
