#include "PluginEditor.h"
#include "Parameters.h"

namespace
{
constexpr int baseWidth = SubVoltEditor::baseWidth;
constexpr int baseHeight = SubVoltEditor::baseHeight;
constexpr int titleHeight = 26;

juce::var rectVar (juce::Rectangle<int> r) { return juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
juce::var rgbVar (const float* c) { return juce::Array<juce::var> { c[0], c[1], c[2] }; }

// Layout in base (unscaled) coordinates: three rows of modules, like a synth's front panel.
// Row 1: the sound sources and how notes are played.
const juce::Rectangle<int> osc1Area { 14, 70, 300, 206 };
const juce::Rectangle<int> osc2Area { 322, 70, 470, 206 };
const juce::Rectangle<int> subArea { 800, 70, 300, 206 };
const juce::Rectangle<int> voiceArea { 1108, 70, 478, 206 };
// Row 2: the filter and the two envelopes.
const juce::Rectangle<int> filterArea { 14, 284, 530, 206 };
const juce::Rectangle<int> filterEnvArea { 552, 284, 570, 206 };
const juce::Rectangle<int> ampEnvArea { 1130, 284, 456, 206 };
// Row 3: modulation, character, effects, output.
const juce::Rectangle<int> lfoArea { 14, 498, 640, 208 };
const juce::Rectangle<int> characterArea { 662, 498, 300, 208 };
const juce::Rectangle<int> echoArea { 970, 498, 300, 208 };
const juce::Rectangle<int> outputArea { 1278, 498, 308, 208 };
const juce::Rectangle<int> presetArea { 690, 17, 300, 30 };

constexpr int switchWidth = 64, switchHeight = 26;
constexpr int smallKnob = 96;

// The panel colour. Same family as the other Flow Suite plugins (anodised brushed
// aluminium, raised plates, steel screws, the same knob set), its own colour.
// Blender colours are linear RGB; the print colours are sRGB.
// Olive with signal orange: dark olive-drab anodising, bone print, orange accent and hero knob.
namespace theme
{
// THEME-START (variants are swapped in here for the colour samples)
const analog::gui::console::Palette palette {
    juce::Colour (0xffebe5d0),   // paint: bone silkscreen
    juce::Colour (0xffa8a68c),
    juce::Colour (0xffff7a22),   // accent: signal orange
    juce::Colour (0xfff4ecda),   // readout
    juce::Colour (0xff15170c), juce::Colour (0xff4a5020),
    juce::Colour (0xff201004), juce::Colour (0xffe0dccb)
};
constexpr float panel[] { 0.026f, 0.030f, 0.009f };   // olive anodised
constexpr float plate[] { 0.009f, 0.011f, 0.0035f };
constexpr float accent[] { 1.0f, 0.24f, 0.025f };     // print accent and lamps (linear)
constexpr float skirt[] { 0.80f, 0.17f, 0.018f };     // signal orange skirt of the hero knob
// THEME-END
} // namespace theme

constexpr auto hero = "orange_volt"; // spun aluminium cap, orange skirt

namespace knobs
{
constexpr auto alu = "alu_dark";
constexpr auto black = "black_dark";
} // namespace knobs

constexpr juce::uint32 scribbleInk = 0xff1c2008; // marker pen on the preset tape
} // namespace

//==============================================================================
void SubVoltLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox&)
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

void SubVoltLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    ConsoleLookAndFeel::positionComboBoxText (box, label);
    label.setBounds (12, 1, box.getWidth() - 34, box.getHeight() - 2);
    label.setColour (juce::Label::textColourId, juce::Colour (scribbleInk));
    label.setFont (juce::FontOptions (static_cast<float> (box.getHeight()) * 0.52f, juce::Font::bold | juce::Font::italic));
}

