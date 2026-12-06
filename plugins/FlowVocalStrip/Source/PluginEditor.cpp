#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = FlowVocalStripEditor::baseWidth;
constexpr int baseHeight = FlowVocalStripEditor::baseHeight;
namespace c = analog::gui::colours;
namespace fc = flow::gui::colours;
namespace knobs = flow::gui::knobs;

juce::var rectVar (juce::Rectangle<int> r) { return juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }

// Layout in base (unscaled) coordinates.
const juce::Rectangle<int> preampArea { 14, 70, 484, 168 };
const juce::Rectangle<int> eqArea { 14, 246, 484, 400 };
const juce::Rectangle<int> fetArea { 506, 70, 238, 380 };
const juce::Rectangle<int> optoArea { 752, 70, 210, 380 };
const juce::Rectangle<int> deEssArea { 506, 458, 206, 188 };
const juce::Rectangle<int> gateArea { 720, 458, 242, 188 };
const juce::Rectangle<int> parallelArea { 970, 70, 120, 196 };
const juce::Rectangle<int> clipArea { 970, 274, 120, 372 };
const juce::Rectangle<int> outputArea { 1098, 70, 206, 576 };
constexpr int titleHeight = 26;
} // namespace

FlowVocalStripEditor::FlowVocalStripEditor (FlowVocalStripProcessor& proc)
    : AudioProcessorEditor (&proc),
      processor (proc),
      gateMeter ([this] { return processor.getMeters().gateGr.load(); }, analog::gui::LedMeter::Mode::gainReduction, true),
      fetMeter ([this] { return processor.getMeters().fetGr.load(); }, 20.0f, "FET GR dB"),
      optoMeter ([this] { return processor.getMeters().optoGr.load(); }, 20.0f, "OPTO GR dB"),
      deMeter ([this] { return processor.getMeters().deEssGr.load(); }, analog::gui::LedMeter::Mode::gainReduction, true),
      clipMeter ([this] { return processor.getMeters().clipGr.load(); }, analog::gui::LedMeter::Mode::gainReduction, false),
      inMeter ([this] { return processor.getMeters().inputPeak.load(); }, analog::gui::LedMeter::Mode::level, true),
      outMeter ([this] { return processor.getMeters().outputPeak.load(); }, analog::gui::LedMeter::Mode::level, true),
      vuMeter ([this] { return processor.getMeters().outputVu.load(); }, [this] { return processor.getVuReferenceDb(); },
               [this] { return processor.getMeters().outputPeak.load(); })
{
    using namespace flow::params;
    setLookAndFeel (&lookAndFeel);
    background = flow::gui::FlowLookAndFeel::loadImage ("panel_jpg");
    paintWear = flow::gui::FlowLookAndFeel::loadImage ("paint_wear_png");

    fetMeter.setStyle (analog::gui::NeedleMeter::Style::backlit());
    optoMeter.setStyle (analog::gui::NeedleMeter::Style::backlit());
    deMeter.setStyle (analog::gui::LedMeter::Style::lensLeds (fc::ice));
    gateMeter.setStyle (analog::gui::LedMeter::Style::lensLeds (fc::ice));
    clipMeter.setStyle (analog::gui::LedMeter::Style::lensLeds (c::lampRed));
    inMeter.setStyle (analog::gui::LedMeter::Style::lensLeds (fc::ice));
    outMeter.setStyle (analog::gui::LedMeter::Style::lensLeds (fc::ice));

    // Scribble strip with the presets.
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);
    presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { processor.loadPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    // Preamp
    addKnob (preGain, flow::params::preGain, "GAIN", c::capRed, knobs::hero);
    addKnob (preDrive, flow::params::preDrive, "DRIVE", c::capCream, knobs::ice);
    addKnob (preCharacter, flow::params::preCharacter, "CHARACTER", c::capBlack, knobs::black);
    addKnob (preHpf, flow::params::preHpf, "HPF", c::capGrey, knobs::alu);
    addButton (preOn, flow::params::preOn, "IN", c::lampGreen);
    addButton (prePhase, flow::params::prePhase, juce::String::fromUTF8 ("\xc3\x98"), c::lampRed);

    // Gate
    addKnob (gateThreshold, flow::params::gateThreshold, "THRESH", c::capYellow, knobs::gold);
    addKnob (gateRange, flow::params::gateRange, "RANGE", c::capBlack, knobs::black);
    addKnob (gateRelease, flow::params::gateRelease, "RELEASE", c::capBlue, knobs::ice);
    addButton (gateOn, flow::params::gateOn, "IN", c::lampGreen);
    addButton (gateExpander, flow::params::gateExpander, "EXP", c::lampYellow);
    addAndMakeVisible (gateMeter);

    // EQ: console colour coding per band.
    addKnob (hfGain, flow::params::hfGain, "GAIN", c::capRed, knobs::red);
    addKnob (hfFreq, flow::params::hfFreq, "FREQ", c::capGrey, knobs::alu);
    addKnob (hmfGain, flow::params::hmfGain, "GAIN", c::capGreen, knobs::green);
    addKnob (hmfFreq, flow::params::hmfFreq, "FREQ", c::capGrey, knobs::alu);
    addKnob (hmfQ, flow::params::hmfQ, "Q", c::capBlack, knobs::black);
    addKnob (lmfGain, flow::params::lmfGain, "GAIN", c::capBlue, knobs::ice);
    addKnob (lmfFreq, flow::params::lmfFreq, "FREQ", c::capGrey, knobs::alu);
    addKnob (lmfQ, flow::params::lmfQ, "Q", c::capBlack, knobs::black);
    addKnob (lfGain, flow::params::lfGain, "GAIN", c::capBrown, knobs::copper);
    addKnob (lfFreq, flow::params::lfFreq, "FREQ", c::capGrey, knobs::alu);
    addButton (eqOn, flow::params::eqOn, "IN", c::lampGreen);
    addButton (eqPost, flow::params::eqPost, "POST", c::lampYellow);

    const std::pair<juce::Label*, std::pair<const char*, juce::Colour>> bandNames[] {
        { &hfName, { "HF", c::capRed } }, { &hmfName, { "HMF", c::capGreen } },
        { &lmfName, { "LMF", c::capBlue } }, { &lfName, { "LF", c::capBrown.brighter (0.4f) } }
    };
    for (const auto& [label, info] : bandNames)
    {
        label->setText (info.first, juce::dontSendNotification);
        label->setColour (juce::Label::textColourId, info.second.brighter (0.3f));
        label->setJustificationType (juce::Justification::centred);
    }

    // FET
    addKnob (fetInput, flow::params::fetInput, "INPUT", c::capGrey, knobs::hero);
    addKnob (fetOutput, flow::params::fetOutput, "OUTPUT", c::capGrey, knobs::alu);
    addKnob (fetRatio, flow::params::fetRatio, "RATIO", c::capBlack, knobs::black);
    addKnob (fetAttack, flow::params::fetAttack, "ATTACK", c::capBlue, knobs::ice);
    addKnob (fetRelease, flow::params::fetRelease, "RELEASE", c::capBlue, knobs::ice);
    addButton (fetOn, flow::params::fetOn, "IN", c::lampGreen);
    addAndMakeVisible (fetMeter);

    // Opto
    addKnob (optoPeak, flow::params::optoPeak, "PEAK REDUCTION", c::capBlack, knobs::hero);
    addKnob (optoGain, flow::params::optoGain, "GAIN", c::capBlack, knobs::alu);
    addButton (optoOn, flow::params::optoOn, "IN", c::lampGreen);
    addAndMakeVisible (optoMeter);

    // De-esser
    addKnob (deFreq, flow::params::deFreq, "FREQ", c::capGrey, knobs::alu);
    addKnob (deThreshold, flow::params::deThreshold, "THRESHOLD", c::capYellow, knobs::gold);
    addButton (deOn, flow::params::deOn, "IN", c::lampGreen);
    addButton (deListen, flow::params::deListen, "LISTEN", c::lampYellow);
    addAndMakeVisible (deMeter);

    // Parallel mix of the dynamics, and the clipper after the fader.
    addKnob (dynMix, flow::params::dynMix, "DYN MIX", c::capGrey, knobs::hero);
    addKnob (clipCeiling, flow::params::clipCeiling, "CEILING", c::capRed, knobs::red);
    addKnob (clipSoft, flow::params::clipSoft, "SOFTNESS", c::capBlack, knobs::black);
    addButton (clipOn, flow::params::clipOn, "IN", c::lampGreen);
    addAndMakeVisible (clipMeter);

    // Output fader
    fader.setColour (juce::Slider::textBoxTextColourId, c::text);
    fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    addAndMakeVisible (fader);
    faderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.getState(), outGain, fader);
    fader.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);

    // VU on the output; a click on the face moves 0 VU between -18, -14 and -10 dBFS.
    vuMeter.onClick = [this]
    {
        const int n = static_cast<int> (FlowVocalStripProcessor::vuReferences.size());
        processor.setVuReferenceIndex ((processor.getVuReferenceIndex() + 1) % n);
    };
    vuMeter.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible (vuMeter);

    sections = { { "PREAMP", preampArea }, { "EQUALISER", eqArea }, { "FET COMPRESSOR", fetArea },
                 { "OPTO LEVELER", optoArea }, { "DE-ESSER", deEssArea }, { "GATE", gateArea },
                 { "PARALLEL", parallelArea }, { "CLIPPER", clipArea }, { "OUTPUT", outputArea } };

    setResizable (true, true);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (baseWidth, baseHeight);

    startTimerHz (10);
}

