#pragma once

// Backlit phase correlation meter for a window in a rendered panel, the companion of
// VuMeter (same ivory face, ink and needle): -1 on the left, 0 in the middle, +1 on the
// right. +1 is mono, around 0 is wide, below 0 parts of the signal cancel in mono (red zone).
// The averaging comes from the audio side (analog::dsp::CorrelationMeter); the needle only
// smooths the timer steps. A silent input rests the needle in the middle.

#include "NeedleMeter.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>

namespace analog::gui
{

class PhaseMeter : public juce::Component, private juce::Timer
{
public:
    /** correlation: -1..+1. */
    explicit PhaseMeter (std::function<float()> correlation, juce::String caption = "PHASE")
        : getCorrelation (std::move (correlation)), label (std::move (caption))
    {
        setRepaintsOnMouseActivity (false);
        startTimerHz (60);
    }

    /** The needle's current reading, -1..+1 (for tests). */
    float getDisplayed() const noexcept { return displayed; }

    void paint (juce::Graphics& g) override
    {
        const auto style = NeedleMeter::Style::backlit();
        auto bounds = getLocalBounds().toFloat().expanded (3.0f);
        const auto face = bounds.reduced (5.0f);
        const float k = face.getHeight() / 112.0f;

        juce::ColourGradient faceGradient (style.faceCentre, face.getCentreX(), face.getBottom() - face.getHeight() * 0.25f,
                                           style.faceEdge, face.getX() - face.getWidth() * 0.05f, face.getY(), true);
        g.setGradientFill (faceGradient);
        g.fillRoundedRectangle (face, 4.0f * k);

        const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.32f);
        const float radius = face.getHeight() * 0.98f;
        const auto red = juce::Colour (0xffb8261c);

        // Red band under 0 (cancels in mono), ink base line above it.
        {
            juce::Path band;
            band.addCentredArc (pivot.x, pivot.y, radius + 7.0f * k, radius + 7.0f * k, 0.0f, angleFor (-1.0f), angleFor (0.0f), true);
            g.setColour (red);
            g.strokePath (band, juce::PathStrokeType (3.2f * k));
            juce::Path baseLine;
            baseLine.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (0.0f), angleFor (1.0f), true);
            g.setColour (style.ink);
            g.strokePath (baseLine, juce::PathStrokeType (1.0f * k));
        }

        g.setFont (juce::FontOptions (11.5f * k, juce::Font::bold));
        for (int i = -10; i <= 10; ++i)
        {
            const float c = static_cast<float> (i) / 10.0f;
            const bool major = i % 5 == 0;
            const auto colour = i < 0 ? red : style.ink;
            const float a = angleFor (c);
            g.setColour (colour);
            g.drawLine (juce::Line<float> (pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + (major ? 8.0f : 4.0f) * k, a)),
                        (major ? 1.4f : 0.9f) * k);
            if (major)
            {
                const auto p = pivot.getPointOnCircumference (radius + 17.0f * k, a);
                const juce::String text = i == 0 ? "0" : i == -10 ? "-1" : i == 10 ? "+1" : i < 0 ? "-.5" : "+.5";
                g.drawText (text, juce::Rectangle<float> (26.0f * k, 12.0f * k).withCentre (p), juce::Justification::centred);
            }
        }

        auto lower = face.withTrimmedTop (face.getHeight() * 0.56f);
        g.setColour (style.ink.withAlpha (0.85f));
        g.setFont (juce::FontOptions (15.0f * k, juce::Font::bold));
        g.drawText (label, lower.withTrimmedBottom (lower.getHeight() * 0.32f), juce::Justification::centred);
        g.setFont (juce::FontOptions (8.5f * k, juce::Font::bold));
        g.setColour (style.ink.withAlpha (0.7f));
        auto legend = lower.removeFromBottom (lower.getHeight() * 0.36f).reduced (12.0f * k, 0.0f);
        g.drawText ("WIDE", legend, juce::Justification::centred);
        g.drawText ("MONO", legend, juce::Justification::centredRight);
        g.setColour (red.withAlpha (0.85f));
        g.drawText ("CANCEL", legend, juce::Justification::centredLeft);

        // Needle with its shadow, clipped to the window.
        g.saveState();
        g.reduceClipRegion (face.toNearestInt());
        const float a = angleFor (displayed);
        const juce::Line<float> needle (pivot, pivot.getPointOnCircumference (radius + 12.0f * k, a));
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        const auto tip = needle.withShortenedStart (needle.getLength() * 0.5f);
        g.drawLine (juce::Line<float> (tip.getStart().translated (2.0f * k, 3.0f * k), tip.getEnd().translated (2.0f * k, 3.0f * k)), 2.2f * k);
        g.setColour (juce::Colour (0xff15161a));
        g.drawLine (needle, 1.7f * k);
        g.restoreState();

        // Bezel shade at the top and the glass.
        juce::ColourGradient shade (juce::Colours::black.withAlpha (0.35f), 0.0f, face.getY(),
                                    juce::Colours::transparentBlack, 0.0f, face.getY() + face.getHeight() * 0.22f, false);
        g.setGradientFill (shade);
        g.fillRoundedRectangle (face, 4.0f * k);

        juce::Path glare;
        glare.addQuadrilateral (face.getX(), face.getY(), face.getX() + face.getWidth() * 0.55f, face.getY(),
                                face.getX() + face.getWidth() * 0.30f, face.getBottom(), face.getX(), face.getBottom());
        g.saveState();
        g.reduceClipRegion (face.toNearestInt());
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.13f), face.getX(), face.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), face.getX() + face.getWidth() * 0.4f,
                                                 face.getBottom(), false));
        g.fillPath (glare);
        g.restoreState();
    }

private:
    static constexpr float halfSweep = 0.68f; // radians each side of vertical, as the VU meter

    static float angleFor (float c) noexcept { return c * halfSweep; }

    void timerCallback() override
    {
        const float target = juce::jlimit (-1.0f, 1.0f, getCorrelation());
        const float next = displayed + 0.25f * (target - displayed);
        if (std::abs (next - displayed) > 0.0005f)
        {
            displayed = next;
            repaint();
        }
    }

    std::function<float()> getCorrelation;
    juce::String label;
    float displayed = 0.0f;
};

} // namespace analog::gui