//==============================================================================
SubVoltEditor::SubVoltEditor (SubVoltProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      lookAndFeel (theme::palette),
      outputMeter ([this] { return processor.getOutputVu(); }, [] { return SubVoltProcessor::vuReferenceDb; },
                   [this] { return processor.getOutputPeak(); })
{
    using namespace subvolt;
    setLookAndFeel (&lookAndFeel);
    background = analog::gui::console::ConsoleLookAndFeel::loadImage ("panel_jpg");
    paintWear = analog::gui::console::ConsoleLookAndFeel::loadImage ("paint_wear_png");

    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);
    presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { processor.loadPreset (presetBox.getSelectedId() - 1); };
    presetBox.setComponentID ("preset");
    addAndMakeVisible (presetBox);

    const juce::StringArray oscSteps { "SAW", "SQR", "TRI", "SIN" };
    const juce::StringArray octaveSteps { "-2", "-1", "0", "+1", "+2" };

    addKnob (osc1Wave, params::osc1Wave, "WAVE", knobs::black).steps = oscSteps;
    addKnob (osc1Octave, params::osc1Octave, "OCTAVE", knobs::black).steps = octaveSteps;
    addKnob (osc1Level, params::osc1Level, "LEVEL", knobs::alu, "0", "10");

    addKnob (osc2Wave, params::osc2Wave, "WAVE", knobs::black).steps = oscSteps;
    addKnob (osc2Octave, params::osc2Octave, "OCTAVE", knobs::black).steps = octaveSteps;
    addKnob (osc2Semi, params::osc2Semi, "SEMI", knobs::black, "-12", "+12");
    addKnob (osc2Detune, params::osc2Detune, "DETUNE", knobs::alu, "-", "+");
    addKnob (osc2Level, params::osc2Level, "LEVEL", knobs::alu, "0", "10");

    addKnob (subWave, params::subWave, "SUB WAVE", knobs::black).steps = { "SIN", "SQR" };
    addKnob (subLevel, params::subLevel, "SUB -1 OCT", knobs::alu, "0", "10");
    addKnob (noise, params::noise, "NOISE", knobs::alu, "0", "10");

    addModeButton (modeButtons[0], "poly", "POLY", 0);
    addModeButton (modeButtons[1], "mono", "MONO", 1);
    modeAttachment->sendInitialUpdate();
    addKnob (glide, params::glide, "GLIDE", knobs::alu, "0", "2s");
    addKnob (bendRange, params::bendRange, "BEND st", knobs::black, "1", "24");
    addKnob (velFilter, params::velFilter, "VEL > FILTER", knobs::alu, "0", "10");
    addKnob (velAmp, params::velAmp, "VEL > AMP", knobs::alu, "0", "10");

    addKnob (cutoff, params::cutoff, "CUTOFF", hero, "20", "20k");
    addKnob (resonance, params::resonance, "RESONANCE", knobs::alu, "0", "10");
    addKnob (drive, params::drive, "DRIVE", knobs::alu, "0", "10");
    addKnob (keyTrack, params::keyTrack, "KEY TRACK", knobs::black, "0", "100");

    addKnob (envAmount, params::envAmount, "AMOUNT", knobs::alu, "-", "+");
    addKnob (envPitch, params::envPitch, "> PITCH st", knobs::black, "0", "24");
    addKnob (filterAttack, params::filterAttack, "ATTACK", knobs::alu, "0", "10s");
    addKnob (filterDecay, params::filterDecay, "DECAY", knobs::alu, "", "10s");
    addKnob (filterSustain, params::filterSustain, "SUSTAIN", knobs::alu, "0", "10");
    addKnob (filterRelease, params::filterRelease, "RELEASE", knobs::alu, "", "10s");

    addKnob (ampAttack, params::ampAttack, "ATTACK", knobs::alu, "0", "10s");
    addKnob (ampDecay, params::ampDecay, "DECAY", knobs::alu, "", "10s");
    addKnob (ampSustain, params::ampSustain, "SUSTAIN", knobs::alu, "0", "10");
    addKnob (ampRelease, params::ampRelease, "RELEASE", knobs::alu, "", "10s");

    addKnob (lfoWave, params::lfoWave, "WAVE", knobs::black).steps = { "SIN", "TRI", "SAW", "SQR", "S&H" };
    addKnob (lfoRate, params::lfoRate, "RATE Hz", knobs::alu, ".05", "20");
    addKnob (lfoDivision, params::lfoDivision, "SYNC RATE", knobs::black, "1/32", "4 BAR");
    addKnob (lfoPitch, params::lfoPitch, "> PITCH st", knobs::alu, "0", "12");
    addKnob (lfoFilter, params::lfoFilter, "> FILTER", knobs::alu, "0", "10");

    lfoSync.button.setButtonText ("SYNC");
    lfoSync.button.setClickingTogglesState (true);
    lfoSync.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    lfoSync.button.setComponentID ("lfoSync");
    addAndMakeVisible (lfoSync.button);
    lfoSync.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.getState(), params::lfoSync, lfoSync.button);

    addKnob (drift, params::drift, "DRIFT", knobs::alu, "0", "10");
    addKnob (tape, params::tape, "TAPE", knobs::alu, "0", "10");
    addKnob (chorus, params::chorus, "CHORUS", knobs::alu, "0", "10");

    addKnob (echoMix, params::echoMix, "MIX", knobs::alu, "0", "10");
    addKnob (echoTime, params::echoTime, "TIME", knobs::black, "1/16", "1/2");
    addKnob (echoFeedback, params::echoFeedback, "FEEDBACK", knobs::alu, "0", "10");

    addKnob (output, params::output, "OUTPUT dB", knobs::black, "-24", "+12");
    outputMeter.peakLampDb = -1.0f;
    addAndMakeVisible (outputMeter);

    sections = { { "OSC 1", osc1Area },         { "OSC 2", osc2Area },     { "SUB + NOISE", subArea },
                 { "VOICE", voiceArea },        { "FILTER", filterArea },  { "FILTER ENVELOPE", filterEnvArea },
                 { "AMP ENVELOPE", ampEnvArea }, { "LFO", lfoArea },       { "CHARACTER", characterArea },
                 { "TAPE ECHO", echoArea },     { "OUTPUT", outputArea } };

    setResizable (true, true);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (baseWidth, baseHeight);

    startTimerHz (10);
}

