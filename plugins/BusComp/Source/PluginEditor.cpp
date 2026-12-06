#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = BusCompEditor::baseWidth;
constexpr int baseHeight = BusCompEditor::baseHeight;
constexpr int titleHeight = 26;

juce::var rectVar (juce::Rectangle<int> r) { return juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
juce::var rgbVar (float r, float g, float b) { return juce::Array<juce::var> { r, g, b }; }

// Layout in base (unscaled) coordinates.
const juce::Rectangle<int> compArea { 14, 70, 640, 214 };
const juce::Rectangle<int> meterArea { 662, 70, 324, 214 };
const juce::Rectangle<int> scArea { 14, 292, 200, 174 };
const juce::Rectangle<int> colourArea { 222, 292, 200, 174 };
const juce::Rectangle<int> outputArea { 430, 292, 556, 174 };

// The panel colour. Same family as FlowVocalStrip (anodised brushed aluminium,
// raised plates, steel screws, the same knob set), its own colour and accent.
// Blender colours are linear RGB; the print colours are sRGB.
namespace theme
{
const analog::gui::console::Palette palette {
    juce::Colour (0xffe4ddd2),   // paint: warm white silkscreen
    juce::Colour (0xffa59a8c),
    juce::Colour (0xffe8a33c),   // accent: amber
    juce::Colour (0xffe6d6bc),   // readout
    juce::Colour (0xff1c1a18), juce::Colour (0xff6a4a1c),
    juce::Colour (0xff1e1204), juce::Colour (0xffd2c6b4)
};
constexpr float panel[] { 0.052f, 0.054f, 0.060f };   // graphite anodised
constexpr float plate[] { 0.020f, 0.021f, 0.024f };
constexpr float accent[] { 0.85f, 0.42f, 0.07f };     // print accent and lamps (linear)
constexpr float skirt[] { 0.55f, 0.25f, 0.035f };     // anodised skirt of the hero knobs
constexpr auto hero = "alu_amber";                    // spun aluminium cap, amber skirt
} // namespace theme

namespace knobs
{
constexpr auto alu = "alu_dark";
constexpr auto black = "black_dark";
constexpr auto red = "red_dark";
constexpr auto gold = "gold_dark";
constexpr auto copper = "copper_dark";
} // namespace knobs
} // namespace

BusCompEditor::BusCompEditor (BusCompProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      lookAndFeel (theme::palette),
      meter ([this] { return processor.getGainReductionDb(); }, 20.0f, "GAIN REDUCTION dB")
{
    using namespace buscomp;
    setLookAndFeel (&lookAndFeel);
    background = analog::gui::console::ConsoleLookAndFeel::loadImage ("panel_jpg");
    paintWear = analog::gui::console::ConsoleLookAndFeel::loadImage ("paint_wear_png");

    addKnob (threshold, params::threshold, "THRESHOLD", theme::hero);
    threshold.minLegend = "-40";
    threshold.maxLegend = "0";
    addKnob (ratio, params::ratio, "RATIO", knobs::black);
    ratio.stepLegends = { "1.5", "2", "4", "10" };
    addKnob (attack, params::attack, "ATTACK ms", knobs::copper);
    attack.stepLegends = { ".1", ".3", "1", "3", "10", "30" };
    addKnob (release, params::release, "RELEASE s", knobs::copper);
    release.stepLegends = { ".1", ".3", ".6", "1.2", "A" };
    addKnob (hpf, params::sidechainHpf, "HPF Hz", knobs::alu);
    hpf.stepLegends = { "OFF", "60", "90", "150", "250" };
    addKnob (drive, params::drive, "DRIVE", knobs::red);
    drive.minLegend = "0";
    drive.maxLegend = "100";
    addKnob (makeup, params::makeup, "MAKEUP", knobs::gold);
    makeup.minLegend = "0";
    makeup.maxLegend = "+20";
    addKnob (mix, params::mix, "MIX", theme::hero);
    mix.minLegend = "DRY";
    mix.maxLegend = "WET";

    meter.setStyle (analog::gui::NeedleMeter::Style::backlit());
    addAndMakeVisible (meter);

    sections = { { "COMPRESSOR", compArea }, { "GAIN REDUCTION", meterArea }, { "SIDECHAIN", scArea },
                 { "COLOUR", colourArea }, { "OUTPUT", outputArea } };

    setResizable (true, true);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (baseWidth, baseHeight);
}

BusCompEditor::~BusCompEditor()
{
    setLookAndFeel (nullptr);
}

void BusCompEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, const char* style)
{
    knob.slider.getProperties().set ("knobStyle", style);
    knob.slider.setComponentID (paramId);
    knob.slider.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    addAndMakeVisible (knob.slider);

    knob.label.setText (label, juce::dontSendNotification);
    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.getState(), paramId, knob.slider);

    if (auto* param = processor.getState().getParameter (paramId))
        knob.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

