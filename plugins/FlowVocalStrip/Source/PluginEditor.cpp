#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = 1100;
constexpr int baseHeight = 660;
namespace c = analog::gui::colours;

// Layout in base (unscaled) coordinates.
const juce::Rectangle<int> preampArea { 14, 70, 484, 168 };
const juce::Rectangle<int> eqArea { 14, 246, 484, 400 };
const juce::Rectangle<int> fetArea { 506, 70, 238, 380 };
const juce::Rectangle<int> optoArea { 752, 70, 210, 380 };
const juce::Rectangle<int> deEssArea { 506, 458, 456, 188 };
const juce::Rectangle<int> outputArea { 970, 70, 116, 576 };
constexpr int titleHeight = 26;
} // namespace

FlowVocalStripEditor::FlowVocalStripEditor (FlowVocalStripProcessor& proc)
    : AudioProcessorEditor (&proc),
      processor (proc),
      fetMeter ([this] { return processor.getMeters().fetGr.load(); }, 20.0f, "FET GR dB"),
      optoMeter ([this] { return processor.getMeters().optoGr.load(); }, 20.0f, "OPTO GR dB"),
      deMeter ([this] { return processor.getMeters().deEssGr.load(); }, analog::gui::LedMeter::Mode::gainReduction, false),
      outMeter ([this] { return processor.getMeters().outputPeak.load(); }, analog::gui::LedMeter::Mode::level, true)
{
    using namespace flow::params;
    setLookAndFeel (&lookAndFeel);

    // Scribble strip with the presets.
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);
    presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { processor.loadPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    // Preamp
    addKnob (preGain, flow::params::preGain, "GAIN", c::capRed);
    addKnob (preDrive, flow::params::preDrive, "DRIVE", c::capCream);
    addKnob (preCharacter, flow::params::preCharacter, "CHARACTER", c::capBlack);
    addKnob (preHpf, flow::params::preHpf, "HPF", c::capGrey);
    addButton (preOn, flow::params::preOn, "IN", c::lampGreen);
    addButton (prePhase, flow::params::prePhase, juce::String::fromUTF8 ("\xc3\x98"), c::lampRed);

    // EQ: console colour coding per band.
    addKnob (hfGain, flow::params::hfGain, "GAIN", c::capRed);
    addKnob (hfFreq, flow::params::hfFreq, "FREQ", c::capGrey);
    addKnob (hmfGain, flow::params::hmfGain, "GAIN", c::capGreen);
    addKnob (hmfFreq, flow::params::hmfFreq, "FREQ", c::capGrey);
    addKnob (hmfQ, flow::params::hmfQ, "Q", c::capBlack);
    addKnob (lmfGain, flow::params::lmfGain, "GAIN", c::capBlue);
    addKnob (lmfFreq, flow::params::lmfFreq, "FREQ", c::capGrey);
    addKnob (lmfQ, flow::params::lmfQ, "Q", c::capBlack);
    addKnob (lfGain, flow::params::lfGain, "GAIN", c::capBrown);
    addKnob (lfFreq, flow::params::lfFreq, "FREQ", c::capGrey);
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
        addAndMakeVisible (*label);
    }

    // FET
    addKnob (fetInput, flow::params::fetInput, "INPUT", c::capGrey);
    addKnob (fetOutput, flow::params::fetOutput, "OUTPUT", c::capGrey);
    addKnob (fetRatio, flow::params::fetRatio, "RATIO", c::capBlack);
    addKnob (fetAttack, flow::params::fetAttack, "ATTACK", c::capBlue);
    addKnob (fetRelease, flow::params::fetRelease, "RELEASE", c::capBlue);
    addButton (fetOn, flow::params::fetOn, "IN", c::lampGreen);
    addAndMakeVisible (fetMeter);

    // Opto
    addKnob (optoPeak, flow::params::optoPeak, "PEAK REDUCTION", c::capBlack);
    addKnob (optoGain, flow::params::optoGain, "GAIN", c::capBlack);
    addButton (optoOn, flow::params::optoOn, "IN", c::lampGreen);
    addAndMakeVisible (optoMeter);

    // De-esser
    addKnob (deFreq, flow::params::deFreq, "FREQ", c::capGrey);
    addKnob (deThreshold, flow::params::deThreshold, "THRESHOLD", c::capYellow);
    addButton (deOn, flow::params::deOn, "IN", c::lampGreen);
    addButton (deListen, flow::params::deListen, "LISTEN", c::lampYellow);
    addAndMakeVisible (deMeter);
    deMeterLabel.setText ("REDUCTION", juce::dontSendNotification);
    deMeterLabel.setJustificationType (juce::Justification::centred);
    deMeterLabel.setColour (juce::Label::textColourId, c::silkscreen.withAlpha (0.7f));
    addAndMakeVisible (deMeterLabel);

    // Output fader
    fader.setColour (juce::Slider::textBoxTextColourId, c::text);
    fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    addAndMakeVisible (fader);
    faderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.getState(), outGain, fader);
    fader.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (outMeter);

    sections = { { "PREAMP", preampArea }, { "EQUALISER", eqArea }, { "FET COMPRESSOR", fetArea },
                 { "OPTO LEVELER", optoArea }, { "DE-ESSER", deEssArea }, { "OUTPUT", outputArea } };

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
}

void FlowVocalStripEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, juce::Colour cap)
{
    knob.slider.setColour (juce::Slider::rotarySliderFillColourId, cap);
    knob.slider.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    addAndMakeVisible (knob.slider);

    knob.label.setText (label, juce::dontSendNotification);
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setColour (juce::Label::textColourId, c::silkscreen.withAlpha (0.85f));
    addAndMakeVisible (knob.label);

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

    presetBox.setBounds (scaled (400, 16, 300, 32));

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

    // De-esser: two knobs, LED reduction meter, listen.
    {
        auto body = bodyOf (deEssArea);
        deOn.button.setBounds (titleButton (deEssArea, 8, 40));
        deListen.button.setBounds (titleButton (deEssArea, 56, 64));
        placeKnob (deFreq, body.removeFromLeft (px (120.0f)));
        placeKnob (deThreshold, body.removeFromLeft (px (120.0f)));
        auto meterArea = body.reduced (px (14.0f), 0).withSizeKeepingCentre (body.getWidth() - px (28.0f), px (54.0f));
        deMeterLabel.setFont (juce::FontOptions (10.5f * static_cast<float> (getWidth()) / baseWidth, juce::Font::bold));
        deMeterLabel.setBounds (meterArea.removeFromTop (px (16.0f)));
        deMeter.setBounds (meterArea.removeFromTop (px (18.0f)));
    }

    // Output: fader with scale and LED ladder.
    {
        auto body = bodyOf (outputArea);
        auto meter = body.removeFromRight (px (16.0f));
        body.removeFromLeft (px (26.0f)); // room for the dB scale
        fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (64.0f), px (18.0f));
        fader.setBounds (body.reduced (0, px (6.0f)));
        outMeter.setBounds (meter.reduced (0, px (20.0f)).withTrimmedBottom (px (24.0f)));
    }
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

    // Title band with silk-screened legend.
    auto title = area.withHeight (static_cast<float> (titleHeight) * s);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (title.reduced (3.0f * s), 3.0f * s);
    g.setColour (c::silkscreen);
    g.setFont (juce::FontOptions (12.0f * s, juce::Font::bold));
    g.drawText (section.title, title.reduced (12.0f * s, 0.0f), juce::Justification::centredLeft);
}

void FlowVocalStripEditor::paint (juce::Graphics& g)
{
    const float s = static_cast<float> (getWidth()) / baseWidth;
    const auto bounds = getLocalBounds().toFloat();

    // Console frame: dark blue-grey steel with faint brushing.
    juce::ColourGradient frame (juce::Colour (0xff3b4048), 0.0f, 0.0f, juce::Colour (0xff23262b), 0.0f, bounds.getBottom(), false);
    g.setGradientFill (frame);
    g.fillAll();
    g.setColour (juce::Colours::white.withAlpha (0.014f));
    for (int y = 0; y < getHeight(); y += 3)
        g.drawHorizontalLine (y, 0.0f, bounds.getRight());

    // Header: maker plate on the left.
    g.setColour (c::text);
    g.setFont (juce::FontOptions (28.0f * s, juce::Font::bold));
    g.drawText ("FLOW", scaled (24, 12, 120, 40).toFloat(), juce::Justification::centredLeft);
    g.setColour (c::textDim);
    g.setFont (juce::FontOptions (13.0f * s, juce::Font::bold));
    g.drawText ("VOCAL STRIP", scaled (110, 12, 200, 40).toFloat(), juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (11.0f * s));
    g.drawText ("CONSOLE VOCAL CHANNEL  |  4x OVERSAMPLED", scaled (720, 12, 366, 40).toFloat(), juce::Justification::centredRight);

    // Screws.
    for (auto p : { juce::Point<float> (10, 10), juce::Point<float> (baseWidth - 10, 10),
                    juce::Point<float> (10, baseHeight - 10), juce::Point<float> (baseWidth - 10, baseHeight - 10) })
    {
        const auto centre = p * s;
        g.setColour (juce::Colour (0xff6d7075));
        g.fillEllipse (juce::Rectangle<float> (9.0f * s, 9.0f * s).withCentre (centre));
        g.setColour (juce::Colour (0xff2a2b2e));
        g.drawLine (juce::Line<float> (centre.translated (-3.0f * s, 3.0f * s), centre.translated (3.0f * s, -3.0f * s)), 1.2f * s);
    }

    for (const auto& section : sections)
        drawSection (g, section);

    // Signal-flow arrows between the sections, as printed on a console.
    g.setColour (c::silkscreen.withAlpha (0.35f));
    g.setFont (juce::FontOptions (10.0f * s, juce::Font::bold));
    g.drawText (eqPost.button.getToggleState() ? "EQ AFTER DYNAMICS" : "EQ BEFORE DYNAMICS",
                scaled (eqArea.getX() + 150, eqArea.getY() + 3, 220, titleHeight - 6).toFloat(), juce::Justification::centredLeft);

    // Legend for the phase button.
    g.setColour (c::silkscreen.withAlpha (0.85f));
    g.setFont (juce::FontOptions (10.5f * s, juce::Font::bold));
    g.drawText ("PHASE", prePhase.button.getBounds().toFloat().translated (0.0f, -18.0f * s).withHeight (14.0f * s).expanded (10.0f * s, 0.0f),
                juce::Justification::centred);

    // Fader dB scale.
    g.setColour (c::silkscreen.withAlpha (0.8f));
    g.setFont (juce::FontOptions (10.0f * s, juce::Font::bold));
    for (float db : { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -18.0f, -24.0f })
    {
        const float y = static_cast<float> (fader.getY()) + static_cast<float> (fader.getPositionOfValue (db));
        const float x0 = static_cast<float> (fader.getX()) - 26.0f * s;
        g.drawText (db > 0.0f ? "+" + juce::String (juce::roundToInt (db)) : juce::String (juce::roundToInt (db)),
                    juce::Rectangle<float> (x0, y - 6.0f * s, 18.0f * s, 12.0f * s), juce::Justification::centredRight);
        g.drawHorizontalLine (juce::roundToInt (y), x0 + 20.0f * s, x0 + 25.0f * s);
    }
}

void FlowVocalStripEditor::paintOverChildren (juce::Graphics&) {}
