#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = TwinTrackEditor::baseWidth;
constexpr int baseHeight = TwinTrackEditor::baseHeight;
constexpr int titleHeight = 26;

juce::var rectVar (juce::Rectangle<int> r) { return juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
juce::var rgbVar (const float* c) { return juce::Array<juce::var> { c[0], c[1], c[2] }; }

// Layout in base (unscaled) coordinates.
const juce::Rectangle<int> doublesArea { 14, 70, 560, 214 };
const juce::Rectangle<int> meterArea { 582, 70, 584, 214 };
const juce::Rectangle<int> characterArea { 14, 292, 560, 174 };
const juce::Rectangle<int> outputArea { 582, 292, 584, 174 };
const juce::Rectangle<int> presetArea { 520, 17, 280, 30 };

constexpr int voicesButtonWidth = 64, voicesButtonHeight = 26;

// The panel colour. Same family as the other Flow Suite plugins (anodised brushed
// aluminium, raised plates, steel screws, the same knob set), its own colour.
// Blender colours are linear RGB; the print colours are sRGB.
// Petrol with rose gold: deep blue-green anodising, warm pink-gold print and hero knob.
namespace theme
{
// THEME-START (variants are swapped in here for the colour samples)
const analog::gui::console::Palette palette {
    juce::Colour (0xffe4ecea),   // paint: cool ivory silkscreen
    juce::Colour (0xff94aaa8),
    juce::Colour (0xffeaa68e),   // accent: rose gold
    juce::Colour (0xfff0e6e0),   // readout
    juce::Colour (0xff05181b), juce::Colour (0xff1d555a),
    juce::Colour (0xff1c0c08), juce::Colour (0xffd8e2e0)
};
constexpr float panel[] { 0.004f, 0.036f, 0.042f };   // petrol anodised
constexpr float plate[] { 0.0015f, 0.012f, 0.015f };
constexpr float accent[] { 0.80f, 0.38f, 0.27f };     // print accent and lamps (linear)
constexpr float skirt[] { 0.62f, 0.30f, 0.22f };      // rose gold skirt of the hero knob
// THEME-END
} // namespace theme

constexpr auto hero = "rose_twin"; // spun aluminium cap, rose gold skirt

namespace knobs
{
constexpr auto alu = "alu_dark";
constexpr auto black = "black_dark";
} // namespace knobs

constexpr juce::uint32 scribbleInk = 0xff0e2a2e; // marker pen on the preset tape
} // namespace

//==============================================================================
void TwinTrackLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox&)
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
    juce::Random rng (11);
    for (int i = 0; i < width / 2; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.02f + 0.03f * rng.nextFloat()));
        g.drawVerticalLine (juce::roundToInt (r.getX() + rng.nextFloat() * r.getWidth()), r.getY(), r.getBottom());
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
    g.setColour (juce::Colour (scribbleInk).withAlpha (0.75f));
    g.fillPath (arrow);
}

void TwinTrackLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    ConsoleLookAndFeel::positionComboBoxText (box, label);
    label.setBounds (12, 1, box.getWidth() - 34, box.getHeight() - 2);
    label.setColour (juce::Label::textColourId, juce::Colour (scribbleInk));
    label.setFont (juce::FontOptions (static_cast<float> (box.getHeight()) * 0.52f, juce::Font::bold | juce::Font::italic));
}

