#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = ReelDriveEditor::baseWidth;
constexpr int baseHeight = ReelDriveEditor::baseHeight;
constexpr int titleHeight = 26;

juce::var rectVar (juce::Rectangle<int> r) { return juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
juce::var rgbVar (const float* c) { return juce::Array<juce::var> { c[0], c[1], c[2] }; }

// Layout in base (unscaled) coordinates.
const juce::Rectangle<int> recordArea { 14, 70, 420, 214 };
const juce::Rectangle<int> meterArea { 442, 70, 644, 214 };
const juce::Rectangle<int> tapeArea { 14, 292, 420, 174 };
const juce::Rectangle<int> outputArea { 442, 292, 644, 174 };

constexpr int speedButtonWidth = 64, speedButtonHeight = 26;

// The panel colour. Same family as the other Flow Suite plugins (anodised brushed
// aluminium, raised plates, steel screws, the same knob set), its own colour.
// Blender colours are linear RGB; the print colours are sRGB.
// Oxblood with copper: the warm red-brown of an old tape machine.
namespace theme
{
// THEME-START (variants are swapped in here for the colour samples)
const analog::gui::console::Palette palette {
    juce::Colour (0xffefe4d6),   // paint: warm cream silkscreen
    juce::Colour (0xffb49c8c),
    juce::Colour (0xffe0965e),   // accent: copper
    juce::Colour (0xfff2e2d0),   // readout
    juce::Colour (0xff1c0a08), juce::Colour (0xff6a2c1c),
    juce::Colour (0xff1a0a04), juce::Colour (0xffe6d4c4)
};
constexpr float panel[] { 0.062f, 0.010f, 0.009f };   // oxblood anodised
constexpr float plate[] { 0.024f, 0.004f, 0.004f };
constexpr float accent[] { 0.78f, 0.34f, 0.14f };     // print accent and lamps (linear)
constexpr float skirt[] { 0.52f, 0.20f, 0.08f };      // copper skirt of the hero knob
// THEME-END
} // namespace theme

constexpr auto hero = "copper_reel"; // spun aluminium cap, copper skirt

namespace knobs
{
constexpr auto alu = "alu_dark";
constexpr auto black = "black_dark";
constexpr auto copper = "copper_dark";
} // namespace knobs
} // namespace

ReelDriveEditor::ReelDriveEditor (ReelDriveProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      lookAndFeel (theme::palette),
      meterLeft ([this] { return processor.getRecordVu (0); }, [] { return ReelDriveProcessor::vuReferenceDb; },
                 [this] { return processor.getRecordPeak (0); }),
      meterRight ([this] { return processor.getRecordVu (1); }, [] { return ReelDriveProcessor::vuReferenceDb; },
                  [this] { return processor.getRecordPeak (1); })
{
    using namespace reeldrive;
    setLookAndFeel (&lookAndFeel);
    background = analog::gui::console::ConsoleLookAndFeel::loadImage ("panel_jpg");
    paintWear = analog::gui::console::ConsoleLookAndFeel::loadImage ("paint_wear_png");

    addKnob (input, params::input, "INPUT dB", hero);
    input.minLegend = "-12";
    input.maxLegend = "+24";
    addKnob (bias, params::bias, "BIAS", knobs::copper);
    bias.minLegend = "UNDER";
    bias.maxLegend = "OVER";

    // The lamp lights where the tape is driven hard (about 3 % THD at 1 kHz).
    for (auto* m : { &meterLeft, &meterRight })
    {
        m->peakLampDb = -6.0f;
        addAndMakeVisible (*m);
    }

    addSpeedButton (speedButtons[0], "speed75", "7.5", 0);
    addSpeedButton (speedButtons[1], "speed15", "15", 1);
    addSpeedButton (speedButtons[2], "speed30", "30", 2);
    speedAttachment->sendInitialUpdate();
    addKnob (bump, params::bump, "HEAD BUMP", knobs::alu);
    bump.minLegend = "0";
    bump.maxLegend = "100";

    autoGain.button.setButtonText ("AUTO");
    autoGain.button.setClickingTogglesState (true);
    autoGain.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    autoGain.button.setComponentID ("autoGain");
    addAndMakeVisible (autoGain.button);
    autoGain.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.getState(), params::autoGain, autoGain.button);

    addKnob (mix, params::mix, "MIX", knobs::alu);
    mix.minLegend = "DRY";
    mix.maxLegend = "TAPE";
    addKnob (output, params::output, "OUTPUT dB", knobs::black);
    output.minLegend = "-12";
    output.maxLegend = "+12";

    sections = { { "RECORD", recordArea }, { "RECORD LEVEL", meterArea }, { "TAPE", tapeArea }, { "OUTPUT", outputArea } };

    setResizable (true, true);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (baseWidth, baseHeight);
}

