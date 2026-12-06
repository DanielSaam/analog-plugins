#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = MasterStripEditor::baseWidth;
constexpr int baseHeight = MasterStripEditor::baseHeight;
constexpr int titleHeight = 26;

juce::var rectVar (juce::Rectangle<int> r) { return juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
juce::var rgbVar (const float* c) { return juce::Array<juce::var> { c[0], c[1], c[2] }; }

// Layout in base (unscaled) coordinates: a wide rack panel, signal flow left to right,
// top row then bottom row.
const juce::Rectangle<int> inputArea { 14, 70, 214, 232 };
const juce::Rectangle<int> eqArea { 236, 70, 600, 232 };
const juce::Rectangle<int> compArea { 844, 70, 642, 232 };
const juce::Rectangle<int> stereoArea { 14, 310, 300, 276 };
const juce::Rectangle<int> limiterArea { 322, 310, 520, 276 };
const juce::Rectangle<int> meterArea { 850, 310, 636, 276 };

// The panel colour. Same family as the other plugins (anodised brushed aluminium,
// raised plates, steel screws, the same knob set), its own colour.
// Blender colours are linear RGB; the print colours are sRGB.
// Black with gold (the favourite of the colour samples).
namespace theme
{
// THEME-START (variants are swapped in here for the colour samples)
const analog::gui::console::Palette palette {
    juce::Colour (0xffe9e1cf),   // paint: warm ivory silkscreen
    juce::Colour (0xffa69a80),
    juce::Colour (0xffe2b457),   // accent: gold
    juce::Colour (0xfff0dfb6),   // readout
    juce::Colour (0xff12100c), juce::Colour (0xff5a4820),
    juce::Colour (0xff1a1206), juce::Colour (0xffdccfb0)
};
constexpr float panel[] { 0.0105f, 0.0100f, 0.0098f };  // black anodised
constexpr float plate[] { 0.0042f, 0.0040f, 0.0039f };
constexpr float accent[] { 0.80f, 0.50f, 0.12f };      // print accent and lamps (linear)
constexpr float skirt[] { 0.66f, 0.42f, 0.10f };       // gold skirt of the hero knobs
// THEME-END
} // namespace theme

constexpr auto hero = "gold_master"; // black cap, gold skirt

namespace knobs
{
constexpr auto alu = "alu_dark";
constexpr auto black = "black_dark";
constexpr auto gold = "gold_dark";
constexpr auto copper = "copper_dark";
} // namespace knobs
} // namespace