int BusCompEditor::px (float v) const
{
    return juce::roundToInt (v * static_cast<float> (getWidth()) / static_cast<float> (baseWidth));
}

juce::Rectangle<int> BusCompEditor::scaled (juce::Rectangle<int> b) const
{
    return { px (static_cast<float> (b.getX())), px (static_cast<float> (b.getY())),
             px (static_cast<float> (b.getWidth())), px (static_cast<float> (b.getHeight())) };
}

void BusCompEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell, int maxKnobWidth, int legendGap)
{
    knob.label.setBounds (cell.removeFromTop (px (14.0f)));
    cell.removeFromTop (px (static_cast<float> (legendGap)));
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
    knob.slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), px (static_cast<float> (maxKnobWidth))), cell.getHeight()));
}

void BusCompEditor::resized()
{
    const auto bodyOf = [this] (juce::Rectangle<int> base) { return scaled (base.withTrimmedTop (titleHeight).reduced (8, 6)); };

    // Compressor: big threshold, then the three rotary switches.
    {
        auto body = bodyOf (compArea);
        placeKnob (threshold, body.removeFromLeft (px (180.0f)), 160);
        const int w = body.getWidth() / 3;
        for (auto* k : { &ratio, &attack, &release })
            placeKnob (*k, body.removeFromLeft (w), 112);
    }

    meter.setBounds (bodyOf (meterArea).reduced (px (10.0f), px (4.0f)));

    placeKnob (hpf, bodyOf (scArea), 150, 12); // room for the step printed at 12 o'clock
    placeKnob (drive, bodyOf (colourArea), 150);
    {
        auto body = bodyOf (outputArea);
        const int w = body.getWidth() / 2;
        placeKnob (makeup, body.removeFromLeft (w), 150);
        placeKnob (mix, body, 150);
    }

    legendLayerScale = 0.0f;
}

std::vector<const BusCompEditor::Knob*> BusCompEditor::allKnobs() const
{
    return { &threshold, &ratio, &attack, &release, &hpf, &drive, &makeup, &mix };
}

// Fallback when the rendered panel is not available.
void BusCompEditor::paintVectorPanel (juce::Graphics& g) const
{
    namespace c = analog::gui::colours;
    const float s = static_cast<float> (getWidth()) / baseWidth;
    juce::ColourGradient frame (c::panelTop, 0.0f, 0.0f, c::panelBottom, 0.0f, static_cast<float> (getHeight()), false);
    g.setGradientFill (frame);
    g.fillAll();

    g.setColour (theme::palette.paint);
    g.setFont (juce::FontOptions (28.0f * s, juce::Font::bold));
    g.drawText ("FLOW", scaled ({ 24, 12, 120, 40 }).toFloat(), juce::Justification::centredLeft);
    g.setColour (theme::palette.accent);
    g.setFont (juce::FontOptions (13.0f * s, juce::Font::bold));
    g.drawText ("BUS COMP", scaled ({ 190, 12, 200, 40 }).toFloat(), juce::Justification::centredLeft);

    for (const auto& section : sections)
    {
        const auto area = scaled (section.bounds).toFloat();
        g.setColour (c::sectionFill);
        g.fillRoundedRectangle (area, 5.0f * s);
        g.setColour (c::sectionEdge);
        g.drawRoundedRectangle (area, 5.0f * s, 1.2f * s);
    }
}