ReelDriveEditor::~ReelDriveEditor()
{
    setLookAndFeel (nullptr);
}

void ReelDriveEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, const char* style)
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

// The three speed switches work as a radio group on the "speed" choice parameter.
void ReelDriveEditor::addSpeedButton (Button& b, const char* id, const juce::String& text, int index)
{
    b.button.setButtonText (text);
    b.button.setClickingTogglesState (false);
    b.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    b.button.setComponentID (id);
    b.button.onClick = [this, index] { speedAttachment->setValueAsCompleteGesture (static_cast<float> (index)); };
    addAndMakeVisible (b.button);

    if (speedAttachment == nullptr)
    {
        auto* param = processor.getState().getParameter (reeldrive::params::speed);
        speedAttachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float value)
        {
            const int selected = juce::roundToInt (value);
            for (size_t i = 0; i < speedButtons.size(); ++i)
                speedButtons[i].button.setToggleState (static_cast<int> (i) == selected, juce::dontSendNotification);
        });
    }
}

int ReelDriveEditor::px (float v) const
{
    return juce::roundToInt (v * static_cast<float> (getWidth()) / static_cast<float> (baseWidth));
}

juce::Rectangle<int> ReelDriveEditor::scaled (juce::Rectangle<int> b) const
{
    return { px (static_cast<float> (b.getX())), px (static_cast<float> (b.getY())),
             px (static_cast<float> (b.getWidth())), px (static_cast<float> (b.getHeight())) };
}

void ReelDriveEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell, int maxKnobWidth, int legendGap)
{
    knob.label.setBounds (cell.removeFromTop (px (14.0f)));
    cell.removeFromTop (px (static_cast<float> (legendGap)));
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
    knob.slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), px (static_cast<float> (maxKnobWidth))), cell.getHeight()));
}