FlowVocalStripEditor::~FlowVocalStripEditor()
{
    setLookAndFeel (nullptr);
}

void FlowVocalStripEditor::timerCallback()
{
    // Follow program changes made by the host.
    const int id = processor.getCurrentProgram() + 1;
    if (presetBox.getSelectedId() != id)
        presetBox.setSelectedId (id, juce::dontSendNotification);

    // The EQ routing legend follows the POST switch.
    if (eqPost.button.getToggleState() != legendLayerEqPost)
        repaint();
}

void FlowVocalStripEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, juce::Colour cap, const char* style)
{
    knob.slider.setColour (juce::Slider::rotarySliderFillColourId, cap);
    knob.slider.getProperties().set ("knobStyle", style);
    knob.slider.setComponentID (paramId);
    knob.slider.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    addAndMakeVisible (knob.slider);

    knob.label.setText (label, juce::dontSendNotification);
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setColour (juce::Label::textColourId, c::silkscreen.withAlpha (0.85f));
    // Not a child: the legend is printed on the panel (see drawLegends), the label only holds text and bounds.
    // Visible means "print it" (a component is created invisible, which used to hide every legend).
    knob.label.setVisible (true);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.getState(), paramId, knob.slider);

    // Double-click returns to the default, as on most console plugins.
    if (auto* param = processor.getState().getParameter (paramId))
        knob.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

