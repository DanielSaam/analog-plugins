#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = WaterVerbEditor::baseWidth;
constexpr int baseHeight = WaterVerbEditor::baseHeight;
constexpr int titleHeight = 26;

juce::var rectVar (juce::Rectangle<int> r) { return juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
juce::var rgbVar (const float* c) { return juce::Array<juce::var> { c[0], c[1], c[2] }; }

// Layout in base (unscaled) coordinates.
const juce::Rectangle<int> tankArea { 14, 70, 420, 214 };
const juce::Rectangle<int> preDelayArea { 442, 70, 200, 214 };
const juce::Rectangle<int> driverArea { 650, 70, 436, 214 };
const juce::Rectangle<int> sendArea { 14, 292, 290, 174 };
const juce::Rectangle<int> spaceArea { 312, 292, 290, 174 };
const juce::Rectangle<int> duckArea { 610, 292, 160, 174 };
const juce::Rectangle<int> outputArea { 778, 292, 308, 174 };

// The panel colour. Same family as FlowVocalStrip and BusComp (anodised brushed
// aluminium, raised plates, steel screws, the same knob set), its own colour.
// Blender colours are linear RGB; the print colours are sRGB.
// Aubergine with silver (the favourite of the colour samples).
namespace theme
{
// THEME-START (variants are swapped in here for the colour samples)
const analog::gui::console::Palette palette {
    juce::Colour (0xffe6e2ea),   // paint: pearl silkscreen
    juce::Colour (0xffa69eb0),
    juce::Colour (0xffd4d8e0),   // accent: silver
    juce::Colour (0xffe8e4ee),   // readout
    juce::Colour (0xff120a18), juce::Colour (0xff4a3060),
    juce::Colour (0xff100c14), juce::Colour (0xffd8d4e0)
};
constexpr float panel[] { 0.034f, 0.012f, 0.050f };   // aubergine anodised
constexpr float plate[] { 0.013f, 0.005f, 0.020f };
constexpr float accent[] { 0.68f, 0.71f, 0.78f };     // print accent and lamps (linear)
constexpr float skirt[] { 0.42f, 0.44f, 0.50f };      // silver skirt of the hero knobs
// THEME-END
} // namespace theme

constexpr auto hero = "alu_verb"; // spun aluminium cap, skirt in the panel's accent

namespace knobs
{
constexpr auto alu = "alu_dark";
constexpr auto black = "black_dark";
constexpr auto red = "red_dark";
constexpr auto gold = "gold_dark";
constexpr auto copper = "copper_dark";
constexpr auto green = "green_dark";
} // namespace knobs
} // namespace

WaterVerbEditor::WaterVerbEditor (WaterVerbProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      lookAndFeel (theme::palette),
      meter ([this] { return processor.getDriveVu(); }, [] { return WaterVerbProcessor::vuReferenceDb; },
             [this] { return processor.getDrivePeak(); })
{
    using namespace waterverb;
    setLookAndFeel (&lookAndFeel);
    background = analog::gui::console::ConsoleLookAndFeel::loadImage ("panel_jpg");
    paintWear = analog::gui::console::ConsoleLookAndFeel::loadImage ("paint_wear_png");

    addKnob (decay, params::decay, "DECAY", hero);
    decay.minLegend = "0.3s";
    decay.maxLegend = "10s";
    addKnob (damping, params::damping, "DAMPING", knobs::gold);
    damping.minLegend = "1k";
    damping.maxLegend = "20k";
    addTypeButton (plate, "typePlate", "PLATE", 0);
    addTypeButton (spring, "typeSpring", "SPRING", 1);
    typeAttachment->sendInitialUpdate();

    addKnob (preDelay, params::preDelay, "TIME ms", hero);
    preDelay.minLegend = "0";
    preDelay.maxLegend = "250";

    addKnob (drive, params::drive, "DRIVE", knobs::red);
    drive.minLegend = "0";
    drive.maxLegend = "100";
    meter.peakLampDb = -6.0f;
    addAndMakeVisible (meter);

    addKnob (lowCut, params::lowCut, "LOW CUT", knobs::alu);
    lowCut.minLegend = "20";
    lowCut.maxLegend = "1k";
    addKnob (highCut, params::highCut, "HIGH CUT", knobs::alu);
    highCut.minLegend = "1k";
    highCut.maxLegend = "20k";

    addKnob (modulation, params::modulation, "MOTION", knobs::copper);
    modulation.minLegend = "0";
    modulation.maxLegend = "100";
    addKnob (width, params::width, "WIDTH", knobs::alu);
    width.minLegend = "MONO";
    width.maxLegend = "WIDE";

    addKnob (duck, params::duck, "AMOUNT", knobs::gold);
    duck.minLegend = "0";
    duck.maxLegend = "100";

    addKnob (mix, params::mix, "MIX", hero);
    mix.minLegend = "DRY";
    mix.maxLegend = "WET";
    addKnob (output, params::output, "OUTPUT dB", knobs::black);
    output.minLegend = "-12";
    output.maxLegend = "+12";

    sections = { { "TANK", tankArea }, { "PRE-DELAY", preDelayArea }, { "DRIVER", driverArea }, { "SEND EQ", sendArea },
                 { "SPACE", spaceArea }, { "DUCK", duckArea }, { "OUTPUT", outputArea } };

    setResizable (true, true);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (baseWidth, baseHeight);

    timerCallback();
    startTimerHz (10);
}

WaterVerbEditor::~WaterVerbEditor()
{
    setLookAndFeel (nullptr);
}

// Motion only moves the plate: the knob is greyed out for the spring.
void WaterVerbEditor::timerCallback()
{
    modulation.slider.setEnabled (! spring.button.getToggleState());
}

void WaterVerbEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, const char* style)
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