//==============================================================================
TwinTrackEditor::TwinTrackEditor (TwinTrackProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      lookAndFeel (theme::palette),
      doublesMeter ([this] { return processor.getDoublesVu(); }, [] { return TwinTrackProcessor::vuReferenceDb; },
                    [this] { return processor.getDoublesPeak(); }),
      phaseMeter ([this] { return processor.getCorrelation(); })
{
    using namespace twintrack;
    setLookAndFeel (&lookAndFeel);
    background = analog::gui::console::ConsoleLookAndFeel::loadImage ("panel_jpg");
    paintWear = analog::gui::console::ConsoleLookAndFeel::loadImage ("paint_wear_png");

    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);
    presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { processor.loadPreset (presetBox.getSelectedId() - 1); };
    presetBox.setComponentID ("preset");
    addAndMakeVisible (presetBox);

    addVoicesButton (voicesButtons[0], "voices2", "2", 0);
    addVoicesButton (voicesButtons[1], "voices4", "4", 1);
    voicesAttachment->sendInitialUpdate();

    addKnob (detune, params::detune, "DETUNE cents", hero);
    detune.minLegend = "0";
    detune.maxLegend = "50";
    addKnob (time, params::time, "TIME ms", knobs::alu);
    time.minLegend = "12";
    time.maxLegend = "60";

    doublesMeter.peakLampDb = -3.0f;
    addAndMakeVisible (doublesMeter);
    addAndMakeVisible (phaseMeter);

    addKnob (drift, params::drift, "DRIFT", knobs::alu);
    drift.minLegend = "TIGHT";
    drift.maxLegend = "LOOSE";
    addKnob (lowCut, params::lowCut, "LOW CUT", knobs::black);
    lowCut.minLegend = "20";
    lowCut.maxLegend = "500";
    addKnob (highCut, params::highCut, "HIGH CUT", knobs::black);
    highCut.minLegend = "2k";
    highCut.maxLegend = "20k";

    addKnob (width, params::width, "WIDTH", knobs::alu);
    width.minLegend = "MONO";
    width.maxLegend = "WIDE";
    addKnob (mix, params::mix, "MIX", knobs::alu);
    mix.minLegend = "DRY";
    mix.maxLegend = "DBL";
    addKnob (output, params::output, "OUTPUT dB", knobs::black);
    output.minLegend = "-12";
    output.maxLegend = "+12";

    monoCheck.button.setButtonText ("MONO");
    monoCheck.button.setClickingTogglesState (true);
    monoCheck.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    monoCheck.button.setComponentID ("monoCheck");
    addAndMakeVisible (monoCheck.button);
    monoCheck.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.getState(), params::monoCheck, monoCheck.button);

    sections = { { "DOUBLES", doublesArea }, { "STEREO IMAGE", meterArea }, { "CHARACTER", characterArea }, { "OUTPUT", outputArea } };

    setResizable (true, true);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (baseWidth, baseHeight);

    startTimerHz (10);
}

TwinTrackEditor::~TwinTrackEditor()
{
    setLookAndFeel (nullptr);
}

void TwinTrackEditor::timerCallback()
{
    // Follow program changes made by the host.
    const int id = processor.getCurrentProgram() + 1;
    if (presetBox.getSelectedId() != id)
        presetBox.setSelectedId (id, juce::dontSendNotification);
}

void TwinTrackEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, const char* style)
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

// The two voice switches work as a radio group on the "voices" choice parameter.
void TwinTrackEditor::addVoicesButton (Button& b, const char* id, const juce::String& text, int index)
{
    b.button.setButtonText (text);
    b.button.setClickingTogglesState (false);
    b.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    b.button.setComponentID (id);
    b.button.onClick = [this, index] { voicesAttachment->setValueAsCompleteGesture (static_cast<float> (index)); };
    addAndMakeVisible (b.button);

    if (voicesAttachment == nullptr)
    {
        auto* param = processor.getState().getParameter (twintrack::params::voices);
        voicesAttachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float value)
        {
            const int selected = juce::roundToInt (value);
            for (size_t i = 0; i < voicesButtons.size(); ++i)
                voicesButtons[i].button.setToggleState (static_cast<int> (i) == selected, juce::dontSendNotification);
        });
    }
}

int TwinTrackEditor::px (float v) const
{
    return juce::roundToInt (v * static_cast<float> (getWidth()) / static_cast<float> (baseWidth));
}

juce::Rectangle<int> TwinTrackEditor::scaled (juce::Rectangle<int> b) const
{
    return { px (static_cast<float> (b.getX())), px (static_cast<float> (b.getY())),
             px (static_cast<float> (b.getWidth())), px (static_cast<float> (b.getHeight())) };
}

void TwinTrackEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell, int maxKnobWidth)
{
    knob.label.setBounds (cell.removeFromTop (px (14.0f)));
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
    knob.slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), px (static_cast<float> (maxKnobWidth))), cell.getHeight()));
}

void TwinTrackEditor::resized()
{
    const auto bodyOf = [this] (juce::Rectangle<int> base) { return scaled (base.withTrimmedTop (titleHeight).reduced (8, 6)); };
    const auto titleButton = [this] (juce::Rectangle<int> base, int fromRight, int buttonWidth)
    { return scaled ({ base.getRight() - fromRight - buttonWidth, base.getY() + 4, buttonWidth, titleHeight - 8 }); };

    presetBox.setBounds (scaled (presetArea));

    // Doubles: the voice switches stacked on the left, then detune (the hero) and time.
    {
        const auto base = doublesArea.withTrimmedTop (titleHeight).reduced (8, 6);
        const int x = base.getX() + 64;
        const int gap = 14;
        const int stackHeight = 2 * voicesButtonHeight + gap;
        const int y0 = base.getY() + (base.getHeight() - stackHeight) / 2 + 4;
        for (int i = 0; i < 2; ++i)
            voicesButtons[static_cast<size_t> (1 - i)].button.setBounds (
                scaled ({ x, y0 + i * (voicesButtonHeight + gap), voicesButtonWidth, voicesButtonHeight }));
        auto body = bodyOf (doublesArea);
        body.removeFromLeft (px (150.0f));
        placeKnob (detune, body.removeFromLeft (px (220.0f)), 160);
        placeKnob (time, body, 128);
    }

    // The doubles' level and the phase of the whole output, side by side.
    {
        auto body = bodyOf (meterArea);
        auto left = body.removeFromLeft (body.getWidth() / 2);
        const auto fit = [this] (juce::Rectangle<int> cell)
        { return cell.withSizeKeepingCentre (cell.getWidth() - px (24.0f), px (140.0f)).translated (0, -px (6.0f)); };
        doublesMeter.setBounds (fit (left));
        phaseMeter.setBounds (fit (body));
    }

    {
        auto body = bodyOf (characterArea);
        const int w = body.getWidth() / 3;
        placeKnob (drift, body.removeFromLeft (w), 128);
        placeKnob (lowCut, body.removeFromLeft (w), 128);
        placeKnob (highCut, body, 128);
    }

    {
        auto body = bodyOf (outputArea);
        const int w = body.getWidth() / 3;
        placeKnob (width, body.removeFromLeft (w), 128);
        placeKnob (mix, body.removeFromLeft (w), 128);
        placeKnob (output, body, 128);
        monoCheck.button.setBounds (titleButton (outputArea, 8, 64));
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

std::vector<const TwinTrackEditor::Knob*> TwinTrackEditor::allKnobs() const
{
    return { &detune, &time, &drift, &lowCut, &highCut, &width, &mix, &output };
}

std::vector<const TwinTrackEditor::Button*> TwinTrackEditor::allButtons() const
{
    return { &voicesButtons[0], &voicesButtons[1], &monoCheck };
}

// Fallback when the rendered panel is not available.
void TwinTrackEditor::paintVectorPanel (juce::Graphics& g) const
{
    namespace c = analog::gui::colours;
    const float s = static_cast<float> (getWidth()) / baseWidth;
    juce::ColourGradient frame (c::panelTop, 0.0f, 0.0f, c::panelBottom, 0.0f, static_cast<float> (getHeight()), false);
    g.setGradientFill (frame);
    g.fillAll();

    g.setColour (theme::palette.paint);
    g.setFont (juce::FontOptions (26.0f * s, juce::Font::bold));
    g.drawText ("FLOW  TWINTRACK", scaled ({ 24, 12, 400, 40 }).toFloat(), juce::Justification::centredLeft);

    for (const auto& section : sections)
    {
        const auto area = scaled (section.bounds).toFloat();
        g.setColour (c::sectionFill);
        g.fillRoundedRectangle (area, 5.0f * s);
        g.setColour (c::sectionEdge);
        g.drawRoundedRectangle (area, 5.0f * s, 1.2f * s);
    }
}

// Painted scale around a knob: eleven ticks and the ends printed.
void TwinTrackEditor::drawKnobScale (juce::Graphics& g, const Knob& knob, float s) const
{
    using Geometry = analog::gui::console::KnobGeometry;
    auto& slider = knob.slider;
    const auto layout = const_cast<TwinTrackLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (slider));
    const auto k = Geometry::of (layout.sliderBounds.toFloat() + slider.getPosition().toFloat());

    const int numTicks = 11;
    const auto& palette = lookAndFeel.getPalette();

    g.setFont (juce::FontOptions (9.5f * s, juce::Font::bold));
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const float a = Geometry::startAngle + t * (Geometry::endAngle - Geometry::startAngle);
        const bool major = i % 2 == 0;
        const float inner = k.radius + k.outer * 0.10f;
        const float outer = inner + k.outer * (major ? 0.14f : 0.08f);
        g.setColour (palette.paint);
        g.drawLine (juce::Line<float> (k.centre.getPointOnCircumference (inner, a), k.centre.getPointOnCircumference (outer, a)),
                    (major ? 2.0f : 1.4f) * juce::jlimit (0.7f, 1.6f, s));

        const juce::String legend = i == 0 ? knob.minLegend : i == numTicks - 1 ? knob.maxLegend : juce::String();
        if (legend.isNotEmpty())
        {
            const auto at = k.centre.getPointOnCircumference (outer + 11.0f * s, a);
            g.drawText (legend, juce::Rectangle<float> (40.0f * s, 12.0f * s).withCentre (at), juce::Justification::centred);
        }
    }
}