// Painted scale around a knob: one tick per step for rotary switches, with the
// step printed next to it; otherwise eleven ticks and the ends printed.
void BusCompEditor::drawKnobScale (juce::Graphics& g, const Knob& knob, float s) const
{
    using Geometry = analog::gui::console::KnobGeometry;
    auto& slider = knob.slider;
    const auto layout = const_cast<analog::gui::console::ConsoleLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (slider));
    const auto k = Geometry::of (layout.sliderBounds.toFloat() + slider.getPosition().toFloat());

    const bool stepped = ! knob.stepLegends.isEmpty();
    const int numTicks = stepped ? knob.stepLegends.size() : 11;
    const auto& palette = lookAndFeel.getPalette();

    g.setFont (juce::FontOptions (9.5f * s, juce::Font::bold));
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const float a = Geometry::startAngle + t * (Geometry::endAngle - Geometry::startAngle);
        const bool major = stepped || i % 5 == 0 || i % 2 == 0;
        const float inner = k.radius + k.outer * 0.10f;
        const float outer = inner + k.outer * (major ? 0.14f : 0.08f);
        g.setColour (palette.paint);
        g.drawLine (juce::Line<float> (k.centre.getPointOnCircumference (inner, a), k.centre.getPointOnCircumference (outer, a)),
                    (major ? 2.0f : 1.4f) * juce::jlimit (0.7f, 1.6f, s));

        juce::String legend;
        if (stepped)
            legend = knob.stepLegends[i];
        else if (i == 0)
            legend = knob.minLegend;
        else if (i == numTicks - 1)
            legend = knob.maxLegend;

        if (legend.isNotEmpty())
        {
            const auto at = k.centre.getPointOnCircumference (outer + 11.0f * s, a);
            g.drawText (legend, juce::Rectangle<float> (34.0f * s, 12.0f * s).withCentre (at), juce::Justification::centred);
        }
    }
}

// Everything printed on the panel: section titles and rules, knob legends and scales.
void BusCompEditor::drawLegends (juce::Graphics& g, float s) const
{
    const auto& palette = lookAndFeel.getPalette();
    const auto font = [s] (float size) { return juce::FontOptions (size * s, juce::Font::bold); };

    for (const auto& section : sections)
    {
        const auto area = scaled (section.bounds).toFloat();
        const auto title = area.withHeight (static_cast<float> (titleHeight) * s);
        g.setColour (palette.paint);
        g.setFont (font (12.5f));
        g.drawText (section.title, title.reduced (12.0f * s, 0.0f).translated (0.0f, 1.0f * s), juce::Justification::centredLeft);
        g.setColour (palette.accent.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float> (area.getX() + 10.0f * s, title.getBottom() + 1.0f * s, area.getWidth() - 20.0f * s, 1.3f * s));
    }

    for (const auto* knob : allKnobs())
    {
        drawKnobScale (g, *knob, s);
        g.setColour (palette.paint);
        g.setFont (font (10.5f));
        g.drawText (knob->label.getText(), knob->label.getBounds().toFloat(), juce::Justification::centred);
    }
}

// Renders the legends once per size, then lets the paint wear off where hands
// have touched the panel (paint_wear.png, rendered with the panel).
void BusCompEditor::rebuildLegendLayer (float physicalScale)
{
    const int w = juce::roundToInt (static_cast<float> (getWidth()) * physicalScale);
    const int h = juce::roundToInt (static_cast<float> (getHeight()) * physicalScale);
    legendLayer = juce::Image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
    {
        juce::Graphics lg (legendLayer);
        lg.addTransform (juce::AffineTransform::scale (physicalScale));
        drawLegends (lg, static_cast<float> (getWidth()) / baseWidth);
    }

    if (paintWear.isValid())
    {
        const auto mask = paintWear.rescaled (legendLayer.getWidth(), legendLayer.getHeight(), juce::Graphics::mediumResamplingQuality)
                              .convertedToFormat (juce::Image::SingleChannel);
        juce::Image::BitmapData dst (legendLayer, juce::Image::BitmapData::readWrite);
        const juce::Image::BitmapData src (mask, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < dst.height; ++y)
            for (int x = 0; x < dst.width; ++x)
            {
                auto* pixel = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x, y));
                pixel->multiplyAlpha (static_cast<juce::uint8> (*src.getPixelPointer (x, y)));
            }
    }

    legendLayerScale = physicalScale;
}

void BusCompEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float phys = g.getInternalContext().getPhysicalPixelScaleFactor();

    if (background.isValid())
        lookAndFeel.drawScaled (g, background, background.getBounds(), bounds);
    else
        paintVectorPanel (g);

    if (! juce::approximatelyEqual (legendLayerScale, phys))
        rebuildLegendLayer (phys);

    // Silkscreen ink sits on the metal: a faint dark edge below each stroke, then the paint.
    const float s = static_cast<float> (getWidth()) / baseWidth;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawImage (legendLayer, bounds.translated (0.0f, 0.8f * s), juce::RectanglePlacement::stretchToFit, true);
    g.setOpacity (0.94f);
    g.drawImage (legendLayer, bounds, juce::RectanglePlacement::stretchToFit, false);
}

juce::var BusCompEditor::describeLayout() const
{
    using Geometry = analog::gui::console::KnobGeometry;
    auto* root = new juce::DynamicObject();
    root->setProperty ("size", juce::Array<juce::var> { getWidth(), getHeight() });
    root->setProperty ("titleHeight", titleHeight);

    // Panel colour and header for the render (flow_assets.py defaults to the Flow theme).
    auto* t = new juce::DynamicObject();
    t->setProperty ("panel", rgbVar (theme::panel[0], theme::panel[1], theme::panel[2]));
    t->setProperty ("plate", rgbVar (theme::plate[0], theme::plate[1], theme::plate[2]));
    t->setProperty ("accent", rgbVar (theme::accent[0], theme::accent[1], theme::accent[2]));
    auto* heroStyle = new juce::DynamicObject();
    heroStyle->setProperty ("skirt", rgbVar (theme::skirt[0], theme::skirt[1], theme::skirt[2]));
    heroStyle->setProperty ("cap", "alu");
    heroStyle->setProperty ("pointer", "dark");
    auto* styles = new juce::DynamicObject();
    styles->setProperty (theme::hero, heroStyle);
    t->setProperty ("knobStyles", styles);
    t->setProperty ("brand", "flow"); // the Flow maker's mark, as on every plugin of the family
    t->setProperty ("title", "BUS COMP");
    t->setProperty ("logo", "needle");  // the product's own mark after its name
    t->setProperty ("tagline", "VCA STEREO BUS COMPRESSOR");
    root->setProperty ("theme", t);

    juce::Array<juce::var> sectionList;
    for (const auto& section : sections)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("title", section.title);
        o->setProperty ("rect", rectVar (section.bounds));
        sectionList.add (o);
    }
    root->setProperty ("sections", sectionList);

    juce::Array<juce::var> knobList;
    for (const auto* knob : allKnobs())
    {
        const auto layout = const_cast<analog::gui::console::ConsoleLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (knob->slider));
        const auto k = Geometry::of (layout.sliderBounds.toFloat() + knob->slider.getPosition().toFloat());
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", knob->slider.getComponentID());
        o->setProperty ("style", knob->slider.getProperties()["knobStyle"]);
        o->setProperty ("centre", juce::Array<juce::var> { k.centre.x, k.centre.y });
        o->setProperty ("radius", k.radius);
        knobList.add (o);
    }
    root->setProperty ("knobs", knobList);
    root->setProperty ("knobFrames", Geometry::numFrames);
    root->setProperty ("knobFrameRatio", Geometry::frameRatio);

    root->setProperty ("buttons", juce::Array<juce::var>());
    root->setProperty ("buttonMargin", analog::gui::console::ConsoleLookAndFeel::buttonMargin);
    root->setProperty ("needleMeters", juce::Array<juce::var> { rectVar (meter.getBounds()) });
    root->setProperty ("ledMeters", juce::Array<juce::var>());
    return root;
}
