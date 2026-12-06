#pragma once

// LED ladder meter as found on console channels: discrete segments, green ->
// yellow -> red for levels, amber for gain reduction. Has its own ballistics
// (instant rise, smooth fall) and a short peak hold.

#include "AnalogLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace analog::gui
{

class LedMeter : public juce::Component, private juce::Timer
{
public:
    enum class Mode
    {
        level,         // source returns a linear peak, scale minDb..0 dBFS (and a bit above)
        gainReduction  // source returns GR in dB (>= 0), scale 0..maxDb
    };

    LedMeter (std::function<float()> source, Mode meterMode, bool isVertical)
        : getValue (std::move (source)), mode (meterMode), vertical (isVertical)
    {
        if (mode == Mode::level)
            marks = { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -9.0f, -12.0f, -18.0f, -24.0f, -30.0f, -40.0f, -50.0f };
        else
            marks = { 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f, 15.0f, 18.0f };

        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (r, 2.0f);
        r = r.reduced (2.0f);

        const int n = static_cast<int> (marks.size());
        const float gap = 1.5f;

        for (int i = 0; i < n; ++i)
        {
            // Segment i = 0 is the "least" one: lowest level, or smallest gain reduction.
            const float threshold = marks[static_cast<size_t> (mode == Mode::level ? n - 1 - i : i)];

            juce::Rectangle<float> seg;
            if (vertical)
            {
                const float h = (r.getHeight() - gap * static_cast<float> (n - 1)) / static_cast<float> (n);
                seg = { r.getX(), r.getBottom() - static_cast<float> (i + 1) * h - static_cast<float> (i) * gap, r.getWidth(), h };
            }
            else
            {
                const float w = (r.getWidth() - gap * static_cast<float> (n - 1)) / static_cast<float> (n);
                seg = { r.getX() + static_cast<float> (i) * (w + gap), r.getY(), w, r.getHeight() };
            }

            const bool lit = displayed >= threshold;
            const bool held = hold >= threshold;
            const auto colour = colourFor (threshold);

            g.setColour (lit || held ? colour : colour.withMultipliedBrightness (0.22f).withMultipliedSaturation (0.6f));
            g.fillRoundedRectangle (seg, 1.0f);
        }
    }

private:
    juce::Colour colourFor (float mark) const noexcept
    {
        if (mode == Mode::gainReduction)
            return colours::lampYellow;
        if (mark > 0.0f)
            return colours::lampRed;
        if (mark >= -6.0f)
            return colours::lampYellow;
        return colours::lampGreen;
    }

    void timerCallback() override
    {
        const float raw = getValue();
        const float value = mode == Mode::level ? juce::Decibels::gainToDecibels (raw, -100.0f) : raw;

        // Instant rise, ~12 dB/s fall at 30 Hz.
        displayed = value > displayed ? value : juce::jmax (value, displayed - 0.4f);

        if (value >= hold) { hold = value; holdTicks = 30; }
        else if (--holdTicks <= 0) hold = displayed;

        repaint();
    }

    std::function<float()> getValue;
    Mode mode;
    bool vertical;
    std::vector<float> marks;
    float displayed = -100.0f, hold = -100.0f;
    int holdTicks = 0;
};

} // namespace analog::gui