// The two type switches work as a radio pair on the "type" choice parameter.
void WaterVerbEditor::addTypeButton (Button& b, const char* id, const juce::String& text, int index)
{
    b.button.setButtonText (text);
    b.button.setClickingTogglesState (false);
    b.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    b.button.setComponentID (id);
    b.button.onClick = [this, index] { typeAttachment->setValueAsCompleteGesture (static_cast<float> (index)); };
    addAndMakeVisible (b.button);

    if (typeAttachment == nullptr)
    {
        auto* param = processor.getState().getParameter (waterverb::params::type);
        typeAttachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float value)
        {
            const bool isSpring = value > 0.5f;
            plate.button.setToggleState (! isSpring, juce::dontSendNotification);
            spring.button.setToggleState (isSpring, juce::dontSendNotification);
        });
    }
}

int WaterVerbEditor::px (float v) const
{
    return juce::roundToInt (v * static_cast<float> (getWidth()) / static_cast<float> (baseWidth));
}

juce::Rectangle<int> WaterVerbEditor::scaled (juce::Rectangle<int> b) const
{
    return { px (static_cast<float> (b.getX())), px (static_cast<float> (b.getY())),
             px (static_cast<float> (b.getWidth())), px (static_cast<float> (b.getHeight())) };
}

void WaterVerbEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell, int maxKnobWidth, int legendGap)
{
    knob.label.setBounds (cell.removeFromTop (px (14.0f)));
    cell.removeFromTop (px (static_cast<float> (legendGap)));
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
    knob.slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), px (static_cast<float> (maxKnobWidth))), cell.getHeight()));
}

void WaterVerbEditor::resized()
{
    const auto bodyOf = [this] (juce::Rectangle<int> base) { return scaled (base.withTrimmedTop (titleHeight).reduced (8, 6)); };
    const auto titleButton = [this] (juce::Rectangle<int> base, int fromRight, int buttonWidth)
    { return scaled ({ base.getRight() - fromRight - buttonWidth, base.getY() + 4, buttonWidth, titleHeight - 8 }); };

    // Tank: decay and damping, the type switches in the title bar.
    {
        auto body = bodyOf (tankArea);
        placeKnob (decay, body.removeFromLeft (px (210.0f)), 160);
        placeKnob (damping, body, 128);
        spring.button.setBounds (titleButton (tankArea, 8, 64));
        plate.button.setBounds (titleButton (tankArea, 8 + 64 + 6, 52));
    }

    placeKnob (preDelay, bodyOf (preDelayArea), 160);

    // Driver: the level into the tank and the drive of the driver amplifier.
    {
        auto body = bodyOf (driverArea);
        auto meterCell = body.removeFromLeft (px (290.0f));
        meter.setBounds (meterCell.withSizeKeepingCentre (meterCell.getWidth() - px (24.0f), px (140.0f)).translated (0, -px (4.0f)));
        placeKnob (drive, body, 124);
    }

    {
        auto body = bodyOf (sendArea);
        const int w = body.getWidth() / 2;
        placeKnob (lowCut, body.removeFromLeft (w), 120);
        placeKnob (highCut, body, 120);
    }
    {
        auto body = bodyOf (spaceArea);
        const int w = body.getWidth() / 2;
        placeKnob (modulation, body.removeFromLeft (w), 120);
        placeKnob (width, body, 120);
    }
    placeKnob (duck, bodyOf (duckArea), 120);
    {
        auto body = bodyOf (outputArea);
        const int w = body.getWidth() / 2;
        placeKnob (mix, body.removeFromLeft (w), 140);
        placeKnob (output, body, 120);
    }

    // Base sizes let the look and feel pick the matching pre-rendered switch and scale it.
    const float s = static_cast<float> (getWidth()) / baseWidth;
    for (const auto* b : allButtons())
    {
        auto& button = const_cast<juce::TextButton&> (b->button);
        button.getProperties().set ("baseSize", juce::Array<juce::var> { juce::roundToInt (static_cast<float> (button.getWidth()) / s),
                                                                         juce::roundToInt (static_cast<float> (button.getHeight()) / s) });
    }

    legendLayerScale = 0.0f;
}