SubVoltEditor::~SubVoltEditor()
{
    setLookAndFeel (nullptr);
}

void SubVoltEditor::timerCallback()
{
    // Follow program changes made by the host.
    const int id = processor.getCurrentProgram() + 1;
    if (presetBox.getSelectedId() != id)
        presetBox.setSelectedId (id, juce::dontSendNotification);
}

SubVoltEditor::Knob& SubVoltEditor::addKnob (Knob& knob, const char* paramId, const juce::String& label, const char* style,
                                             const juce::String& minLegend, const juce::String& maxLegend)
{
    knob.slider.getProperties().set ("knobStyle", style);
    knob.slider.setComponentID (paramId);
    knob.slider.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    addAndMakeVisible (knob.slider);

    knob.label.setText (label, juce::dontSendNotification);
    knob.minLegend = minLegend;
    knob.maxLegend = maxLegend;
    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.getState(), paramId, knob.slider);

    if (auto* param = processor.getState().getParameter (paramId))
        knob.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    return knob;
}

// The two mode switches work as a radio group on the "mode" choice parameter.
void SubVoltEditor::addModeButton (Button& b, const char* id, const juce::String& text, int index)
{
    b.button.setButtonText (text);
    b.button.setClickingTogglesState (false);
    b.button.setColour (juce::TextButton::buttonOnColourId, theme::palette.accent);
    b.button.setComponentID (id);
    b.button.onClick = [this, index] { modeAttachment->setValueAsCompleteGesture (static_cast<float> (index)); };
    addAndMakeVisible (b.button);

    if (modeAttachment == nullptr)
    {
        auto* param = processor.getState().getParameter (subvolt::params::mode);
        modeAttachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float value)
        {
            const int selected = juce::roundToInt (value);
            for (size_t i = 0; i < modeButtons.size(); ++i)
                modeButtons[i].button.setToggleState (static_cast<int> (i) == selected, juce::dontSendNotification);
        });
    }
}

int SubVoltEditor::px (float v) const
{
    return juce::roundToInt (v * static_cast<float> (getWidth()) / static_cast<float> (baseWidth));
}

juce::Rectangle<int> SubVoltEditor::scaled (juce::Rectangle<int> b) const
{
    return { px (static_cast<float> (b.getX())), px (static_cast<float> (b.getY())),
             px (static_cast<float> (b.getWidth())), px (static_cast<float> (b.getHeight())) };
}

void SubVoltEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell, int maxKnobWidth)
{
    knob.label.setBounds (cell.removeFromTop (px (14.0f)));
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (76.0f), px (16.0f));
    knob.slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), px (static_cast<float> (maxKnobWidth))), cell.getHeight()));
}

void SubVoltEditor::placeRow (std::initializer_list<Knob*> knobs, juce::Rectangle<int> body, int maxKnobWidth)
{
    const int n = static_cast<int> (knobs.size());
    int i = 0;
    for (auto* knob : knobs)
    {
        const int w = body.getWidth() / (n - i++);
        placeKnob (*knob, body.removeFromLeft (w), maxKnobWidth);
    }
}