// Everything printed on the panel: section titles and rules, knob legends and scales.
void TwinTrackEditor::drawLegends (juce::Graphics& g, float s) const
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
    for (const auto& [m, name] : { std::pair<const juce::Component*, const char*> { &doublesMeter, "DOUBLES LEVEL" },
                                   std::pair<const juce::Component*, const char*> { &phaseMeter, "OUTPUT PHASE" } })
        g.drawText (name, juce::Rectangle<float> (static_cast<float> (m->getX()), static_cast<float> (m->getBottom()) + 6.0f * s,
                                                  static_cast<float> (m->getWidth()), 14.0f * s),
                    juce::Justification::centred);

    // Voices legend beside the switch stack.
    const auto stack = voicesButtons[1].button.getBounds().getUnion (voicesButtons[0].button.getBounds()).toFloat();
    g.setFont (font (10.5f));
    g.drawText ("VOICES", juce::Rectangle<float> (stack.getX() - 62.0f * s, stack.getCentreY() - 7.0f * s, 56.0f * s, 14.0f * s),
                juce::Justification::centredRight);

    g.setFont (font (9.0f));
    g.drawText ("PRESET", juce::Rectangle<float> (presetBox.getX() - 58.0f * s, static_cast<float> (presetBox.getY()),
                                                  52.0f * s, static_cast<float> (presetBox.getHeight())),
                juce::Justification::centredRight);
}

// Renders the legends once per size, then lets the paint wear off where hands
// have touched the panel (paint_wear.png, rendered with the panel).
void TwinTrackEditor::rebuildLegendLayer (float physicalScale)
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

void TwinTrackEditor::paint (juce::Graphics& g)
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

juce::var TwinTrackEditor::describeLayout() const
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
    t->setProperty ("title", "TWINTRACK");
    t->setProperty ("tagline", "VOCAL DOUBLER   |   2 OR 4 VOICES");
    t->setProperty ("logo", "twin");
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
        const auto layout = const_cast<TwinTrackLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (knob->slider));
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
    root->setProperty ("needleMeters", juce::Array<juce::var> { rectVar (doublesMeter.getBounds()), rectVar (phaseMeter.getBounds()) });
    root->setProperty ("ledMeters", juce::Array<juce::var>());
    return root;
}