void FlowVocalStripEditor::addButton (Button& b, const char* paramId, const juce::String& text, juce::Colour lamp)
{
    b.button.setButtonText (text);
    b.button.setClickingTogglesState (true);
    b.button.setColour (juce::TextButton::buttonOnColourId, lamp);
    b.button.setComponentID (paramId);
    addAndMakeVisible (b.button);
    b.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.getState(), paramId, b.button);
}

int FlowVocalStripEditor::px (float v) const
{
    return juce::roundToInt (v * static_cast<float> (getWidth()) / static_cast<float> (baseWidth));
}

juce::Rectangle<int> FlowVocalStripEditor::scaled (int x, int y, int w, int h) const
{
    return { px (static_cast<float> (x)), px (static_cast<float> (y)), px (static_cast<float> (w)), px (static_cast<float> (h)) };
}

void FlowVocalStripEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell)
{
    const float s = static_cast<float> (getWidth()) / baseWidth;
    knob.label.setFont (juce::FontOptions (10.5f * s, juce::Font::bold));
    knob.label.setBounds (cell.removeFromTop (px (14.0f)));
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
    knob.slider.setBounds (cell);
}

void FlowVocalStripEditor::resized()
{
    const auto r = [this] (juce::Rectangle<int> base) { return scaled (base.getX(), base.getY(), base.getWidth(), base.getHeight()); };
    const auto bodyOf = [&] (juce::Rectangle<int> base) { return r (base.withTrimmedTop (titleHeight).reduced (8, 6)); };
    const auto titleButton = [&] (juce::Rectangle<int> base, int fromRight, int width)
    { return r ({ base.getRight() - fromRight - width, base.getY() + 4, width, titleHeight - 8 }); };

    presetBox.setBounds (scaled (509, 16, 300, 32));

    // Preamp: four knobs and the IN / phase buttons.
    {
        auto body = bodyOf (preampArea);
        auto buttons = body.removeFromRight (px (60.0f));
        const int w = body.getWidth() / 4;
        for (auto* k : { &preGain, &preDrive, &preCharacter, &preHpf })
            placeKnob (*k, body.removeFromLeft (w));

        preOn.button.setBounds (titleButton (preampArea, 8, 40));
        prePhase.button.setBounds (buttons.withSizeKeepingCentre (px (40.0f), px (26.0f)));
    }

    // EQ: one row per band, gain / freq / Q columns.
    {
        auto body = bodyOf (eqArea);
        eqOn.button.setBounds (titleButton (eqArea, 8, 40));
        eqPost.button.setBounds (titleButton (eqArea, 56, 52));

        const int rowH = body.getHeight() / 4;
        const std::array<std::array<Knob*, 3>, 4> rows { { { &hfGain, &hfFreq, nullptr },
                                                           { &hmfGain, &hmfFreq, &hmfQ },
                                                           { &lmfGain, &lmfFreq, &lmfQ },
                                                           { &lfGain, &lfFreq, nullptr } } };
        const std::array<juce::Label*, 4> names { &hfName, &hmfName, &lmfName, &lfName };

        // Console style: GAIN / FREQ / Q legends once as column headers (top row,
        // and Q on the first band that has one); the other knobs get the space.
        for (size_t i = 0; i < rows.size(); ++i)
        {
            auto row = body.removeFromTop (rowH);
            names[i]->setFont (juce::FontOptions (static_cast<float> (px (15.0f)), juce::Font::bold));
            names[i]->setBounds (row.removeFromLeft (px (64.0f)));
            const int w = row.getWidth() / 3;
            for (size_t col = 0; col < 3; ++col)
            {
                auto cell = row.removeFromLeft (w);
                auto* k = rows[i][col];
                if (k == nullptr)
                    continue;

                const bool header = i == 0 || (col == 2 && i == 1);
                k->label.setVisible (header);
                if (header)
                    placeKnob (*k, cell);
                else
                {
                    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
                    k->slider.setBounds (cell.withTrimmedTop (px (7.0f)).withTrimmedBottom (px (7.0f)));
                }
            }
        }
    }

    // FET: meter on top, 3 + 2 knobs below.
    {
        auto body = bodyOf (fetArea);
        fetOn.button.setBounds (titleButton (fetArea, 8, 40));
        fetMeter.setBounds (body.removeFromTop (px (118.0f)));
        body.removeFromTop (px (8.0f));
        auto top = body.removeFromTop (body.getHeight() / 2 - px (4.0f));
        body.removeFromTop (px (8.0f));
        const int w = top.getWidth() / 3;
        for (auto* k : { &fetInput, &fetOutput, &fetRatio })
            placeKnob (*k, top.removeFromLeft (w));
        const int w2 = body.getWidth() / 2;
        for (auto* k : { &fetAttack, &fetRelease })
            placeKnob (*k, body.removeFromLeft (w2));
    }

    // Opto: meter and two big knobs.
    {
        auto body = bodyOf (optoArea);
        optoOn.button.setBounds (titleButton (optoArea, 8, 40));
        optoMeter.setBounds (body.removeFromTop (px (118.0f)));
        body.removeFromTop (px (8.0f));
        placeKnob (optoPeak, body.removeFromTop (body.getHeight() / 2 - px (4.0f)));
        body.removeFromTop (px (8.0f));
        placeKnob (optoGain, body);
    }

    // Vertical gain-reduction ladder at the right edge of a section body, under a "GR" legend.
    const auto placeSideMeter = [this] (juce::Rectangle<int>& body, juce::Component& meter)
    {
        auto strip = body.removeFromRight (px (16.0f));
        body.removeFromRight (px (4.0f));
        meter.setBounds (strip.withTrimmedTop (px (18.0f)).withTrimmedBottom (px (14.0f)));
    };

    // De-esser: two knobs, LED reduction meter, listen.
    {
        auto body = bodyOf (deEssArea);
        deOn.button.setBounds (titleButton (deEssArea, 8, 40));
        deListen.button.setBounds (titleButton (deEssArea, 56, 64));
        placeSideMeter (body, deMeter);
        const int w = body.getWidth() / 2;
        placeKnob (deFreq, body.removeFromLeft (w));
        placeKnob (deThreshold, body);
    }

    // Gate: threshold, range, release, attenuation ladder.
    {
        auto body = bodyOf (gateArea);
        gateOn.button.setBounds (titleButton (gateArea, 8, 40));
        gateExpander.button.setBounds (titleButton (gateArea, 56, 52));
        placeSideMeter (body, gateMeter);
        const int w = body.getWidth() / 3;
        for (auto* k : { &gateThreshold, &gateRange, &gateRelease })
            placeKnob (*k, body.removeFromLeft (w));
    }

    // Parallel: one big mix knob.
    placeKnob (dynMix, bodyOf (parallelArea));

    // Clipper: ceiling, softness, clip LEDs.
    {
        auto body = bodyOf (clipArea);
        clipOn.button.setBounds (titleButton (clipArea, 8, 40));
        body.removeFromBottom (px (10.0f)); // clear of the plate screws
        auto meterArea = body.removeFromBottom (px (40.0f));
        clipMeter.setBounds (meterArea.withTrimmedTop (px (16.0f)).withSizeKeepingCentre (body.getWidth() - px (8.0f), px (18.0f)));
        const int h = body.getHeight() / 2;
        placeKnob (clipCeiling, body.removeFromTop (h));
        placeKnob (clipSoft, body);
    }

    // Output: VU meter at the height of the compressor meters, then input ladder,
    // fader with its scale, and output ladder.
    {
        auto body = bodyOf (outputArea);
        vuMeter.setBounds (body.removeFromTop (px (118.0f)));
        body.removeFromTop (px (14.0f));
        body.reduce (px (10.0f), 0);
        auto inStrip = body.removeFromLeft (px (16.0f));
        auto outStrip = body.removeFromRight (px (16.0f));
        body.reduce (px (12.0f), 0);
        body.removeFromLeft (px (26.0f)); // room for the dB scale
        fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (64.0f), px (18.0f));
        fader.setBounds (body.reduced (0, px (6.0f)));
        for (auto* m : { &inMeter, &outMeter })
            m->setBounds ((m == &inMeter ? inStrip : outStrip).withTrimmedTop (px (20.0f)).withTrimmedBottom (px (30.0f)));
    }

    // Base sizes let the look and feel pick the matching pre-rendered switch and scale it.
    const float s = static_cast<float> (getWidth()) / baseWidth;
    auto setBaseSize = [s] (juce::Component& comp)
    {
        comp.getProperties().set ("baseSize", juce::Array<juce::var> { juce::roundToInt (static_cast<float> (comp.getWidth()) / s),
                                                                       juce::roundToInt (static_cast<float> (comp.getHeight()) / s) });
    };
    for (const auto* b : allButtons())
        setBaseSize (const_cast<juce::TextButton&> (b->button));
    setBaseSize (fader);

    legendLayerScale = 0.0f;
}

