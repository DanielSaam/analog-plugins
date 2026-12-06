#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"

#include <analog/plugin/StateRestore.h>

ReelDriveProcessor::ReelDriveProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "ReelDrive", reeldrive::params::createLayout())
{
    using namespace reeldrive;
    inputParam = state.getRawParameterValue (params::input);
    biasParam = state.getRawParameterValue (params::bias);
    speedParam = state.getRawParameterValue (params::speed);
    bumpParam = state.getRawParameterValue (params::bump);
    autoGainParam = state.getRawParameterValue (params::autoGain);
    mixParam = state.getRawParameterValue (params::mix);
    outputParam = state.getRawParameterValue (params::output);
}

bool ReelDriveProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

float ReelDriveProcessor::autoGainFor (float inputDb, float biasAmount) noexcept
{
    // A 0 VU sine after the input knob, through the static tape curve: undo the input
    // gain and the compression the tape applies to it.
    const float in = analog::dsp::dbToGain (inputDb);
    const float zeroVuPeak = analog::dsp::dbToGain (vuReferenceDb) * juce::MathConstants<float>::sqrt2;
    return 1.0f / (in * analog::dsp::TapeSaturator::sineGain (zeroVuPeak * in, biasAmount));
}

void ReelDriveProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = static_cast<juce::uint32> (juce::jmax (1, getTotalNumOutputChannels()));
    const auto maxBlock = static_cast<juce::uint32> (juce::jmax (1, samplesPerBlock));

    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, oversamplingFactorLog2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
        true /* max quality */, true /* integer latency */);
    oversampling->initProcessing (maxBlock);
    maxBlockSize = static_cast<int> (maxBlock);

    const auto latency = juce::roundToInt (oversampling->getLatencyInSamples());
    setLatencySamples (latency);

    dryWet.prepare ({ sampleRate, maxBlock, numChannels });
    dryWet.setMixingRule (juce::dsp::DryWetMixingRule::linear);
    dryWet.setWetLatency (static_cast<float> (latency));
    jassert (latency < 256); // must fit the DryWetMixer's delay line

    saturator.prepare (sampleRate * static_cast<double> (1 << oversamplingFactorLog2));
    tone.prepare (sampleRate);
    for (auto& v : vu)
        v.prepare (sampleRate);
    inputGain.prepare (sampleRate, analog::dsp::TapeSaturator::smoothingMs);
    makeup.prepare (sampleRate, analog::dsp::TapeSaturator::smoothingMs);
    outputGain.prepare (sampleRate, 20.0f);

    reset();
}

void ReelDriveProcessor::reset()
{
    updateSettings();
    saturator.snapToTargets();
    saturator.reset();
    tone.snapToTargets();
    tone.reset();
    for (auto& v : vu)
        v.reset();
    inputGain.snapToTarget();
    makeup.snapToTarget();
    outputGain.snapToTarget();
    if (oversampling != nullptr)
        oversampling->reset();
    dryWet.reset();
    for (size_t ch = 0; ch < 2; ++ch)
    {
        recordVu[ch].store (0.0f);
        recordPeak[ch].store (0.0f);
    }
}

void ReelDriveProcessor::updateSettings()
{
    const float inputDb = inputParam->load();
    const float bias = biasParam->load() * 0.01f;
    const float speed = static_cast<float> (juce::jlimit (0, 2, juce::roundToInt (speedParam->load())));

    saturator.setInputDb (inputDb);
    saturator.setBias (bias);
    saturator.setSpeed (speed);
    tone.setBias (bias);
    tone.setSpeed (speed);
    tone.setBump (bumpParam->load() * 0.01f);

    inputGain.setTarget (analog::dsp::dbToGain (inputDb));
    makeup.setTarget (autoGainParam->load() > 0.5f ? autoGainFor (inputDb, bias) : 1.0f);
    outputGain.setTarget (analog::dsp::dbToGain (outputParam->load()));
    dryWet.setWetMixProportion (mixParam->load() * 0.01f);
}

void ReelDriveProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels(), 2);
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    if (numChannels == 0 || oversampling == nullptr)
        return;

    updateSettings();

    std::array<float, 2> peak {};

    // Hosts may send blocks larger than announced (FL Studio does), so work in chunks
    // that fit the oversampling buffers.
    for (int start = 0; start < buffer.getNumSamples(); start += maxBlockSize)
    {
        const int n = juce::jmin (maxBlockSize, buffer.getNumSamples() - start);
        auto block = juce::dsp::AudioBlock<float> (buffer)
                         .getSubsetChannelBlock (0, static_cast<size_t> (numChannels))
                         .getSubBlock (static_cast<size_t> (start), static_cast<size_t> (n));

        dryWet.pushDrySamples (block);

        // Record level meters: the signal after the input knob, as it goes onto the tape.
        for (int i = 0; i < n; ++i)
        {
            const float g = inputGain.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto c = static_cast<size_t> (ch);
                const float x = g * block.getSample (juce::jmin (ch, numChannels - 1), i);
                peak[c] = juce::jmax (peak[c], std::abs (x));
                vu[c].processFrame (&x, 1);
            }
        }

        // The tape, oversampled.
        auto up = oversampling->processSamplesUp (block);
        std::array<float, 2> frame {};
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
                frame[ch] = up.getSample (static_cast<int> (ch), static_cast<int> (i));
            saturator.processFrame (frame.data(), numChannels);
            for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
                up.setSample (static_cast<int> (ch), static_cast<int> (i), frame[ch]);
        }
        oversampling->processSamplesDown (block);

        // Playback head and auto gain at the host rate.
        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                frame[static_cast<size_t> (ch)] = block.getSample (ch, i);
            tone.processFrame (frame.data(), numChannels);
            const float g = makeup.next();
            for (int ch = 0; ch < numChannels; ++ch)
                block.setSample (ch, i, g * frame[static_cast<size_t> (ch)]);
        }

        dryWet.mixWetSamples (block);

        for (int i = 0; i < n; ++i)
        {
            const float g = outputGain.next();
            for (int ch = 0; ch < numChannels; ++ch)
                block.getChannelPointer (static_cast<size_t> (ch))[i] *= g;
        }
    }

    for (size_t ch = 0; ch < 2; ++ch)
    {
        recordPeak[ch].store (peak[ch], std::memory_order_relaxed);
        recordVu[ch].store (vu[ch].getLevel(), std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* ReelDriveProcessor::createEditor()
{
    return new ReelDriveEditor (*this);
}

void ReelDriveProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ReelDriveProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            analog::plugin::replaceStateAndSync (state, juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReelDriveProcessor();
}
