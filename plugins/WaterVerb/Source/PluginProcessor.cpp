#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"

#include <analog/plugin/StateRestore.h>

WaterVerbProcessor::WaterVerbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "WaterVerb", waterverb::params::createLayout())
{
    using namespace waterverb;
    typeParam = state.getRawParameterValue (params::type);
    preDelayParam = state.getRawParameterValue (params::preDelay);
    decayParam = state.getRawParameterValue (params::decay);
    dampingParam = state.getRawParameterValue (params::damping);
    lowCutParam = state.getRawParameterValue (params::lowCut);
    highCutParam = state.getRawParameterValue (params::highCut);
    modulationParam = state.getRawParameterValue (params::modulation);
    driveParam = state.getRawParameterValue (params::drive);
    widthParam = state.getRawParameterValue (params::width);
    duckParam = state.getRawParameterValue (params::duck);
    mixParam = state.getRawParameterValue (params::mix);
    outputParam = state.getRawParameterValue (params::output);
}

bool WaterVerbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    // Mono in, stereo out works too (a mono vocal into a stereo plate).
    const auto in = layouts.getMainInputChannelSet();
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void WaterVerbProcessor::prepareToPlay (double sampleRate, int)
{
    reverb.prepare (sampleRate);
    ducker.prepare (sampleRate);
    vu.prepare (sampleRate);
    mixSmoother.prepare (sampleRate, 20.0f);
    outputSmoother.prepare (sampleRate, 20.0f);

    updateSettings();
    reset();
}

void WaterVerbProcessor::reset()
{
    updateSettings();
    reverb.reset();
    ducker.reset();
    vu.reset();
    mixSmoother.snapToTarget();
    outputSmoother.snapToTarget();
    driveVu.store (0.0f);
    drivePeak.store (0.0f);
}

void WaterVerbProcessor::updateSettings()
{
    analog::dsp::PlateReverbSettings s;
    s.spring = typeParam->load() > 0.5f ? 1.0f : 0.0f;
    s.preDelayMs = preDelayParam->load();
    s.decaySeconds = decayParam->load();
    s.dampingHz = dampingParam->load();
    s.lowCutHz = lowCutParam->load();
    s.highCutHz = highCutParam->load();
    s.modulation = modulationParam->load() * 0.01f;
    s.drive = driveParam->load() * 0.01f;
    s.width = widthParam->load() * 0.01f;
    reverb.setSettings (s);

    ducker.setAmount (duckParam->load() * 0.01f);
    mixSmoother.setTarget (mixParam->load() * 0.01f);
    outputSmoother.setTarget (analog::dsp::dbToGain (outputParam->load()));
}

void WaterVerbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numOut = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels());
    for (int ch = numIn; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    // Mono in, stereo out: both sides start from the mono input.
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    updateSettings();

    float peak = 0.0f;
    std::array<float*, 2> data { buffer.getWritePointer (0), numOut > 1 ? buffer.getWritePointer (1) : nullptr };

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        std::array<float, 2> in {}, wet {};
        float level = 0.0f;
        for (int ch = 0; ch < numOut; ++ch)
        {
            in[static_cast<size_t> (ch)] = data[static_cast<size_t> (ch)][i];
            level = juce::jmax (level, std::abs (in[static_cast<size_t> (ch)]));
        }

        const float driven = std::abs (reverb.processFrame (in.data(), numOut, wet.data()));
        peak = juce::jmax (peak, driven);
        const float meterFrame[] { driven };
        vu.processFrame (meterFrame, 1);

        // Mono output: fold the wet pair down.
        if (numOut == 1)
            wet[0] = 0.5f * (wet[0] + wet[1]);

        // Dry stays at full level up to mix 50 %, then fades; the reverb comes in up to 50 %.
        const float mix = mixSmoother.next();
        const float dryGain = juce::jmin (1.0f, 2.0f * (1.0f - mix));
        const float wetGain = juce::jmin (1.0f, 2.0f * mix) * ducker.process (level);
        const float out = outputSmoother.next();

        for (int ch = 0; ch < numOut; ++ch)
        {
            const auto c = static_cast<size_t> (ch);
            data[c][i] = out * (dryGain * in[c] + wetGain * wet[c]);
        }
    }

    drivePeak.store (peak, std::memory_order_relaxed);
    driveVu.store (vu.getLevel(), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* WaterVerbProcessor::createEditor()
{
    return new WaterVerbEditor (*this);
}

void WaterVerbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void WaterVerbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            analog::plugin::replaceStateAndSync (state, juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WaterVerbProcessor();
}
