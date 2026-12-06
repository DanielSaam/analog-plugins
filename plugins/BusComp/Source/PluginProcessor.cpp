#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"

#include <analog/plugin/StateRestore.h>

#include <analog/dsp/Math.h>

namespace
{
template <size_t N>
float pick (const std::array<float, N>& values, const std::atomic<float>* choiceParam) noexcept
{
    const auto index = static_cast<size_t> (juce::jlimit (0, static_cast<int> (N) - 1, juce::roundToInt (choiceParam->load())));
    return values[index];
}
} // namespace

BusCompProcessor::BusCompProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "BusComp", buscomp::params::createLayout())
{
    using namespace buscomp;
    thresholdParam = state.getRawParameterValue (params::threshold);
    ratioParam = state.getRawParameterValue (params::ratio);
    attackParam = state.getRawParameterValue (params::attack);
    releaseParam = state.getRawParameterValue (params::release);
    makeupParam = state.getRawParameterValue (params::makeup);
    hpfParam = state.getRawParameterValue (params::sidechainHpf);
    driveParam = state.getRawParameterValue (params::drive);
    mixParam = state.getRawParameterValue (params::mix);
}

bool BusCompProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void BusCompProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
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

    compressor.prepare (sampleRate);
    sidechainFilter.prepare (sampleRate);
    saturation.setDrive (driveParam->load() * 0.01f);
    saturation.prepare (sampleRate * static_cast<double> (1 << oversamplingFactorLog2));

    makeupDb.reset (sampleRate, 0.03);
    makeupDb.setCurrentAndTargetValue (makeupParam->load());

    lastHpfIndex = -1;
    updateDspSettings();
    dryWet.reset();
    oversampling->reset();
}

void BusCompProcessor::updateDspSettings()
{
    using namespace buscomp::params;

    const auto releaseIndex = juce::roundToInt (releaseParam->load());
    const bool autoRelease = releaseIndex >= static_cast<int> (releaseValuesMs.size());

    analog::dsp::CompressorSettings settings;
    settings.thresholdDb = thresholdParam->load();
    settings.ratio = pick (ratioValues, ratioParam);
    settings.kneeDb = kneeDb;
    settings.attackMs = pick (attackValuesMs, attackParam);
    settings.releaseMs = autoRelease ? releaseValuesMs.back() : pick (releaseValuesMs, releaseParam);
    settings.autoRelease = autoRelease;
    compressor.setSettings (settings);

    const auto hpfIndex = juce::roundToInt (hpfParam->load());
    if (hpfIndex != lastHpfIndex)
    {
        lastHpfIndex = hpfIndex;
        const float hz = pick (hpfValuesHz, hpfParam);
        sidechainFilterEnabled = hz > 0.0f;
        if (sidechainFilterEnabled)
            sidechainFilter.setParameters (analog::dsp::Svf::Type::highPass, hz, 0.7071f);
        sidechainFilter.reset();
    }

    saturation.setDrive (driveParam->load() * 0.01f);
    makeupDb.setTargetValue (makeupParam->load());
    dryWet.setWetMixProportion (mixParam->load() * 0.01f);
}

void BusCompProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels());
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    updateDspSettings();

    // Hosts may send blocks larger than announced (FL Studio does), so work in chunks
    // that fit the oversampling buffers.
    const int maxChunk = maxBlockSize;
    float peakGr = 0.0f;

    for (int start = 0; start < buffer.getNumSamples(); start += maxChunk)
    {
        const int n = juce::jmin (maxChunk, buffer.getNumSamples() - start);
        juce::dsp::AudioBlock<float> block = juce::dsp::AudioBlock<float> (buffer)
                                                 .getSubsetChannelBlock (0, static_cast<size_t> (numChannels))
                                                 .getSubBlock (static_cast<size_t> (start), static_cast<size_t> (n));

        dryWet.pushDrySamples (block);

        // Compressor: linked stereo detector (max of both channels after the sidechain HPF).
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            float level = 0.0f;
            for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
            {
                float sc = block.getSample (static_cast<int> (ch), static_cast<int> (i));
                if (sidechainFilterEnabled)
                    sc = sidechainFilter.processSample (static_cast<int> (ch), sc);
                level = juce::jmax (level, std::abs (sc));
            }

            const float grDb = compressor.processSample (level);
            peakGr = juce::jmax (peakGr, grDb);

            const float gain = analog::dsp::dbToGain (makeupDb.getNextValue() - grDb);
            for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
                block.getChannelPointer (ch)[i] *= gain;
        }

        // Output stage colour, oversampled.
        auto upsampled = oversampling->processSamplesUp (block);
        for (size_t i = 0; i < upsampled.getNumSamples(); ++i)
        {
            saturation.tick();
            for (size_t ch = 0; ch < upsampled.getNumChannels(); ++ch)
            {
                auto* data = upsampled.getChannelPointer (ch);
                data[i] = saturation.processSample (static_cast<int> (ch), data[i]);
            }
        }
        oversampling->processSamplesDown (block);

        dryWet.mixWetSamples (block);
    }

    // The meter applies its own ballistics, so the latest block peak is all it needs.
    meterGainReductionDb.store (peakGr, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* BusCompProcessor::createEditor()
{
    return new BusCompEditor (*this);
}

void BusCompProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void BusCompProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            analog::plugin::replaceStateAndSync (state, juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BusCompProcessor();
}
