#pragma once

// The Flow console look: knobs, switches and the fader cap are pre-rendered in
// Blender (tools/gui-render/flow_assets.py) and embedded as images. Knobs are
// filmstrips, one frame per pointer angle. Everything that has to stay crisp
// and aligned at any size (legends, scales, values) is drawn here instead.
//
// If an image is missing (e.g. while bootstrapping the assets) the plain
// vector look of AnalogLookAndFeel is used, so the editor always works.

#include <analog/gui/AnalogLookAndFeel.h>

#include <BinaryData.h>

#include <map>

namespace flow::gui
{

namespace colours
{
inline const juce::Colour paint { 0xffd2d6dc };      // silkscreen
inline const juce::Colour paintDim { 0xff8e9aac };
inline const juce::Colour ice { 0xff4db8ff };        // lamps, rules, logo accent
inline const juce::Colour readout { 0xffb9cde4 };    // value readouts
inline const juce::Colour navy { 0xff0c1a33 };
} // namespace colours

// Pre-rendered knob styles. Names match the filmstrips knob_<name>.png.
namespace knobs
{
inline constexpr auto hero = "alu_blue";    // spun aluminium cap, blue anodised skirt
inline constexpr auto alu = "alu_dark";     // spun aluminium cap, dark skirt
inline constexpr auto ice = "ice_dark";     // blue anodised cap
inline constexpr auto black = "black_dark";
inline constexpr auto red = "red_dark";
inline constexpr auto green = "green_dark";
inline constexpr auto copper = "copper_dark";
inline constexpr auto gold = "gold_dark";
} // namespace knobs

/** Geometry shared by the knob drawing, the legend layer and the layout export. */
struct KnobGeometry
{
    juce::Point<float> centre;
    float outer = 0.0f;  // half the rotary area
    float radius = 0.0f; // skirt radius of the knob

    static constexpr float radiusRatio = 0.70f;
    static constexpr float frameRatio = 1.25f;   // filmstrip frame half-size / knob radius (room for the shadow)
    static constexpr int numFrames = 128;
    static constexpr float startAngle = -0.75f * juce::MathConstants<float>::pi;
    static constexpr float endAngle = 0.75f * juce::MathConstants<float>::pi;

    static KnobGeometry of (juce::Rectangle<float> rotaryArea)
    {
        KnobGeometry k;
        k.centre = rotaryArea.getCentre();
        k.outer = juce::jmin (rotaryArea.getWidth(), rotaryArea.getHeight()) * 0.5f;
        k.radius = k.outer * radiusRatio;
        return k;
    }
};

class FlowLookAndFeel : public analog::gui::AnalogLookAndFeel
{
public:
    FlowLookAndFeel()
    {
        // The panel print typeface, embedded so Windows and Linux look the same.
        int size = 0;
        if (const auto* data = BinaryData::getNamedResource ("DejaVuSansCondensedBold_ttf", size))
            setDefaultSansSerifTypeface (juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size)));