void FlowVocalStripEditor::drawSection (juce::Graphics& g, const Section& section) const
{
    const float s = static_cast<float> (getWidth()) / baseWidth;
    const auto area = scaled (section.bounds.getX(), section.bounds.getY(), section.bounds.getWidth(), section.bounds.getHeight()).toFloat();

    // Inset panel.
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (area.translated (0.0f, 2.0f * s), 5.0f * s);
    juce::ColourGradient fill (c::sectionFill.brighter (0.08f), 0.0f, area.getY(), c::sectionFill.darker (0.15f), 0.0f, area.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (area, 5.0f * s);
    g.setColour (c::sectionEdge);
    g.drawRoundedRectangle (area, 5.0f * s, 1.2f * s);
}

// Fallback when the rendered panel is not available.
void FlowVocalStripEditor::paintVectorPanel (juce::Graphics& g)
{
    const float s = static_cast<float> (getWidth()) / baseWidth;
    const auto bounds = getLocalBounds().toFloat();

    juce::ColourGradient frame (juce::Colour (0xff1d3358), 0.0f, 0.0f, juce::Colour (0xff0b1529), 0.0f, bounds.getBottom(), false);
    g.setGradientFill (frame);
    g.fillAll();

    g.setColour (fc::paint);
    g.setFont (juce::FontOptions (28.0f * s, juce::Font::bold));
    g.drawText ("FLOW", scaled (24, 12, 120, 40).toFloat(), juce::Justification::centredLeft);
    g.setColour (fc::ice);
    g.setFont (juce::FontOptions (13.0f * s, juce::Font::bold));
    g.drawText ("VOCAL STRIP", scaled (190, 12, 200, 40).toFloat(), juce::Justification::centredLeft);
    g.setColour (fc::paintDim);
    g.setFont (juce::FontOptions (11.0f * s));
    g.drawText ("CONSOLE VOCAL CHANNEL  |  4x OVERSAMPLED", scaled (720, 12, 366, 40).toFloat(), juce::Justification::centredRight);

    for (const auto& section : sections)
        drawSection (g, section);
}

std::vector<const FlowVocalStripEditor::Knob*> FlowVocalStripEditor::allKnobs() const
{
    return { &preGain, &preDrive, &preCharacter, &preHpf, &hfGain, &hfFreq, &hmfGain, &hmfFreq, &hmfQ, &lmfGain,
             &lmfFreq, &lmfQ, &lfGain, &lfFreq, &fetInput, &fetOutput, &fetRatio, &fetAttack, &fetRelease,
             &optoPeak, &optoGain, &deFreq, &deThreshold, &gateThreshold, &gateRange, &gateRelease,
             &dynMix, &clipCeiling, &clipSoft };
}

std::vector<const FlowVocalStripEditor::Button*> FlowVocalStripEditor::allButtons() const
{
    return { &preOn, &prePhase, &eqOn, &eqPost, &fetOn, &optoOn, &deOn, &deListen, &gateOn, &gateExpander, &clipOn };
}

// Painted scale around a knob: one tick per step for stepped knobs, otherwise
// eleven with longer ticks at the ends and in the middle.
void FlowVocalStripEditor::drawKnobScale (juce::Graphics& g, const Knob& knob, float s) const
{
    auto& slider = knob.slider;
    const auto layout = const_cast<flow::gui::FlowLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (slider));
    const auto k = flow::gui::KnobGeometry::of (layout.sliderBounds.toFloat() + slider.getPosition().toFloat());

    const auto range = slider.getRange();
    const double interval = slider.getInterval();
    const bool stepped = interval > 0.0 && range.getLength() / interval <= 12.0;
    const int numTicks = stepped ? static_cast<int> (std::round (range.getLength() / interval)) + 1 : 11;

    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const float a = flow::gui::KnobGeometry::startAngle + t * (flow::gui::KnobGeometry::endAngle - flow::gui::KnobGeometry::startAngle);
        const bool major = stepped || i == 0 || i == numTicks - 1 || i == numTicks / 2 || (numTicks == 11 && i % 2 == 0);
        const float inner = k.radius + k.outer * 0.10f;
        const float outer = inner + k.outer * (major ? 0.14f : 0.08f);
        g.drawLine (juce::Line<float> (k.centre.getPointOnCircumference (inner, a), k.centre.getPointOnCircumference (outer, a)),
                    (major ? 2.0f : 1.4f) * juce::jlimit (0.7f, 1.6f, s));
    }
}