void ReelDriveEditor::resized()
{
    const auto bodyOf = [this] (juce::Rectangle<int> base) { return scaled (base.withTrimmedTop (titleHeight).reduced (8, 6)); };
    const auto titleButton = [this] (juce::Rectangle<int> base, int fromRight, int buttonWidth)
    { return scaled ({ base.getRight() - fromRight - buttonWidth, base.getY() + 4, buttonWidth, titleHeight - 8 }); };

    // Record: the input knob drives the tape, bias sets its character.
    {
        auto body = bodyOf (recordArea);
        placeKnob (input, body.removeFromLeft (px (210.0f)), 160);
        placeKnob (bias, body, 128);
    }

    // Two VU meters, one per channel, as on a two-track machine.
    {
        auto body = bodyOf (meterArea);
        auto left = body.removeFromLeft (body.getWidth() / 2);
        const auto fit = [this] (juce::Rectangle<int> cell)
        { return cell.withSizeKeepingCentre (cell.getWidth() - px (24.0f), px (140.0f)).translated (0, -px (6.0f)); };
        meterLeft.setBounds (fit (left));
        meterRight.setBounds (fit (body));
    }

    // Tape: the speed switches stacked on the left, the head bump on the right.
    {
        const auto base = tapeArea.withTrimmedTop (titleHeight).reduced (8, 6);
        const int x = base.getX() + 58;
        const int gap = 10;
        const int stackHeight = 3 * speedButtonHeight + 2 * gap;
        const int y0 = base.getY() + (base.getHeight() - stackHeight) / 2 + 4;
        for (int i = 0; i < 3; ++i)
            speedButtons[static_cast<size_t> (2 - i)].button.setBounds (
                scaled ({ x, y0 + i * (speedButtonHeight + gap), speedButtonWidth, speedButtonHeight }));
        auto body = bodyOf (tapeArea);
        body.removeFromLeft (px (200.0f));
        placeKnob (bump, body, 128);
    }

    {
        auto body = bodyOf (outputArea);
        const int w = body.getWidth() / 2;
        placeKnob (mix, body.removeFromLeft (w), 128);
        placeKnob (output, body, 128);
        autoGain.button.setBounds (titleButton (outputArea, 8, 64));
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

std::vector<const ReelDriveEditor::Knob*> ReelDriveEditor::allKnobs() const
{
    return { &input, &bias, &bump, &mix, &output };
}

std::vector<const ReelDriveEditor::Button*> ReelDriveEditor::allButtons() const
{
    return { &speedButtons[0], &speedButtons[1], &speedButtons[2], &autoGain };
}

// Fallback when the rendered panel is not available.
void ReelDriveEditor::paintVectorPanel (juce::Graphics& g) const
{
    namespace c = analog::gui::colours;
    const float s = static_cast<float> (getWidth()) / baseWidth;
    juce::ColourGradient frame (c::panelTop, 0.0f, 0.0f, c::panelBottom, 0.0f, static_cast<float> (getHeight()), false);
    g.setGradientFill (frame);
    g.fillAll();

    g.setColour (theme::palette.paint);
    g.setFont (juce::FontOptions (26.0f * s, juce::Font::bold));
    g.drawText ("FLOW  REELDRIVE", scaled ({ 24, 12, 400, 40 }).toFloat(), juce::Justification::centredLeft);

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
void ReelDriveEditor::drawKnobScale (juce::Graphics& g, const Knob& knob, float s) const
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
void ReelDriveEditor::drawLegends (juce::Graphics& g, float s) const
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
    for (const auto& [m, name] : { std::pair { &meterLeft, "LEFT" }, std::pair { &meterRight, "RIGHT" } })
        g.drawText (name, juce::Rectangle<float> (static_cast<float> (m->getX()), static_cast<float> (m->getBottom()) + 6.0f * s,
                                                  static_cast<float> (m->getWidth()), 14.0f * s),
                    juce::Justification::centred);

    // Speed legend beside the switch stack.
    const auto& top = speedButtons[2].button;
    const auto& bottom = speedButtons[0].button;
    const auto stack = top.getBounds().getUnion (bottom.getBounds()).toFloat();
    g.setFont (font (10.5f));
    g.drawText ("SPEED", juce::Rectangle<float> (stack.getX() - 56.0f * s, stack.getCentreY() - 14.0f * s, 50.0f * s, 14.0f * s),
                juce::Justification::centredRight);
    g.setFont (font (9.0f));
    g.drawText ("IPS", juce::Rectangle<float> (stack.getX() - 56.0f * s, stack.getCentreY() + 1.0f * s, 50.0f * s, 12.0f * s),
                juce::Justification::centredRight);
}

// Renders the legends once per size, then lets the paint wear off where hands
// have touched the panel (paint_wear.png, rendered with the panel).
void ReelDriveEditor::rebuildLegendLayer (float physicalScale)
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

void ReelDriveEditor::paint (juce::Graphics& g)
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

juce::var ReelDriveEditor::describeLayout() const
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
    t->setProperty ("title", "REELDRIVE");
    t->setProperty ("tagline", "TAPE MACHINE   |   3 SPEEDS   |   4x OVERSAMPLED");
    t->setProperty ("logo", "reel");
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
    root->setProperty ("needleMeters", juce::Array<juce::var> { rectVar (meterLeft.getBounds()), rectVar (meterRight.getBounds()) });
    root->setProperty ("ledMeters", juce::Array<juce::var>());
    return root;
}