        setColour (juce::Slider::textBoxTextColourId, colours::readout);
        setColour (juce::Label::textColourId, colours::paint);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0d1a2e));
        setColour (juce::PopupMenu::textColourId, colours::paint);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff1f4d8a));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    }

    static juce::Image loadImage (const char* resourceName)
    {
        int size = 0;
        if (auto* data = BinaryData::getNamedResource (resourceName, size))
            return juce::ImageCache::getFromMemory (data, size);
        return {};
    }

    bool hasRenderedAssets() const { return ! getStrip (knobs::alu).isNull(); }

    //==============================================================================
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto style = slider.getProperties().getWithDefault ("knobStyle", knobs::alu).toString();
        const auto strip = getStrip (style);
        if (strip.isNull())
        {
            AnalogLookAndFeel::drawRotarySlider (g, x, y, width, height, sliderPos, startAngle, endAngle, slider);
            return;
        }

        // Ticks and legends are part of the panel print (see the editor's legend layer).
        const auto k = KnobGeometry::of (juce::Rectangle<int> (x, y, width, height).toFloat());
        const float half = k.radius * KnobGeometry::frameRatio;
        const auto dest = juce::Rectangle<float> (half * 2.0f, half * 2.0f).withCentre (k.centre);

        const int frame = juce::jlimit (0, KnobGeometry::numFrames - 1,
                                        juce::roundToInt (sliderPos * static_cast<float> (KnobGeometry::numFrames - 1)));
        drawFrame (g, style, strip, frame, KnobGeometry::numFrames, dest);

        if (! slider.isEnabled())
        {
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillEllipse (dest.reduced (half - k.radius));
        }
    }

    //==============================================================================
    // Illuminated switches: button_<w>x<h>_<on|off>.png at the button's base size.
    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& colour,
                               bool isHighlighted, bool isDown) override
    {
        const auto image = buttonImage (button, button.getToggleState());
        if (image.isNull())
        {
            AnalogLookAndFeel::drawButtonBackground (g, button, colour, isHighlighted, isDown);
            return;
        }

        const float s = scaleOf (button);
        const auto dest = button.getLocalBounds().toFloat().expanded (buttonMargin * s);
        drawScaled (g, image, image.getBounds(), dest);

        if (isHighlighted || isDown)
        {
            auto lens = button.getLocalBounds().toFloat().reduced (5.0f * s, 4.0f * s);
            g.setColour (juce::Colours::white.withAlpha (isDown ? 0.14f : 0.06f));
            g.fillRoundedRectangle (lens, 2.0f * s);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool) override
    {
        const bool on = button.getToggleState();
        const float h = static_cast<float> (button.getHeight());
        // Legends printed on the lens: dark on a lit lens, grey on an unlit one.
        g.setColour (on ? juce::Colour (0xff04122a) : juce::Colour (0xffb4c0d2));
        g.setFont (juce::FontOptions (juce::jmin (h * 0.48f, 15.0f)));
        g.drawText (button.getButtonText(), button.getLocalBounds().translated (0, on ? 0 : 1), juce::Justification::centred);
    }

    //==============================================================================
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float minPos,
                           float maxPos, juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        const auto cap = loadCached ("fader_cap_png");
        if (cap.isNull() || style != juce::Slider::LinearVertical)
        {
            AnalogLookAndFeel::drawLinearSlider (g, x, y, width, height, sliderPos, minPos, maxPos, style, slider);
            return;
        }

        // The slot is part of the rendered panel; only the cap moves.
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
        const auto capRect = faderCapRect (bounds, sliderPos, scaleOf (slider));
        const float s = capRect.getWidth() / faderCapBase.x;
        drawScaled (g, cap, cap.getBounds(), capRect.expanded (faderCapMargin * s));
    }

    static juce::Rectangle<float> faderCapRect (juce::Rectangle<float> bounds, float sliderPos, float scale)
    {
        const float w = juce::jmin (bounds.getWidth() * 0.9f, faderCapBase.x * scale);
        return juce::Rectangle<float> (w, w * faderCapBase.y / faderCapBase.x).withCentre ({ bounds.getCentreX(), sliderPos });
    }

    int getSliderThumbRadius (juce::Slider& slider) override
    {
        if (slider.getSliderStyle() == juce::Slider::LinearVertical && hasRenderedAssets())
            return juce::roundToInt (faderCapRect (slider.getLocalBounds().toFloat(), 0.0f, scaleOf (slider)).getHeight() * 0.5f);
        return AnalogLookAndFeel::getSliderThumbRadius (slider);
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* label = AnalogLookAndFeel::createSliderTextBox (slider);
        label->setColour (juce::Label::textColourId, colours::readout);
        return label;
    }

    //==============================================================================
    // Scribble strip: a piece of console tape with marker-pen writing, slightly worn at the ends.
    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox&) override
    {
        auto r = juce::Rectangle<int> (width, height).toFloat().reduced (2.0f, 3.0f);
        juce::Path tape;
        const int teeth = 7;
        tape.startNewSubPath (r.getX() + 2.0f, r.getY());
        tape.lineTo (r.getRight() - 1.0f, r.getY() + 1.0f);
        for (int i = 1; i <= teeth; ++i) // torn right end
            tape.lineTo (r.getRight() - ((i % 2) != 0 ? 3.0f : 0.0f), r.getY() + r.getHeight() * static_cast<float> (i) / teeth);
        tape.lineTo (r.getX() + 1.0f, r.getBottom() - 0.5f);
        for (int i = teeth - 1; i >= 0; --i) // torn left end
            tape.lineTo (r.getX() + ((i % 2) != 0 ? 2.5f : 0.0f), r.getY() + r.getHeight() * static_cast<float> (i) / teeth);
        tape.closeSubPath();

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillPath (tape, juce::AffineTransform::translation (1.5f, 2.5f));
        juce::ColourGradient paper (juce::Colour (0xffeee6d0), r.getX(), r.getY(), juce::Colour (0xffd8ceb4), r.getRight(), r.getBottom(), false);
        paper.addColour (0.7, juce::Colour (0xffe6dcc2));
        g.setGradientFill (paper);
        g.fillPath (tape);

        // Fibres, grime from fingers at the ends.
        g.saveState();
        g.reduceClipRegion (tape);
        juce::Random rng (7);
        for (int i = 0; i < width / 2; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.02f + 0.03f * rng.nextFloat()));
            const float xx = r.getX() + rng.nextFloat() * r.getWidth();
            g.drawVerticalLine (juce::roundToInt (xx), r.getY(), r.getBottom());
        }
        for (float end : { r.getX(), r.getRight() })
        {
            juce::ColourGradient grime (juce::Colour (0x30302410), end, r.getCentreY(), juce::Colours::transparentBlack,
                                        end + (end < r.getCentreX() ? 40.0f : -40.0f), r.getCentreY(), true);
            g.setGradientFill (grime);
            g.fillRect (r);
        }
        g.restoreState();

        juce::Path arrow;
        const float ax = r.getRight() - 16.0f, ay = r.getCentreY();
        arrow.addTriangle (ax - 4.5f, ay - 2.0f, ax + 4.5f, ay - 2.0f, ax, ay + 3.5f);
        g.setColour (juce::Colour (0xff17264a).withAlpha (0.75f));
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        AnalogLookAndFeel::positionComboBoxText (box, label);
        label.setBounds (12, 1, box.getWidth() - 34, box.getHeight() - 2);
        label.setColour (juce::Label::textColourId, juce::Colour (0xff17264a));
        label.setFont (juce::FontOptions (static_cast<float> (box.getHeight()) * 0.52f, juce::Font::bold | juce::Font::italic));
    }

    //==============================================================================
    static constexpr float buttonMargin = 5.0f;              // rendered border around each switch, base px
    static constexpr juce::Point<float> faderCapBase { 46.0f, 62.0f };
    static constexpr float faderCapMargin = 8.0f;

    static juce::Point<int> baseSizeOf (const juce::Component& c)
    {
        if (auto v = c.getProperties()["baseSize"]; v.isArray())
            return { static_cast<int> (v[0]), static_cast<int> (v[1]) };
        return { c.getWidth(), c.getHeight() };
    }