MasterStripEditor::MasterStripEditor (MasterStripProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      lookAndFeel (theme::palette),
      compMeter ([this] { return processor.getMeters().compGr.load(); }, 10.0f, "GAIN REDUCTION dB"),
      limiterMeter ([this] { return processor.getMeters().limiterGr.load(); }, analog::gui::LedMeter::Mode::gainReduction, true),
      vuLeft ([this] { return processor.getMeters().vu[0].load(); }, [this] { return processor.getVuReferenceDb(); },
              [this] { return processor.getMeters().peak[0].load(); }),
      vuRight ([this] { return processor.getMeters().vu[1].load(); }, [this] { return processor.getVuReferenceDb(); },
               [this] { return processor.getMeters().peak[1].load(); }),
      readout ({ { "MOMENTARY", "LUFS", [this] { return processor.getMeters().momentary.load(); } },
                 { "SHORT-TERM", "LUFS", [this] { return processor.getMeters().shortTerm.load(); } },
                 { "INTEGRATED", "LUFS", [this] { return processor.getMeters().integrated.load(); } },
                 { "TRUE PEAK", "dBTP", [this] { return processor.getMeters().truePeakMax.load(); },
                   0.0f } },
               theme::palette.accent),
      correlationBar ([this] { return processor.getMeters().correlation.load(); }, theme::palette.accent)
{
    namespace id = masterstrip::params;
    setLookAndFeel (&lookAndFeel);
    background = analog::gui::console::ConsoleLookAndFeel::loadImage ("panel_jpg");
    paintWear = analog::gui::console::ConsoleLookAndFeel::loadImage ("paint_wear_png");

    // Input and tape
    addKnob (input, id::input, "INPUT dB", knobs::black);
    input.minLegend = "-12";
    input.maxLegend = "+12";
    addKnob (tapeDrive, id::tapeDrive, "TAPE", knobs::copper);
    tapeDrive.minLegend = "0";
    tapeDrive.maxLegend = "100";
    addToggle (tapeOn, id::tapeOn, "TAPE");

    // Program EQ
    addKnob (lowFreq, id::lowFreq, "LOW FREQ", knobs::black);
    lowFreq.stepLegends = { "20", "30", "60", "100" };
    addKnob (lowBoost, id::lowBoost, "BOOST", knobs::gold);
    lowBoost.minLegend = "0";
    lowBoost.maxLegend = "10";
    addKnob (lowAtten, id::lowAtten, "ATTEN", knobs::alu);
    lowAtten.minLegend = "0";
    lowAtten.maxLegend = "10";
    addKnob (highFreq, id::highFreq, "HIGH FREQ", knobs::black);
    highFreq.stepLegends = { "3k", "4k", "5k", "8k", "10k", "12k", "16k" };
    addKnob (highBoost, id::highBoost, "BOOST", knobs::gold);
    highBoost.minLegend = "0";
    highBoost.maxLegend = "10";
    addKnob (highAttenFreq, id::highAttenFreq, "ATTEN SEL", knobs::black);
    highAttenFreq.stepLegends = { "5k", "10k", "20k" };
    addKnob (highAtten, id::highAtten, "ATTEN", knobs::alu);
    highAtten.minLegend = "0";
    highAtten.maxLegend = "10";
    addModeButton (modeStereo, "modeStereo", "L/R", 0);
    addModeButton (modeMid, "modeMid", "MID", 1);
    addModeButton (modeSide, "modeSide", "SIDE", 2);
    modeAttachment->sendInitialUpdate();
    addToggle (eqOn, id::eqOn, "IN");

    // Glue compressor
    compMeter.setStyle (analog::gui::NeedleMeter::Style::backlit());
    addAndMakeVisible (compMeter);
    addKnob (threshold, id::compThreshold, "THRESHOLD", hero);
    threshold.minLegend = "-30";
    threshold.maxLegend = "0";
    addKnob (ratio, id::compRatio, "RATIO", knobs::black);
    ratio.stepLegends = { "1.5", "2", "4" };
    addKnob (attack, id::compAttack, "ATTACK ms", knobs::black);
    attack.stepLegends = { ".3", "1", "3", "10", "30" };
    addKnob (release, id::compRelease, "RELEASE s", knobs::black);
    release.stepLegends = { ".1", ".3", ".6", "1.2", "A" };
    addKnob (makeup, id::compMakeup, "MAKEUP", knobs::gold);
    makeup.minLegend = "0";
    makeup.maxLegend = "12";
    addKnob (scHpf, id::compScHpf, "SC HPF", knobs::black);
    scHpf.stepLegends = { "OFF", "60", "90", "150" };
    addKnob (compMix, id::compMix, "MIX", knobs::alu);
    compMix.minLegend = "DRY";
    compMix.maxLegend = "WET";
    addToggle (compOn, id::compOn, "IN");

    // Stereo
    addKnob (width, id::width, "WIDTH", knobs::alu);
    width.minLegend = "MONO";
    width.maxLegend = "200";
    addKnob (monoBass, id::monoBass, "MONO BASS Hz", knobs::black);
    monoBass.stepLegends = { "OFF", "60", "90", "120", "150", "200" };
    addToggle (stereoOn, id::stereoOn, "IN");

    // Limiter
    addKnob (limitGain, id::limitGain, "GAIN dB", hero);
    limitGain.minLegend = "0";
    limitGain.maxLegend = "+18";
    addKnob (ceiling, id::ceiling, "CEILING dBTP", knobs::gold);
    ceiling.minLegend = "-6";
    ceiling.maxLegend = "0";
    addKnob (limitRelease, id::limitRelease, "RELEASE ms", knobs::alu);
    limitRelease.minLegend = "10";
    limitRelease.maxLegend = "1k";
    limiterMeter.setStyle (analog::gui::LedMeter::Style::lensLeds (theme::palette.accent));
    addAndMakeVisible (limiterMeter);
    addToggle (clip, id::clip, "CLIP");
    addToggle (limiterOn, id::limiterOn, "IN");

    // Loudness and output meters. A click on a VU moves 0 VU between -18, -14 and -10 dBFS.
    for (auto* vu : { &vuLeft, &vuRight })
    {
        vu->peakLampDb = -1.0f;
        vu->onClick = [this]
        {
            const int n = static_cast<int> (MasterStripProcessor::vuReferences.size());
            processor.setVuReferenceIndex ((processor.getVuReferenceIndex() + 1) % n);
        };
        vu->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible (*vu);
    }
    addAndMakeVisible (readout);
    addAndMakeVisible (correlationBar);
    resetButton.button.setButtonText ("RESET");
    resetButton.button.setComponentID ("resetLoudness");
    resetButton.button.onClick = [this] { processor.resetLoudness(); };
    resetButton.button.setTooltip ("Start a new integrated loudness and true-peak measurement");
    addAndMakeVisible (resetButton.button);

    sections = { { "INPUT", inputArea }, { "PROGRAM EQ", eqArea }, { "GLUE COMPRESSOR", compArea },
                 { "STEREO", stereoArea }, { "TRUE PEAK LIMITER", limiterArea }, { "LOUDNESS", meterArea } };

    setResizable (true, true);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (baseWidth, baseHeight);
}

MasterStripEditor::~MasterStripEditor()
{
    setLookAndFeel (nullptr);
}

void MasterStripEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, const char* style)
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