std::vector<const WaterVerbEditor::Knob*> WaterVerbEditor::allKnobs() const
{
    return { &decay, &damping, &preDelay, &drive, &lowCut, &highCut, &modulation, &width, &duck, &mix, &output };
}

std::vector<const WaterVerbEditor::Button*> WaterVerbEditor::allButtons() const
{
    return { &plate, &spring };
}

// Fallback when the rendered panel is not available.
void WaterVerbEditor::paintVectorPanel (juce::Graphics& g) const
{
    namespace c = analog::gui::colours;
    const float s = static_cast<float> (getWidth()) / baseWidth;
    juce::ColourGradient frame (c::panelTop, 0.0f, 0.0f, c::panelBottom, 0.0f, static_cast<float> (getHeight()), false);
    g.setGradientFill (frame);
    g.fillAll();

    g.setColour (theme::palette.paint);
    g.setFont (juce::FontOptions (26.0f * s, juce::Font::bold));
    g.drawText ("FLOW  WATERVERB", scaled ({ 24, 12, 400, 40 }).toFloat(), juce::Justification::centredLeft);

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
void WaterVerbEditor::drawKnobScale (juce::Graphics& g, const Knob& knob, float s) const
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
void WaterVerbEditor::drawLegends (juce::Graphics& g, float s) const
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

    g.setColour (palette.paint);
    g.setFont (font (9.5f));
    g.drawText ("TANK LEVEL", juce::Rectangle<float> (static_cast<float> (meter.getX()), static_cast<float> (meter.getBottom()) + 6.0f * s,
                                                                         static_cast<float> (meter.getWidth()), 14.0f * s),
                juce::Justification::centred);
}

// Renders the legends once per size, then lets the paint wear off where hands
// have touched the panel (paint_wear.png, rendered with the panel).
void WaterVerbEditor::rebuildLegendLayer (float physicalScale)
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

void WaterVerbEditor::paint (juce::Graphics& g)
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

juce::var WaterVerbEditor::describeLayout() const
{
    using Geometry = analog::gui::console::KnobGeometry;
    auto* root = new juce::DynamicObject();
    root->setProperty ("size", juce::Array<juce::var> { getWidth(), getHeight() });
    root->setProperty ("titleHeight", titleHeight);

    // Panel colour and header for the render (flow_assets.py defaults to the Flow theme).
    auto* t = new juce::DynamicObject();
    t->setProperty ("panel", rgbVar (theme::panel));
    t->setProperty ("plate", rgbVar (theme::plate));
    t->setProperty ("accent", rgbVar (theme::accent));
    auto* heroStyle = new juce::DynamicObject();
    heroStyle->setProperty ("skirt", rgbVar (theme::skirt));
    heroStyle->setProperty ("cap", "alu");
    heroStyle->setProperty ("pointer", "dark");
    auto* styles = new juce::DynamicObject();
    styles->setProperty (hero, heroStyle);
    t->setProperty ("knobStyles", styles);
    t->setProperty ("brand", "flow");
    t->setProperty ("title", "WATERVERB");
    t->setProperty ("tagline", "PLATE & SPRING REVERB   |   DRIVER   |   DUCKING");
    t->setProperty ("logo", "plate");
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

    juce::Array<juce::var> buttonList;
    for (const auto* b : allButtons())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", b->button.getComponentID());
        o->setProperty ("rect", rectVar (b->button.getBounds()));
        buttonList.add (o);
    }
    root->setProperty ("buttons", buttonList);
    root->setProperty ("buttonMargin", analog::gui::console::ConsoleLookAndFeel::buttonMargin);
    root->setProperty ("needleMeters", juce::Array<juce::var> { rectVar (meter.getBounds()) });
    root->setProperty ("ledMeters", juce::Array<juce::var>());
    return root;
}