// Everything printed on the panel: section titles and rules, knob legends and scales.
void FlowVocalStripEditor::drawLegends (juce::Graphics& g, float s) const
{
    const auto font = [s] (float size) { return juce::FontOptions (size * s, juce::Font::bold); };

    for (const auto& section : sections)
    {
        const auto area = scaled (section.bounds.getX(), section.bounds.getY(), section.bounds.getWidth(), section.bounds.getHeight()).toFloat();
        const auto title = area.withHeight (static_cast<float> (titleHeight) * s);
        g.setColour (fc::paint);
        g.setFont (font (12.5f));
        g.drawText (section.title, title.reduced (12.0f * s, 0.0f).translated (0.0f, 1.0f * s), juce::Justification::centredLeft);
        g.setColour (fc::ice.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float> (area.getX() + 10.0f * s, title.getBottom() + 1.0f * s, area.getWidth() - 20.0f * s, 1.3f * s));
    }

    for (const auto* knob : allKnobs())
    {
        g.setColour (fc::paint);
        drawKnobScale (g, *knob, s);
        if (knob->label.isVisible())
        {
            g.setFont (font (10.5f));
            g.drawText (knob->label.getText(), knob->label.getBounds().toFloat(), juce::Justification::centred);
        }
    }

    // EQ band names in their band colours, as on a colour-coded console strip.
    const std::pair<const juce::Label*, juce::Colour> bands[] { { &hfName, juce::Colour (0xffe0675c) }, { &hmfName, juce::Colour (0xff6fc283) },
                                                                { &lmfName, fc::ice }, { &lfName, juce::Colour (0xffd29a6b) } };
    for (const auto& [label, colour] : bands)
    {
        g.setColour (colour);
        g.setFont (font (15.0f));
        g.drawText (label->getText(), label->getBounds().toFloat(), juce::Justification::centred);
    }

    g.setColour (fc::paintDim);
    g.setFont (font (10.0f));
    g.drawText (eqPost.button.getToggleState() ? "EQ AFTER DYNAMICS" : "EQ BEFORE DYNAMICS",
                scaled (eqArea.getX() + 150, eqArea.getY() + 3, 220, titleHeight - 6).toFloat(), juce::Justification::centredLeft);

    g.setColour (fc::paint);
    g.setFont (font (10.5f));
    g.drawText ("PHASE", prePhase.button.getBounds().toFloat().translated (0.0f, -20.0f * s).withHeight (14.0f * s).expanded (10.0f * s, 0.0f),
                juce::Justification::centred);
    for (const auto* meter : { &deMeter, &gateMeter })
        g.drawText ("GR", meter->getBounds().toFloat().withY (static_cast<float> (meter->getY()) - 16.0f * s).withHeight (14.0f * s).expanded (8.0f * s, 0.0f),
                    juce::Justification::centred);
    for (const auto& [meter, text] : { std::pair { &inMeter, "IN" }, std::pair { &outMeter, "OUT" } })
        g.drawText (text, meter->getBounds().toFloat().withY (static_cast<float> (meter->getY()) - 16.0f * s).withHeight (14.0f * s).expanded (10.0f * s, 0.0f),
                    juce::Justification::centred);
    g.drawText ("CLIP", clipMeter.getBounds().toFloat().translated (0.0f, -16.0f * s).withHeight (14.0f * s), juce::Justification::centred);

    // Ends of the parallel mix scale.
    {
        const auto layout = const_cast<flow::gui::FlowLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (dynMix.slider));
        const auto k = flow::gui::KnobGeometry::of (layout.sliderBounds.toFloat() + dynMix.slider.getPosition().toFloat());
        g.setFont (font (9.0f));
        const float r = k.radius + k.outer * 0.34f;
        for (const auto& [text, angle] : { std::pair { "DRY", flow::gui::KnobGeometry::startAngle }, std::pair { "WET", flow::gui::KnobGeometry::endAngle } })
        {
            const auto at = k.centre.getPointOnCircumference (r, angle);
            g.drawText (text, juce::Rectangle<float> (30.0f * s, 12.0f * s).withCentre (at.translated (0.0f, 6.0f * s)), juce::Justification::centred);
        }
    }

    // Fader dB scale.
    g.setFont (font (10.0f));
    for (float db : { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -18.0f, -24.0f })
    {
        const float y = static_cast<float> (fader.getY()) + static_cast<float> (fader.getPositionOfValue (db));
        const float x0 = static_cast<float> (fader.getX()) - 26.0f * s;
        g.drawText (db > 0.0f ? "+" + juce::String (juce::roundToInt (db)) : juce::String (juce::roundToInt (db)),
                    juce::Rectangle<float> (x0, y - 6.0f * s, 18.0f * s, 12.0f * s), juce::Justification::centredRight);
        g.fillRect (juce::Rectangle<float> (x0 + 20.0f * s, y - 0.6f * s, 5.0f * s, 1.2f * s));
    }
}