void MasterStripEditor::addToggle (Button& b, const char* paramId, const juce::String& text)
{
    b.button.setButtonText (text);
    b.button.setClickingTogglesState (true);
    b.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    b.button.setComponentID (paramId);
    addAndMakeVisible (b.button);
    b.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.getState(), paramId, b.button);
}

// The three EQ mode switches work as a radio group on the "eqMode" choice parameter.
void MasterStripEditor::addModeButton (Button& b, const char* id, const juce::String& text, int index)
{
    b.button.setButtonText (text);
    b.button.setClickingTogglesState (false);
    b.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    b.button.setComponentID (id);
    b.button.onClick = [this, index] { modeAttachment->setValueAsCompleteGesture (static_cast<float> (index)); };
    addAndMakeVisible (b.button);

    if (modeAttachment == nullptr)
    {
        auto* param = processor.getState().getParameter (masterstrip::params::eqMode);
        modeAttachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float value)
        {
            const int mode = juce::roundToInt (value);
            modeStereo.button.setToggleState (mode == 0, juce::dontSendNotification);
            modeMid.button.setToggleState (mode == 1, juce::dontSendNotification);
            modeSide.button.setToggleState (mode == 2, juce::dontSendNotification);
        });
    }
}

int MasterStripEditor::px (float v) const
{
    return juce::roundToInt (v * static_cast<float> (getWidth()) / static_cast<float> (baseWidth));
}

juce::Rectangle<int> MasterStripEditor::scaled (juce::Rectangle<int> b) const
{
    return { px (static_cast<float> (b.getX())), px (static_cast<float> (b.getY())),
             px (static_cast<float> (b.getWidth())), px (static_cast<float> (b.getHeight())) };
}

void MasterStripEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell, int maxKnobWidth, int legendGap)
{
    knob.label.setBounds (cell.removeFromTop (px (14.0f)));
    cell.removeFromTop (px (static_cast<float> (legendGap)));
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
    knob.slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), px (static_cast<float> (maxKnobWidth))), cell.getHeight()));
}

void MasterStripEditor::resized()
{
    const auto bodyOf = [this] (juce::Rectangle<int> base) { return scaled (base.withTrimmedTop (titleHeight).reduced (8, 6)); };
    const auto titleButton = [this] (juce::Rectangle<int> base, int fromRight, int buttonWidth)
    { return scaled ({ base.getRight() - fromRight - buttonWidth, base.getY() + 4, buttonWidth, titleHeight - 8 }); };

    // Input: level and tape drive; the tape switch in the title bar.
    {
        auto body = bodyOf (inputArea);
        const int w = body.getWidth() / 2;
        placeKnob (input, body.removeFromLeft (w), 96);
        placeKnob (tapeDrive, body, 96);
        tapeOn.button.setBounds (titleButton (inputArea, 8, 52));
    }

    // EQ: low band, then high band; mode switches and IN in the title bar.
    {
        auto body = bodyOf (eqArea);
        const int w = body.getWidth() / 7;
        for (auto* k : { &lowFreq, &lowBoost, &lowAtten, &highFreq, &highBoost, &highAttenFreq })
            placeKnob (*k, body.removeFromLeft (w), 76);
        placeKnob (highAtten, body, 76);
        eqOn.button.setBounds (titleButton (eqArea, 8, 40));
        modeSide.button.setBounds (titleButton (eqArea, 8 + 40 + 14, 52));
        modeMid.button.setBounds (titleButton (eqArea, 8 + 40 + 14 + 52 + 6, 52));
        modeStereo.button.setBounds (titleButton (eqArea, 8 + 40 + 14 + 2 * (52 + 6), 52));
    }

    // Glue compressor: GR meter, threshold, and the small controls in two rows.
    {
        auto body = bodyOf (compArea);
        auto meterCell = body.removeFromLeft (px (190.0f));
        compMeter.setBounds (meterCell.withSizeKeepingCentre (meterCell.getWidth() - px (24.0f), px (112.0f)).translated (0, -px (6.0f)));
        placeKnob (threshold, body.removeFromLeft (px (128.0f)), 124);
        // The small knobs leave room above them for the top tick and step legends,
        // so the scale never runs into the knob's name.
        auto top = body.removeFromTop (body.getHeight() / 2);
        body.removeFromTop (px (4.0f));
        const int w = body.getWidth() / 3;
        constexpr int gap = 12;
        placeKnob (ratio, top.removeFromLeft (w), 74, gap);
        placeKnob (attack, top.removeFromLeft (w), 74, gap);
        placeKnob (release, top, 74, gap);
        placeKnob (makeup, body.removeFromLeft (w), 74, gap);
        placeKnob (scHpf, body.removeFromLeft (w), 74, gap);
        placeKnob (compMix, body, 74, gap);
        compOn.button.setBounds (titleButton (compArea, 8, 40));
    }

    // Stereo
    {
        auto body = bodyOf (stereoArea);
        const int w = body.getWidth() / 2;
        placeKnob (width, body.removeFromLeft (w), 120);
        placeKnob (monoBass, body, 120);
        stereoOn.button.setBounds (titleButton (stereoArea, 8, 40));
    }

    // Limiter: gain into it, ceiling, release; GR LEDs on the right.
    {
        auto body = bodyOf (limiterArea);
        auto ledCell = body.removeFromRight (px (40.0f));
        limiterMeter.setBounds (ledCell.withSizeKeepingCentre (px (16.0f), body.getHeight() - px (44.0f)).translated (0, -px (6.0f)));
        placeKnob (limitGain, body.removeFromLeft (px (176.0f)), 150);
        const int w = body.getWidth() / 2;
        placeKnob (ceiling, body.removeFromLeft (w), 116);
        placeKnob (limitRelease, body, 116);
        limiterOn.button.setBounds (titleButton (limiterArea, 8, 40));
        clip.button.setBounds (titleButton (limiterArea, 8 + 40 + 14, 52));
    }

    // Loudness: two VUs, the LUFS / true-peak window, the correlation bar.
    {
        auto body = bodyOf (meterArea);
        auto vus = body.removeFromTop (px (124.0f));
        const int vuWidth = px (212.0f), gap = px (40.0f);
        const int x0 = vus.getCentreX() - vuWidth - gap / 2;
        vuLeft.setBounds (x0, vus.getY() + px (8.0f), vuWidth, px (110.0f));
        vuRight.setBounds (x0 + vuWidth + gap, vus.getY() + px (8.0f), vuWidth, px (110.0f));
        body.removeFromTop (px (16.0f));
        readout.setBounds (body.removeFromTop (px (50.0f)).reduced (px (10.0f), 0));
        body.removeFromTop (px (12.0f));
        correlationBar.setBounds (body.removeFromTop (px (14.0f)).withTrimmedLeft (px (100.0f)).withTrimmedRight (px (40.0f)));
        resetButton.button.setBounds (titleButton (meterArea, 8, 52));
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

std::vector<const MasterStripEditor::Knob*> MasterStripEditor::allKnobs() const
{
    return { &input, &tapeDrive, &lowFreq, &lowBoost, &lowAtten, &highFreq, &highBoost, &highAttenFreq, &highAtten,
             &threshold, &ratio, &attack, &release, &makeup, &scHpf, &compMix, &width, &monoBass,
             &limitGain, &ceiling, &limitRelease };
}

std::vector<const MasterStripEditor::Button*> MasterStripEditor::allButtons() const
{
    return { &tapeOn, &modeStereo, &modeMid, &modeSide, &eqOn, &compOn, &stereoOn, &clip, &limiterOn, &resetButton };
}

// Fallback when the rendered panel is not available.
void MasterStripEditor::paintVectorPanel (juce::Graphics& g) const
{
    namespace c = analog::gui::colours;
    const float s = static_cast<float> (getWidth()) / baseWidth;
    juce::ColourGradient frame (c::panelTop, 0.0f, 0.0f, c::panelBottom, 0.0f, static_cast<float> (getHeight()), false);
    g.setGradientFill (frame);
    g.fillAll();

    g.setColour (theme::palette.paint);
    g.setFont (juce::FontOptions (26.0f * s, juce::Font::bold));
    g.drawText ("FLOW  MASTER STRIP", scaled ({ 24, 12, 500, 40 }).toFloat(), juce::Justification::centredLeft);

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
void MasterStripEditor::drawKnobScale (juce::Graphics& g, const Knob& knob, float s) const
{
    using Geometry = analog::gui::console::KnobGeometry;
    auto& slider = knob.slider;
    const auto layout = const_cast<analog::gui::console::ConsoleLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (slider));
    const auto k = Geometry::of (layout.sliderBounds.toFloat() + slider.getPosition().toFloat());

    const bool stepped = ! knob.stepLegends.isEmpty();
    const int numTicks = stepped ? knob.stepLegends.size() : 11;
    const auto& palette = lookAndFeel.getPalette();
    const bool small = k.radius < 24.0f * s;

    g.setFont (juce::FontOptions ((small ? 8.5f : 9.5f) * s, juce::Font::bold));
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
            const auto at = k.centre.getPointOnCircumference (outer + (small ? 9.0f : 11.0f) * s, a);
            g.drawText (legend, juce::Rectangle<float> (34.0f * s, 12.0f * s).withCentre (at), juce::Justification::centred);
        }
    }
}