void SubVoltEditor::resized()
{
    const auto bodyOf = [this] (juce::Rectangle<int> base) { return scaled (base.withTrimmedTop (titleHeight).reduced (8, 6)); };
    const auto switchStack = [this] (std::initializer_list<juce::TextButton*> buttons, juce::Rectangle<int> base, int x)
    {
        const auto body = base.withTrimmedTop (titleHeight).reduced (8, 6);
        const int gap = 14;
        const int n = static_cast<int> (buttons.size());
        const int stackHeight = n * switchHeight + (n - 1) * gap;
        const int y0 = body.getY() + (body.getHeight() - stackHeight) / 2 + 4;
        int i = 0;
        for (auto* b : buttons)
            b->setBounds (scaled ({ x, y0 + (i++) * (switchHeight + gap), switchWidth, switchHeight }));
    };

    presetBox.setBounds (scaled (presetArea));

    placeRow ({ &osc1Wave, &osc1Octave, &osc1Level }, bodyOf (osc1Area), smallKnob);
    placeRow ({ &osc2Wave, &osc2Octave, &osc2Semi, &osc2Detune, &osc2Level }, bodyOf (osc2Area), smallKnob);
    placeRow ({ &subWave, &subLevel, &noise }, bodyOf (subArea), smallKnob);

    {
        switchStack ({ &modeButtons[0].button, &modeButtons[1].button }, voiceArea, voiceArea.getX() + 22);
        auto body = bodyOf (voiceArea);
        body.removeFromLeft (px (96.0f));
        placeRow ({ &glide, &bendRange, &velFilter, &velAmp }, body, smallKnob);
    }

    {
        auto body = bodyOf (filterArea);
        placeKnob (cutoff, body.removeFromLeft (px (190.0f)), 170);
        placeRow ({ &resonance, &drive, &keyTrack }, body, 110);
    }
    placeRow ({ &envAmount, &envPitch, &filterAttack, &filterDecay, &filterSustain, &filterRelease }, bodyOf (filterEnvArea), smallKnob);
    placeRow ({ &ampAttack, &ampDecay, &ampSustain, &ampRelease }, bodyOf (ampEnvArea), 104);

    {
        auto body = bodyOf (lfoArea);
        const int w = (body.getWidth() - px (84.0f)) / 5;
        placeKnob (lfoWave, body.removeFromLeft (w), smallKnob);
        placeKnob (lfoRate, body.removeFromLeft (w), smallKnob);
        const int baseCell = (lfoArea.getWidth() - 16 - 84) / 5;
        switchStack ({ &lfoSync.button }, lfoArea, lfoArea.getX() + 8 + 2 * baseCell + 10);
        body.removeFromLeft (px (84.0f));
        placeRow ({ &lfoDivision, &lfoPitch, &lfoFilter }, body, smallKnob);
    }

    placeRow ({ &drift, &tape, &chorus }, bodyOf (characterArea), smallKnob);
    placeRow ({ &echoMix, &echoTime, &echoFeedback }, bodyOf (echoArea), smallKnob);

    {
        auto body = bodyOf (outputArea);
        auto meter = body.removeFromLeft (px (176.0f));
        outputMeter.setBounds (meter.withSizeKeepingCentre (meter.getWidth() - px (16.0f), px (116.0f)).translated (0, -px (8.0f)));
        placeKnob (output, body, smallKnob);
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

std::vector<const SubVoltEditor::Knob*> SubVoltEditor::allKnobs() const
{
    return { &osc1Wave, &osc1Octave, &osc1Level, &osc2Wave, &osc2Octave, &osc2Semi, &osc2Detune, &osc2Level,
             &subWave, &subLevel, &noise, &glide, &bendRange, &velFilter, &velAmp, &cutoff, &resonance, &drive, &keyTrack,
             &envAmount, &envPitch, &filterAttack, &filterDecay, &filterSustain, &filterRelease,
             &ampAttack, &ampDecay, &ampSustain, &ampRelease, &lfoWave, &lfoRate, &lfoDivision, &lfoPitch, &lfoFilter,
             &drift, &tape, &chorus, &echoMix, &echoTime, &echoFeedback, &output };
}

std::vector<const SubVoltEditor::Button*> SubVoltEditor::allButtons() const
{
    return { &modeButtons[0], &modeButtons[1], &lfoSync };
}

// Fallback when the rendered panel is not available.
void SubVoltEditor::paintVectorPanel (juce::Graphics& g) const
{
    namespace c = analog::gui::colours;
    const float s = static_cast<float> (getWidth()) / baseWidth;
    juce::ColourGradient frame (c::panelTop, 0.0f, 0.0f, c::panelBottom, 0.0f, static_cast<float> (getHeight()), false);
    g.setGradientFill (frame);
    g.fillAll();

    g.setColour (theme::palette.paint);
    g.setFont (juce::FontOptions (26.0f * s, juce::Font::bold));
    g.drawText ("FLOW  SUBVOLT", scaled ({ 24, 12, 400, 40 }).toFloat(), juce::Justification::centredLeft);

    for (const auto& section : sections)
    {
        const auto area = scaled (section.bounds).toFloat();
        g.setColour (c::sectionFill);
        g.fillRoundedRectangle (area, 5.0f * s);
        g.setColour (c::sectionEdge);
        g.drawRoundedRectangle (area, 5.0f * s, 1.2f * s);
    }
}

// Painted scale around a knob: eleven ticks and the ends printed, or for a selector one
// tick and legend per position.
void SubVoltEditor::drawKnobScale (juce::Graphics& g, const Knob& knob, float s) const
{
    using Geometry = analog::gui::console::KnobGeometry;
    auto& slider = knob.slider;
    const auto layout = const_cast<SubVoltLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (slider));
    const auto k = Geometry::of (layout.sliderBounds.toFloat() + slider.getPosition().toFloat());

    const bool selector = ! knob.steps.isEmpty();
    const int numTicks = selector ? knob.steps.size() : 11;
    const auto& palette = lookAndFeel.getPalette();

    g.setFont (juce::FontOptions ((selector ? 8.5f : 9.5f) * s, juce::Font::bold));
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const float a = Geometry::startAngle + t * (Geometry::endAngle - Geometry::startAngle);
        const bool major = selector || i % 2 == 0;
        const float inner = k.radius + k.outer * 0.10f;
        const float outer = inner + k.outer * (major ? 0.14f : 0.08f);
        g.setColour (palette.paint);
        g.drawLine (juce::Line<float> (k.centre.getPointOnCircumference (inner, a), k.centre.getPointOnCircumference (outer, a)),
                    (major ? 2.0f : 1.4f) * juce::jlimit (0.7f, 1.6f, s));

        const juce::String legend = selector ? knob.steps[i] : i == 0 ? knob.minLegend : i == numTicks - 1 ? knob.maxLegend : juce::String();
        if (legend.isNotEmpty())
        {
            const auto at = k.centre.getPointOnCircumference (outer + (selector ? 9.0f : 11.0f) * s, a);
            g.drawText (legend, juce::Rectangle<float> (40.0f * s, 12.0f * s).withCentre (at), juce::Justification::centred);
        }
    }
}