// Renders the legends once per size into an image, then lets the paint wear off
// where hands have touched the panel (paint_wear.png, rendered with the panel).
void FlowVocalStripEditor::rebuildLegendLayer (float physicalScale)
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
                auto* px = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x, y));
                const auto keep = static_cast<juce::uint32> (*src.getPixelPointer (x, y));
                px->multiplyAlpha (static_cast<juce::uint8> (keep));
            }
    }

    legendLayerScale = physicalScale;
    legendLayerEqPost = eqPost.button.getToggleState();
}

void FlowVocalStripEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float phys = g.getInternalContext().getPhysicalPixelScaleFactor();

    if (background.isValid())
        lookAndFeel.drawScaled (g, background, background.getBounds(), bounds);
    else
        paintVectorPanel (g);

    if (! juce::approximatelyEqual (legendLayerScale, phys) || legendLayerEqPost != eqPost.button.getToggleState())
        rebuildLegendLayer (phys);

    // Silkscreen ink sits on the metal: a faint dark edge below each stroke, then the paint.
    const float s = static_cast<float> (getWidth()) / baseWidth;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawImage (legendLayer, bounds.translated (0.0f, 0.8f * s), juce::RectanglePlacement::stretchToFit, true);
    g.setOpacity (0.94f);
    g.drawImage (legendLayer, bounds, juce::RectanglePlacement::stretchToFit, false);
}