// Everything printed on the panel: section titles and rules, knob legends and scales.
void MasterStripEditor::drawLegends (juce::Graphics& g, float s) const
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

    // The EQ's two bands, divided by a thin rule.
    {
        const auto lowEnd = static_cast<float> (lowAtten.slider.getRight());
        const auto highStart = static_cast<float> (highFreq.slider.getX());
        const float x = 0.5f * (lowEnd + highStart);
        const auto eq = scaled (eqArea).toFloat();
        g.setColour (palette.paintDim.withAlpha (0.5f));
        g.fillRect (juce::Rectangle<float> (x - 0.6f * s, eq.getY() + 40.0f * s, 1.2f * s, eq.getHeight() - 52.0f * s));
    }

    for (const auto* knob : allKnobs())
    {
        drawKnobScale (g, *knob, s);
        g.setColour (palette.paint);
        g.setFont (font (10.5f));
        g.drawText (knob->label.getText(), knob->label.getBounds().toFloat(), juce::Justification::centred);
    }

    // Meter captions.
    g.setColour (palette.paint);
    g.setFont (font (9.5f));
    const auto below = [s] (const juce::Component& c, float gap)
    { return juce::Rectangle<float> (static_cast<float> (c.getX()), static_cast<float> (c.getBottom()) + gap * s, static_cast<float> (c.getWidth()), 12.0f * s); };
    g.drawText ("LEFT", below (vuLeft, 9.0f), juce::Justification::centred);
    g.drawText ("RIGHT", below (vuRight, 9.0f), juce::Justification::centred);
    g.drawText ("GR", below (limiterMeter, 7.0f).expanded (10.0f * s, 0.0f), juce::Justification::centred);

    const auto bar = correlationBar.getBounds().toFloat();
    const auto legendRow = juce::Rectangle<float> (bar.getX(), bar.getBottom() + 6.0f * s, bar.getWidth(), 12.0f * s);
    g.drawText ("-1", legendRow.withWidth (24.0f * s).translated (-4.0f * s, 0.0f), juce::Justification::centredLeft);
    g.drawText ("0", legendRow, juce::Justification::centred);
    g.drawText ("+1", legendRow.withTrimmedLeft (legendRow.getWidth() - 24.0f * s).translated (4.0f * s, 0.0f), juce::Justification::centredRight);
    g.drawText ("CORRELATION", juce::Rectangle<float> (bar.getX() - 92.0f * s, bar.getY() - 1.0f * s, 84.0f * s, bar.getHeight() + 2.0f * s),
                juce::Justification::centredRight);
}