private:
    // Editor scale of a component: its width over its width in the base layout.
    static float scaleOf (const juce::Component& c)
    {
        return static_cast<float> (c.getWidth()) / static_cast<float> (juce::jmax (1, baseSizeOf (c).x));
    }

    juce::Image loadCached (const juce::String& resource) const
    {
        auto it = images.find (resource);
        if (it == images.end())
            it = images.emplace (resource, loadImage (resource.toRawUTF8())).first;
        return it->second;
    }

    // Filmstrips are stored as colour (JPEG) plus one alpha frame (grey PNG), see flow_assets.py.
    juce::Image getStrip (const juce::String& style) const
    {
        const auto key = "knob_" + style;
        if (auto it = images.find (key); it != images.end())
            return it->second;

        auto colour = loadImage ((key + "_jpg").toRawUTF8());
        const auto alpha = loadImage ((key + "_alpha_png").toRawUTF8());
        juce::Image strip;
        // One alpha frame serves every frame of the strip (the outline does not change as the knob turns).
        if (colour.isValid() && alpha.isValid() && alpha.getWidth() == colour.getWidth() && alpha.getHeight() == alpha.getWidth())
        {
            const int side = alpha.getWidth();
            strip = juce::Image (juce::Image::ARGB, colour.getWidth(), colour.getHeight(), false);
            const juce::Image::BitmapData c (colour, juce::Image::BitmapData::readOnly);
            const juce::Image::BitmapData a (alpha, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData out (strip, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < out.height; ++y)
                for (int x = 0; x < out.width; ++x)
                {
                    auto px = c.getPixelColour (x, y).withAlpha (a.getPixelColour (x, y % side).getBrightness());
                    out.setPixelColour (x, y, px);
                }
        }
        images.emplace (key, strip);
        return strip;
    }

    juce::Image buttonImage (const juce::Button& b, bool on) const
    {
        const auto base = baseSizeOf (b);
        return loadCached ("button_" + juce::String (base.x) + "x" + juce::String (base.y) + (on ? "_on_png" : "_off_png"));
    }

public:
    // Draws src scaled into dest. Large reductions are done in halving steps and cached,
    // so small knobs stay sharp instead of aliasing.
    void drawScaled (juce::Graphics& g, const juce::Image& image, juce::Rectangle<int> src, juce::Rectangle<float> dest) const
    {
        const float phys = g.getInternalContext().getPhysicalPixelScaleFactor();
        const float ratio = static_cast<float> (src.getWidth()) / juce::jmax (1.0f, dest.getWidth() * phys);
        const auto& reduced = reducedCopy (image, ratio);
        const float k = static_cast<float> (reduced.getWidth()) / static_cast<float> (image.getWidth());
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (reduced, dest.getX(), dest.getY(), dest.getWidth(), dest.getHeight(),
                     juce::roundToInt (static_cast<float> (src.getX()) * k), juce::roundToInt (static_cast<float> (src.getY()) * k),
                     juce::roundToInt (static_cast<float> (src.getWidth()) * k), juce::roundToInt (static_cast<float> (src.getHeight()) * k));
    }

private:
    void drawFrame (juce::Graphics& g, const juce::String&, const juce::Image& strip, int frame, int numFrames,
                    juce::Rectangle<float> dest) const
    {
        const int side = strip.getWidth();
        juce::ignoreUnused (numFrames);
        drawScaled (g, strip, { 0, frame * side, side, side }, dest);
    }

    const juce::Image& reducedCopy (const juce::Image& image, float ratio) const
    {
        int halvings = 0;
        while (ratio > 1.9f && halvings < 3)
        {
            ratio *= 0.5f;
            ++halvings;
        }

        auto& chain = reductions[image.getPixelData().get()];
        if (chain.empty())
            chain.push_back (image);
        while (static_cast<int> (chain.size()) <= halvings)
        {
            const auto& prev = chain.back();
            chain.push_back (prev.rescaled (juce::jmax (1, prev.getWidth() / 2), juce::jmax (1, prev.getHeight() / 2),
                                            juce::Graphics::highResamplingQuality));
        }
        return chain[static_cast<size_t> (halvings)];
    }

    mutable std::map<juce::String, juce::Image> images;
    mutable std::map<const void*, std::vector<juce::Image>> reductions;
};

} // namespace flow::gui
