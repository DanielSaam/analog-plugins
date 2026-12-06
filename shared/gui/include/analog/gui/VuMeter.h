#pragma once

// Backlit VU meter for a window in a rendered panel: ivory face, -20..+3 VU
// scale (spaced like a real movement, linear in voltage), red zone above 0 VU,
// and a peak lamp. The ballistics come from the audio side (analog::dsp::VuBallistics),
// so the needle only smooths the timer steps here.
//
// 0 VU sits at a reference level in dBFS that the host component supplies; a
// click on the face asks to switch it (onClick), as with the calibration trim
// on a hardware meter.

#include "NeedleMeter.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>

namespace analog::gui
{

class VuMeter : public juce::Component, private juce::Timer
{
public:
    /** level: linear RMS-equivalent reading. referenceDb: dBFS at 0 VU. peak: linear sample peak for the lamp. */
    VuMeter (std::function<float()> level, std::function<float()> reference, std::function<float()> peak)
        : getLevel (std::move (level)), getReferenceDb (std::move (reference)), getPeak (std::move (peak))
    {
        setRepaintsOnMouseActivity (false);
        startTimerHz (60);
    }

    std::function<void()> onClick;

    /** Peak lamp threshold in dBFS. */
    float peakLampDb = -1.0f;

    /** Needle position 0..1 across the scale for a reading in VU (dB relative to the reference). */
    static float positionFor (float vu) noexcept
    {
        const float g = std::pow (10.0f, vu / 20.0f);
        return (g - minGain) / (maxGain - minGain);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onClick != nullptr && getLocalBounds().contains (e.getPosition()))
            onClick();
    }

    void paint (juce::Graphics& g) override
    {
        const auto style = NeedleMeter::Style::backlit();
        auto bounds = getLocalBounds().toFloat().expanded (3.0f);
        const auto face = bounds.reduced (5.0f);
        const float k = face.getHeight() / 112.0f; // type and strokes follow the meter size

        juce::ColourGradient faceGradient (style.faceCentre, face.getCentreX(), face.getBottom() - face.getHeight() * 0.25f,
                                           style.faceEdge, face.getX() - face.getWidth() * 0.05f, face.getY(), true);
        g.setGradientFill (faceGradient);
        g.fillRoundedRectangle (face, 4.0f * k);

        const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.32f);
        const float radius = face.getHeight() * 0.98f;
        const auto red = juce::Colour (0xffb8261c);

