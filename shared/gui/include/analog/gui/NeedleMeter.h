#pragma once

// Moving-needle gain reduction meter with a cream face, like the GR meter on
// a hardware bus compressor. The needle has its own ballistics (fast up, slow
// down), independent of the audio thread's update rate.

#include "AnalogLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace analog::gui
{

class NeedleMeter : public juce::Component, private juce::Timer
{
public:
    /** source returns the current gain reduction in dB (>= 0). Called on the message thread. */
    explicit NeedleMeter (std::function<float()> source, float maxDb = 20.0f, juce::String caption = "GAIN REDUCTION dB")
        : getValue (std::move (source)), rangeDb (maxDb), label (std::move (caption))
    {
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (2.0f);

        // Bezel and face.
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (bounds, 6.0f);
        auto face = bounds.reduced (5.0f);
        juce::ColourGradient faceGradient (colours::capCream.brighter (0.1f), face.getCentreX(), face.getY(),
                                           colours::capCream.darker (0.25f), face.getCentreX(), face.getBottom(), false);
        g.setGradientFill (faceGradient);
        g.fillRoundedRectangle (face, 4.0f);

        // Pivot sits below the visible face, as on a real meter movement.
        const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.3f);
        const float scaleRadius = face.getHeight() * 0.95f;

        // Scale: 0 dB on the right, rangeDb on the left (needle falls to the left on GR).
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        for (int db = 0; db <= static_cast<int> (rangeDb); db += 2)
        {
            const float a = angleFor (static_cast<float> (db));
            const bool major = db % 4 == 0;
            g.setColour (juce::Colour (0xff1c1c1c));
            g.drawLine (juce::Line<float> (pivot.getPointOnCircumference (scaleRadius, a),
                                           pivot.getPointOnCircumference (scaleRadius + (major ? 9.0f : 5.0f), a)),
                        major ? 1.5f : 1.0f);

            if (major)
            {
                const auto p = pivot.getPointOnCircumference (scaleRadius - 12.0f, a);
                g.drawText (juce::String (db), juce::Rectangle<float> (26.0f, 12.0f).withCentre (p),
                            juce::Justification::centred);
            }
        }

        g.setColour (juce::Colour (0xff1c1c1c).withAlpha (0.8f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (label, face.removeFromBottom (face.getHeight() * 0.3f), juce::Justification::centred);

        // Needle, clipped to the face.
        g.saveState();
        g.reduceClipRegion (bounds.reduced (5.0f).toNearestInt());
        const float a = angleFor (displayedDb);
        g.setColour (juce::Colour (0xffb3261e));
        g.drawLine (juce::Line<float> (pivot, pivot.getPointOnCircumference (scaleRadius + 12.0f, a)), 1.8f);
        g.restoreState();

        // Glass reflection.
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (bounds.reduced (5.0f).removeFromTop (bounds.getHeight() * 0.35f), 4.0f);
    }

private:
    float angleFor (float db) const noexcept
    {
        constexpr float halfSweep = 0.75f; // radians each side of vertical
        const float t = juce::jlimit (0.0f, 1.0f, db / rangeDb);
        return halfSweep - t * 2.0f * halfSweep;
    }

    void timerCallback() override
    {
        const float target = juce::jlimit (0.0f, rangeDb, getValue());
        // Needle ballistics at 60 Hz: ~30 ms rise, ~300 ms fall, like a damped VU movement.
        const float coeff = target > displayedDb ? 0.55f : 0.055f;
        const float next = displayedDb + coeff * (target - displayedDb);

        if (std::abs (next - displayedDb) > 0.01f)
        {
            displayedDb = next;
            repaint();
        }
    }

    std::function<float()> getValue;
    float rangeDb;
    juce::String label;
    float displayedDb = 0.0f;
};

} // namespace analog::gui