// Everything printed on the panel: section titles and rules, knob legends and scales.
void SubVoltEditor::drawLegends (juce::Graphics& g, float s) const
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
    g.drawText ("OUTPUT LEVEL", juce::Rectangle<float> (static_cast<float> (outputMeter.getX()), static_cast<float> (outputMeter.getBottom()) + 8.0f * s,
                                                        static_cast<float> (outputMeter.getWidth()), 14.0f * s),
                juce::Justification::centred);

    // Legends beside the switches.
    const auto stack = modeButtons[0].button.getBounds().getUnion (modeButtons[1].button.getBounds()).toFloat();
    g.drawText ("VOICES", juce::Rectangle<float> (stack.getX(), stack.getY() - 20.0f * s, stack.getWidth(), 14.0f * s), juce::Justification::centred);
    g.drawText ("8 / 1", juce::Rectangle<float> (stack.getX(), stack.getBottom() + 6.0f * s, stack.getWidth(), 14.0f * s), juce::Justification::centred);
    const auto sync = lfoSync.button.getBounds().toFloat();
    g.drawText ("TEMPO", juce::Rectangle<float> (sync.getX() - 10.0f * s, sync.getY() - 20.0f * s, sync.getWidth() + 20.0f * s, 14.0f * s), juce::Justification::centred);

    g.setFont (font (9.0f));
    g.drawText ("PRESET", juce::Rectangle<float> (presetBox.getX() - 58.0f * s, static_cast<float> (presetBox.getY()),
                                                  52.0f * s, static_cast<float> (presetBox.getHeight())),
                juce::Justification::centredRight);
}

// Renders the legends once per size, then lets the paint wear off where hands
// have touched the panel (paint_wear.png, rendered with the panel).
void SubVoltEditor::rebuildLegendLayer (float physicalScale)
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

void SubVoltEditor::paint (juce::Graphics& g)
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

juce::var SubVoltEditor::describeLayout() const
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
    t->setProperty ("title", "SUBVOLT");
    t->setProperty ("tagline", "ANALOG SYNTHESIZER   |   MONO / 8 VOICES");
    t->setProperty ("logo", "volt");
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
        const auto layout = const_cast<SubVoltLookAndFeel&> (lookAndFeel).getSliderLayout (const_cast<juce::Slider&> (knob->slider));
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
    root->setProperty ("needleMeters", juce::Array<juce::var> { rectVar (outputMeter.getBounds()) });
    root->setProperty ("ledMeters", juce::Array<juce::var>());
    return root;
}