        // Red zone band from 0 to +3 VU, just outside the ticks.
        {
            juce::Path band;
            band.addCentredArc (pivot.x, pivot.y, radius + 7.0f * k, radius + 7.0f * k, 0.0f, angleFor (positionFor (0.0f)),
                                angleFor (positionFor (3.0f)), true);
            g.setColour (red);
            g.strokePath (band, juce::PathStrokeType (3.2f * k));
            juce::Path baseLine;
            baseLine.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (0.0f), angleFor (positionFor (0.0f)), true);
            g.setColour (style.ink);
            g.strokePath (baseLine, juce::PathStrokeType (1.0f * k));
        }

        // Ticks and figures.
        struct Mark { float vu; const char* text; bool major; };
        static constexpr Mark marks[] { { -20.0f, "20", true }, { -10.0f, "10", true }, { -7.0f, "7", true },
                                        { -5.0f, "5", true }, { -4.0f, "", false }, { -3.0f, "3", true },
                                        { -2.0f, "2", true }, { -1.0f, "1", true }, { -0.5f, "", false },
                                        { 0.0f, "0", true }, { 1.0f, "1", true }, { 2.0f, "2", true }, { 3.0f, "3", true } };
        for (int db = -19; db <= -11; ++db) // fine ticks between 20 and 10
            drawTick (g, pivot, radius, positionFor (static_cast<float> (db)), 3.0f * k, 0.8f * k, style.ink);

        g.setFont (juce::FontOptions (11.5f * k, juce::Font::bold));
        for (const auto& m : marks)
        {
            const auto colour = m.vu > 0.0f ? red : style.ink;
            const float t = positionFor (m.vu);
            drawTick (g, pivot, radius, t, (m.major ? 8.0f : 5.0f) * k, (m.major ? 1.4f : 1.0f) * k, colour);
            if (*m.text != 0)
            {
                g.setColour (colour);
                const auto p = pivot.getPointOnCircumference (radius + 17.0f * k, angleFor (t));
                g.drawText (m.text, juce::Rectangle<float> (22.0f * k, 12.0f * k).withCentre (p), juce::Justification::centred);
            }
        }

        // "VU" and the calibration.
        auto lower = face.withTrimmedTop (face.getHeight() * 0.56f);
        g.setColour (style.ink.withAlpha (0.85f));
        g.setFont (juce::FontOptions (19.0f * k, juce::Font::bold));
        g.drawText ("VU", lower.withTrimmedBottom (lower.getHeight() * 0.32f), juce::Justification::centred);
        g.setFont (juce::FontOptions (8.5f * k, juce::Font::bold));
        g.setColour (style.ink.withAlpha (0.7f));
        g.drawText ("0 VU = " + juce::String (juce::roundToInt (referenceDb)) + " dBFS",
                    lower.removeFromBottom (lower.getHeight() * 0.36f), juce::Justification::centred);

        // Peak lamp, top right of the face.
        {
            const auto lamp = juce::Rectangle<float> (7.0f * k, 7.0f * k).withCentre ({ face.getRight() - 14.0f * k, face.getY() + 13.0f * k });
            const bool on = peakHoldFrames > 0;
            if (on)
            {
                g.setColour (red.withAlpha (0.35f));
                g.fillEllipse (lamp.expanded (3.0f * k));
            }
            g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xffff6a50) : juce::Colour (0xff5a1c16), lamp.getCentreX(), lamp.getY(),
                                                     on ? red.darker (0.2f) : juce::Colour (0xff2a0d0a), lamp.getCentreX(), lamp.getBottom(), false));
            g.fillEllipse (lamp);
            g.setColour (style.ink.withAlpha (0.6f));
            g.setFont (juce::FontOptions (7.0f * k, juce::Font::bold));
            g.drawText ("PEAK", juce::Rectangle<float> (30.0f * k, 9.0f * k).withCentre ({ lamp.getCentreX() - 1.0f * k, lamp.getBottom() + 7.0f * k }),
                        juce::Justification::centred);
        }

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
    static constexpr float minGain = 0.1f;                 // -20 VU at the left end
    static constexpr float maxGain = 1.4125375446227544f;  // +3 VU at the right end
    static constexpr float halfSweep = 0.68f;               // radians each side of vertical
    static constexpr float restPosition = -minGain / (maxGain - minGain); // the stop, left of -20

    static float angleFor (float t) noexcept { return -halfSweep + t * 2.0f * halfSweep; }

    static void drawTick (juce::Graphics& g, juce::Point<float> pivot, float radius, float t, float length, float width, juce::Colour c)
    {
        const float a = angleFor (t);
        g.setColour (c);
        g.drawLine (juce::Line<float> (pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + length, a)), width);
    }

    void timerCallback() override
    {
        const float ref = getReferenceDb();
        const float level = getLevel();
        float target = restPosition;
        if (level > 1.0e-6f)
            target = positionFor (20.0f * std::log10 (level) - ref);
        target = juce::jlimit (restPosition, 1.04f, target);

        // The audio side already moves like a VU movement; only smooth the 60 Hz steps.
        const float next = displayed + 0.6f * (target - displayed);

        bool changed = std::abs (next - displayed) > 0.0005f || ! juce::approximatelyEqual (ref, referenceDb);
        displayed = next;
        referenceDb = ref;

        const float peakDb = 20.0f * std::log10 (juce::jmax (1.0e-6f, getPeak()));
        if (peakDb >= peakLampDb)
        {
            changed |= peakHoldFrames == 0;
            peakHoldFrames = 45; // 0.75 s
        }
        else if (peakHoldFrames > 0 && --peakHoldFrames == 0)
            changed = true;

        if (changed)
            repaint();
    }

    std::function<float()> getLevel, getReferenceDb, getPeak;
    float displayed = restPosition;
    float referenceDb = -18.0f;
    int peakHoldFrames = 0;
};

} // namespace analog::gui
