#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"

#include <analog/plugin/StateRestore.h>

EchoDeckProcessor::EchoDeckProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "EchoDeck", echodeck::params::createLayout())
{
    using namespace echodeck;
    timeParam = state.getRawParameterValue (params::time);
    syncParam = state.getRawParameterValue (params::sync);
    divisionParam = state.getRawParameterValue (params::division);
    feedbackParam = state.getRawParameterValue (params::feedback);
    pingPongParam = state.getRawParameterValue (params::pingPong);
    driveParam = state.getRawParameterValue (params::drive);
    wowParam = state.getRawParameterValue (params::wow);
    flutterParam = state.getRawParameterValue (params::flutter);
    lowCutParam = state.getRawParameterValue (params::lowCut);
    highCutParam = state.getRawParameterValue (params::highCut);
    duckParam = state.getRawParameterValue (params::duck);
    sendParam = state.getRawParameterValue (params::send);
    mixParam = state.getRawParameterValue (params::mix);
    outputParam = state.getRawParameterValue (params::output);
}

bool EchoDeckProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    // Mono in, stereo out works too (a mono vocal into a ping-pong echo).
    const auto in = layouts.getMainInputChannelSet();
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void EchoDeckProcessor::prepareToPlay (double sampleRate, int)
{
    const int channels = juce::jmax (1, getTotalNumOutputChannels());
    delay.prepare (sampleRate, echodeck::params::maxDelayMs, channels);
    ducker.prepare (sampleRate);
    vu.prepare (sampleRate);
    mixSmoother.prepare (sampleRate, 20.0f);
    outputSmoother.prepare (sampleRate, 20.0f);

    updateSettings();
    reset();
}

void EchoDeckProcessor::reset()
{
    updateSettings();
    delay.reset();
    ducker.reset();
    vu.reset();
    mixSmoother.snapToTarget();
    outputSmoother.snapToTarget();
    tapeVu.store (0.0f);
    tapePeak.store (0.0f);
}

void EchoDeckProcessor::updateSettings()
{
    using namespace echodeck::params;

    float ms = timeParam->load();
    if (syncParam->load() > 0.5f)
    {
        const auto index = static_cast<size_t> (juce::jlimit (0, static_cast<int> (divisionBeats.size()) - 1, juce::roundToInt (divisionParam->load())));
        ms = static_cast<float> (60000.0 / bpm) * divisionBeats[index];
    }
    ms = juce::jlimit (1.0f, maxDelayMs, ms);
    targetDelayMs.store (ms, std::memory_order_relaxed);

    analog::dsp::TapeDelaySettings s;
    s.delayMs = ms;
    s.feedback = feedbackParam->load() * 0.01f;
    s.pingPong = pingPongParam->load() > 0.5f;
    s.drive = driveParam->load() * 0.01f;
    s.wow = wowParam->load() * 0.01f;
    s.flutter = flutterParam->load() * 0.01f;
    s.lowCutHz = lowCutParam->load();
    s.highCutHz = highCutParam->load();
    s.send = sendParam->load() > 0.5f ? 1.0f : 0.0f;
    delay.setSettings (s);

    ducker.setAmount (duckParam->load() * 0.01f);
    mixSmoother.setTarget (mixParam->load() * 0.01f);
    outputSmoother.setTarget (analog::dsp::dbToGain (outputParam->load()));
}

void EchoDeckProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numOut = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels());
    for (int ch = numIn; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    // Mono in, stereo out: both sides start from the mono input.
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto hostBpm = position->getBpm(); hostBpm.hasValue() && *hostBpm > 1.0)
                bpm = *hostBpm;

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

        const float record = delay.processFrame (in.data(), wet.data());
        peak = juce::jmax (peak, record);
        const float recordFrame[] { record };
        vu.processFrame (recordFrame, 1);

        // Dry stays at full level up to mix 50 %, then fades; the echoes come in up to 50 %.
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

    tapePeak.store (peak, std::memory_order_relaxed);
    tapeVu.store (vu.getLevel(), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* EchoDeckProcessor::createEditor()
{
    return new EchoDeckEditor (*this);
}

void EchoDeckProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void EchoDeckProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            analog::plugin::replaceStateAndSync (state, juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EchoDeckProcessor();
}