void FlowVocalStripEditor::paintOverChildren (juce::Graphics&) {}

juce::var FlowVocalStripEditor::describeLayout() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("size", juce::Array<juce::var> { getWidth(), getHeight() });
    root->setProperty ("titleHeight", titleHeight);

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
        const auto layout = const_cast<flow::gui::FlowLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (knob->slider));
        const auto k = flow::gui::KnobGeometry::of (layout.sliderBounds.toFloat() + knob->slider.getPosition().toFloat());
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", knob->slider.getComponentID());
        o->setProperty ("style", knob->slider.getProperties()["knobStyle"]);
        o->setProperty ("centre", juce::Array<juce::var> { k.centre.x, k.centre.y });
        o->setProperty ("radius", k.radius);
        knobList.add (o);
    }
    root->setProperty ("knobs", knobList);
    root->setProperty ("knobFrames", flow::gui::KnobGeometry::numFrames);
    root->setProperty ("knobFrameRatio", flow::gui::KnobGeometry::frameRatio);

    juce::Array<juce::var> buttonList;
    for (const auto* b : allButtons())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", b->button.getComponentID());
        o->setProperty ("rect", rectVar (b->button.getBounds()));
        buttonList.add (o);
    }
    root->setProperty ("buttons", buttonList);
    root->setProperty ("buttonMargin", flow::gui::FlowLookAndFeel::buttonMargin);

    root->setProperty ("needleMeters", juce::Array<juce::var> { rectVar (fetMeter.getBounds()), rectVar (optoMeter.getBounds()),
                                                                rectVar (vuMeter.getBounds()) });
    root->setProperty ("ledMeters", juce::Array<juce::var> { rectVar (deMeter.getBounds()), rectVar (gateMeter.getBounds()),
                                                             rectVar (clipMeter.getBounds()), rectVar (inMeter.getBounds()),
                                                             rectVar (outMeter.getBounds()) });

    auto* f = new juce::DynamicObject();
    f->setProperty ("rect", rectVar (fader.getBounds()));
    const auto faderLayout = const_cast<flow::gui::FlowLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (fader));
    f->setProperty ("track", rectVar (faderLayout.sliderBounds + fader.getPosition()));
    f->setProperty ("top", fader.getY() + fader.getPositionOfValue (fader.getMaximum()));
    f->setProperty ("bottom", fader.getY() + fader.getPositionOfValue (fader.getMinimum()));
    f->setProperty ("capSize", juce::Array<juce::var> { flow::gui::FlowLookAndFeel::faderCapBase.x, flow::gui::FlowLookAndFeel::faderCapBase.y });
    f->setProperty ("capMargin", flow::gui::FlowLookAndFeel::faderCapMargin);
    root->setProperty ("fader", f);

    root->setProperty ("preset", rectVar (presetBox.getBounds()));
    return root;
}
