#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"
#include "Presets.h"

#include <analog/plugin/StateRestore.h>

TwinTrackProcessor::TwinTrackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "TwinTrack", twintrack::params::createLayout())
{
    using namespace twintrack;
    voicesParam = state.getRawParameterValue (params::voices);
    detuneParam = state.getRawParameterValue (params::detune);
    timeParam = state.getRawParameterValue (params::time);
    driftParam = state.getRawParameterValue (params::drift);
    lowCutParam = state.getRawParameterValue (params::lowCut);
    highCutParam = state.getRawParameterValue (params::highCut);
    widthParam = state.getRawParameterValue (params::width);
    mixParam = state.getRawParameterValue (params::mix);
    outputParam = state.getRawParameterValue (params::output);
    monoParam = state.getRawParameterValue (params::monoCheck);
}

bool TwinTrackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // A mono vocal track may feed a stereo output: that is where a doubler is most useful.
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out == juce::AudioChannelSet::stereo())
        return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    return out == juce::AudioChannelSet::mono() && in == juce::AudioChannelSet::mono();
}

void TwinTrackProcessor::prepareToPlay (double sampleRate, int)
{
    updateSettings();
    doubler.prepare (sampleRate);
    vu.prepare (sampleRate);
    correlationMeter.prepare (sampleRate);
    dryGain.prepare (sampleRate, 20.0f);
    wetGain.prepare (sampleRate, 20.0f);
    outputGain.prepare (sampleRate, 20.0f);
    monoAmount.prepare (sampleRate, 15.0f);
    reset();
}

void TwinTrackProcessor::reset()
{
    updateSettings();
    doubler.reset();
    vu.reset();
    correlationMeter.reset();
    dryGain.snapToTarget();
    wetGain.snapToTarget();
    outputGain.snapToTarget();
    monoAmount.snapToTarget();
    doublesVu.store (0.0f);
    doublesPeak.store (0.0f);
    correlation.store (0.0f);
}

void TwinTrackProcessor::updateSettings()
{
    analog::dsp::Doubler::Settings s;
    s.voices = voicesParam->load() > 0.5f ? 4 : 2;
    s.detuneCents = detuneParam->load();
    s.timeMs = timeParam->load();
    s.drift = driftParam->load() * 0.01f;
    s.lowCutHz = lowCutParam->load();
    s.highCutHz = highCutParam->load();
    s.width = widthParam->load() * 0.01f;
    doubler.setSettings (s);

    const float mix = mixParam->load() * 0.01f;
    dryGain.setTarget (dryGainFor (mix));
    wetGain.setTarget (wetGainFor (mix));
    outputGain.setTarget (analog::dsp::dbToGain (outputParam->load()));
    monoAmount.setTarget (monoParam->load() > 0.5f ? 1.0f : 0.0f);
}

void TwinTrackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels(), 2);
    const int numOut = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    for (int ch = numIn; ch < buffer.getNumChannels(); ++ch)
        if (ch >= numOut)
            buffer.clear (ch, 0, buffer.getNumSamples());

    if (numIn == 0 || numOut == 0)
        return;

    updateSettings();

    auto* left = buffer.getWritePointer (0);
    auto* right = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    const auto* inRight = numIn > 1 ? buffer.getReadPointer (1) : buffer.getReadPointer (0);

    float peak = 0.0f;
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float dryL = left[i];
        const float dryR = inRight[i];
        const float lead = numIn > 1 ? 0.5f * (dryL + dryR) : dryL;

        float wetL = 0.0f, wetR = 0.0f;
        doubler.process (lead, wetL, wetR);

        const float doubles = 0.5f * (wetL + wetR);
        peak = juce::jmax (peak, std::abs (doubles));
        vu.processFrame (&doubles, 1);

        const float d = dryGain.next(), w = wetGain.next(), g = outputGain.next(), m = monoAmount.next();
        float outL = g * (d * dryL + w * wetL);
        float outR = g * (d * dryR + w * wetR);
        const float sum = 0.5f * (outL + outR);
        outL += m * (sum - outL);
        outR += m * (sum - outR);
        correlationMeter.process (outL, outR);

        if (right != nullptr)
        {
            left[i] = outL;
            right[i] = outR;
        }
        else
        {
            left[i] = 0.5f * (outL + outR);
        }
    }

    doublesPeak.store (peak, std::memory_order_relaxed);
    doublesVu.store (vu.getLevel(), std::memory_order_relaxed);
    correlation.store (right != nullptr ? correlationMeter.getCorrelation() : 1.0f, std::memory_order_relaxed);
}

int TwinTrackProcessor::getNumPrograms()
{
    return static_cast<int> (twintrack::presets::all().size());
}

const juce::String TwinTrackProcessor::getProgramName (int i)
{
    const auto& list = twintrack::presets::all();
    return juce::isPositiveAndBelow (i, static_cast<int> (list.size())) ? list[static_cast<size_t> (i)].name : "";
}

void TwinTrackProcessor::setCurrentProgram (int i)
{
    // Hosts re-send the current program when restoring a session; only a real
    // change may overwrite the user's settings.
    if (i != currentProgram)
        loadPreset (i);
}

void TwinTrackProcessor::loadPreset (int i)
{
    const auto& list = twintrack::presets::all();
    if (! juce::isPositiveAndBelow (i, static_cast<int> (list.size())))
        return;

    currentProgram = i;

    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            ranged->setValueNotifyingHost (ranged->getDefaultValue());

    for (const auto& [id, value] : list[static_cast<size_t> (i)].values)
        if (auto* param = state.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

juce::AudioProcessorEditor* TwinTrackProcessor::createEditor()
{
    return new TwinTrackEditor (*this);
}

void TwinTrackProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("program", currentProgram, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void TwinTrackProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            analog::plugin::replaceStateAndSync (state, tree);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TwinTrackProcessor();
}