// Renders the legends once per size, then lets the paint wear off where hands
// have touched the panel (paint_wear.png, rendered with the panel).
void MasterStripEditor::rebuildLegendLayer (float physicalScale)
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

void MasterStripEditor::paint (juce::Graphics& g)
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

juce::var MasterStripEditor::describeLayout() const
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
    heroStyle->setProperty ("cap", "black");
    heroStyle->setProperty ("pointer", "white");
    auto* styles = new juce::DynamicObject();
    styles->setProperty (hero, heroStyle);
    t->setProperty ("knobStyles", styles);
    t->setProperty ("brand", "flow");
    t->setProperty ("title", "MASTER STRIP");
    t->setProperty ("tagline", "TAPE   |   PROGRAM EQ   |   GLUE   |   STEREO   |   TRUE PEAK LIMITER   |   LOUDNESS");
    t->setProperty ("logo", "ceiling");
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
    root->setProperty ("needleMeters", juce::Array<juce::var> { rectVar (compMeter.getBounds()), rectVar (vuLeft.getBounds()),
                                                                rectVar (vuRight.getBounds()) });
    root->setProperty ("ledMeters", juce::Array<juce::var> { rectVar (limiterMeter.getBounds()), rectVar (readout.getBounds()),
                                                             rectVar (correlationBar.getBounds()) });
    return root;
}
