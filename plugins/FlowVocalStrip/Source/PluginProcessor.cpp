#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"
#include "Presets.h"

#include <analog/plugin/StateRestore.h>

namespace
{
constexpr float moduleFadeMs = 15.0f;
constexpr float eqMoveFadeMs = 20.0f;

bool isOn (const std::atomic<float>* param) noexcept { return param->load() > 0.5f; }

int index (const std::atomic<float>* param) noexcept { return juce::roundToInt (param->load()); }

void storePeak (std::atomic<float>& meter, float value) noexcept { meter.store (value, std::memory_order_relaxed); }
} // namespace

FlowVocalStripProcessor::FlowVocalStripProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "FlowVocalStrip", flow::params::createLayout())
{
    using namespace flow::params;
    auto get = [this] (const char* id) { return state.getRawParameterValue (id); };

    p.preOn = get (preOn); p.preGain = get (preGain); p.prePhase = get (prePhase);
    p.preHpf = get (preHpf); p.preCharacter = get (preCharacter); p.preDrive = get (preDrive);
    p.gateOn = get (gateOn); p.gateThreshold = get (gateThreshold); p.gateRange = get (gateRange);
    p.gateRelease = get (gateRelease); p.gateExpander = get (gateExpander);
    p.eqOn = get (eqOn); p.eqPost = get (eqPost);
    p.lfGain = get (lfGain); p.lfFreq = get (lfFreq);
    p.lmfGain = get (lmfGain); p.lmfFreq = get (lmfFreq); p.lmfQ = get (lmfQ);
    p.hmfGain = get (hmfGain); p.hmfFreq = get (hmfFreq); p.hmfQ = get (hmfQ);
    p.hfGain = get (hfGain); p.hfFreq = get (hfFreq);
    p.fetOn = get (fetOn); p.fetInput = get (fetInput); p.fetOutput = get (fetOutput);
    p.fetAttack = get (fetAttack); p.fetRelease = get (fetRelease); p.fetRatio = get (fetRatio);
    p.optoOn = get (optoOn); p.optoPeak = get (optoPeak); p.optoGain = get (optoGain);
    p.deOn = get (deOn); p.deFreq = get (deFreq); p.deThreshold = get (deThreshold); p.deListen = get (deListen);
    p.outGain = get (outGain); p.dynMix = get (dynMix);
    p.clipOn = get (clipOn); p.clipCeiling = get (clipCeiling); p.clipSoft = get (clipSoft);
}

bool FlowVocalStripProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void FlowVocalStripProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = static_cast<size_t> (juce::jlimit (1, 2, getTotalNumOutputChannels()));
    maxBlockSize = juce::jmax (1, samplesPerBlock);

    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, oversamplingFactorLog2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampling->initProcessing (static_cast<size_t> (maxBlockSize));
    setLatencySamples (juce::roundToInt (oversampling->getLatencyInSamples()));

    const double osRate = sampleRate * static_cast<double> (1 << oversamplingFactorLog2);

    updateSettings();
    preamp.prepare (osRate);
    gate.prepare (osRate);
    clipper.prepare (osRate);
    eq.prepare (osRate);
    fet.prepare (osRate);
    opto.prepare (osRate);
    deEsser.prepare (osRate);
    outputVu.prepare (sampleRate);

    for (auto* s : { &preMix, &gateMix, &eqMix, &fetMix, &optoMix, &deMix, &clipMix, &parallelMix })
        s->prepare (osRate, moduleFadeMs);
    outputGain.prepare (osRate, 20.0f);
    eqMoveStep = static_cast<float> (1000.0 / (eqMoveFadeMs * osRate));

    updateSettings();
    for (auto* s : { &preMix, &gateMix, &eqMix, &fetMix, &optoMix, &deMix, &clipMix, &parallelMix, &outputGain })
        s->snapToTarget();
    gate.reset();

    eqPostActive = isOn (p.eqPost);
    eqMovePosition = 1.0f;
    eqMoveDirection = 0;
    oversampling->reset();
}

void FlowVocalStripProcessor::updateSettings()
{
    using namespace flow::params;
    using analog::dsp::dbToGain;

    analog::dsp::Preamp::Settings pre;
    pre.gainDb = p.preGain->load();
    pre.invertPolarity = isOn (p.prePhase);
    pre.hpfHz = hpfValuesHz[static_cast<size_t> (juce::jlimit (0, static_cast<int> (hpfValuesHz.size()) - 1, index (p.preHpf)))];
    pre.character = static_cast<analog::dsp::Preamp::Character> (juce::jlimit (0, 2, index (p.preCharacter)));
    pre.drive = p.preDrive->load() * 0.01f;
    preamp.setSettings (pre);

    gate.setSettings ({ p.gateThreshold->load(), p.gateRange->load(), p.gateRelease->load(), isOn (p.gateExpander) });
    clipper.setSettings ({ p.clipCeiling->load(), p.clipSoft->load() * 0.01f });

    analog::dsp::ConsoleEq::Settings e;
    e[analog::dsp::ConsoleEq::lf] = { p.lfFreq->load(), p.lfGain->load(), 0.7071f };
    e[analog::dsp::ConsoleEq::lmf] = { p.lmfFreq->load(), p.lmfGain->load(), p.lmfQ->load() };
    e[analog::dsp::ConsoleEq::hmf] = { p.hmfFreq->load(), p.hmfGain->load(), p.hmfQ->load() };
    e[analog::dsp::ConsoleEq::hf] = { p.hfFreq->load(), p.hfGain->load(), 0.7071f };
    eq.setSettings (e);

    analog::dsp::FetCompressor::Settings f;
    f.inputDb = p.fetInput->load();
    f.outputDb = p.fetOutput->load();
    f.attackMs = p.fetAttack->load();
    f.releaseMs = p.fetRelease->load();
    const int ratioIndex = juce::jlimit (0, static_cast<int> (fetRatioValues.size()), index (p.fetRatio));
    f.smash = ratioIndex == static_cast<int> (fetRatioValues.size());
    f.ratio = fetRatioValues[static_cast<size_t> (juce::jmin (ratioIndex, static_cast<int> (fetRatioValues.size()) - 1))];
    fet.setSettings (f);

    opto.setSettings ({ p.optoPeak->load(), p.optoGain->load() });
    deEsser.setSettings ({ p.deFreq->load(), p.deThreshold->load(), isOn (p.deListen) });

    preMix.setTarget (isOn (p.preOn) ? 1.0f : 0.0f);
    gateMix.setTarget (isOn (p.gateOn) ? 1.0f : 0.0f);
    clipMix.setTarget (isOn (p.clipOn) ? 1.0f : 0.0f);
    parallelMix.setTarget (juce::jlimit (0.0f, 1.0f, p.dynMix->load() * 0.01f));
    eqMix.setTarget (isOn (p.eqOn) ? 1.0f : 0.0f);
    fetMix.setTarget (isOn (p.fetOn) ? 1.0f : 0.0f);
    optoMix.setTarget (isOn (p.optoOn) ? 1.0f : 0.0f);
    // Listen must work even when the de-esser is switched out.
    deMix.setTarget (isOn (p.deOn) || isOn (p.deListen) ? 1.0f : 0.0f);
    outputGain.setTarget (dbToGain (p.outGain->load()));

    // EQ position change: fade out first, switch at silence (see processFrame).
    if (isOn (p.eqPost) != eqPostActive)
        eqMoveDirection = -1;
}

void FlowVocalStripProcessor::processEq (float* frame, int numChannels) noexcept
{
    const float w = eqMix.getCurrent();
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float y = eq.processSample (ch, frame[ch]);
        frame[ch] += w * (y - frame[ch]);
    }
}

void FlowVocalStripProcessor::processFrame (float* frame, int numChannels) noexcept
{
    // Mixes a processed copy back in with the module's crossfade weight.
    auto blend = [numChannels] (float* dry, const float* wet, float w)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            dry[ch] += w * (wet[ch] - dry[ch]);
    };

    float wet[2] {};

    // Preamp
    preamp.tick();
    {
        const float w = preMix.next();
        for (int ch = 0; ch < numChannels; ++ch)
            wet[ch] = preamp.processSample (ch, frame[ch]);
        blend (frame, wet, w);
    }

    // Gate
    {
        const float w = gateMix.next();
        std::copy (frame, frame + numChannels, wet);
        const float gr = gate.processFrame (wet, numChannels);
        blend (frame, wet, w);
        blockGateGr = juce::jmax (blockGateGr, w * gr);
    }

    eq.tick();
    eqMix.next();
    if (! eqPostActive)
        processEq (frame, numChannels);

    // Dynamics, mixed in parallel with their own input.
    float dry[2] {};
    std::copy (frame, frame + numChannels, dry);

    // FET
    {
        const float w = fetMix.next();
        std::copy (frame, frame + numChannels, wet);
        const float gr = fet.processFrame (wet, numChannels);
        blend (frame, wet, w);
        blockFetGr = juce::jmax (blockFetGr, w * gr);
    }

    // Opto
    {
        const float w = optoMix.next();
        std::copy (frame, frame + numChannels, wet);
        const float gr = opto.processFrame (wet, numChannels);
        blend (frame, wet, w);
        blockOptoGr = juce::jmax (blockOptoGr, w * gr);
    }

    {
        const float m = parallelMix.next();
        for (int ch = 0; ch < numChannels; ++ch)
            frame[ch] = dry[ch] + m * (frame[ch] - dry[ch]);
    }

    if (eqPostActive)
        processEq (frame, numChannels);

    // De-esser
    {
        const float w = deMix.next();
        std::copy (frame, frame + numChannels, wet);
        const float gr = deEsser.processFrame (wet, numChannels);
        blend (frame, wet, w);
        blockDeGr = juce::jmax (blockDeGr, w * gr);
    }

    // Output gain and EQ-move fade.
    float fade = 1.0f;
    if (eqMoveDirection != 0)
    {
        eqMovePosition += static_cast<float> (eqMoveDirection) * eqMoveStep;
        if (eqMovePosition <= 0.0f)
        {
            eqMovePosition = 0.0f;
            eqPostActive = isOn (p.eqPost);
            eq.reset();
            eqMoveDirection = 1;
        }
        else if (eqMovePosition >= 1.0f)
        {
            eqMovePosition = 1.0f;
            eqMoveDirection = 0;
        }
        fade = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * eqMovePosition);
    }

    const float out = outputGain.next() * fade;
    for (int ch = 0; ch < numChannels; ++ch)
        frame[ch] *= out;

    // Clipper after the fader, so the fader drives into it.
    {
        const float w = clipMix.next();
        std::copy (frame, frame + numChannels, wet);
        const float gr = clipper.processFrame (wet, numChannels);
        blend (frame, wet, w);
        blockClipGr = juce::jmax (blockClipGr, w * gr);
    }
}

void FlowVocalStripProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    const int numChannels = juce::jmin (2, buffer.getNumChannels(), getTotalNumOutputChannels());
    if (numChannels <= 0 || oversampling == nullptr)
        return;

    updateSettings();

    float inPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        inPeak = juce::jmax (inPeak, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));

    blockFetGr = blockOptoGr = blockDeGr = blockGateGr = blockClipGr = 0.0f;

    // Hosts may send more samples than announced: process in chunks.
    for (int start = 0; start < buffer.getNumSamples(); start += maxBlockSize)
    {
        const int n = juce::jmin (maxBlockSize, buffer.getNumSamples() - start);
        auto block = juce::dsp::AudioBlock<float> (buffer)
                         .getSubsetChannelBlock (0, static_cast<size_t> (numChannels))
                         .getSubBlock (static_cast<size_t> (start), static_cast<size_t> (n));

        auto up = oversampling->processSamplesUp (block);
        float* channels[2] { up.getChannelPointer (0), numChannels > 1 ? up.getChannelPointer (1) : nullptr };

        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            float frame[2] {};
            for (int ch = 0; ch < numChannels; ++ch)
                frame[ch] = channels[ch][i];

            processFrame (frame, numChannels);

            for (int ch = 0; ch < numChannels; ++ch)
                channels[ch][i] = frame[ch];
        }

        oversampling->processSamplesDown (block);

        for (int i = 0; i < n; ++i)
        {
            float frame[2] {};
            for (int ch = 0; ch < numChannels; ++ch)
                frame[ch] = buffer.getSample (ch, start + i);
            outputVu.processFrame (frame, numChannels);
        }
    }

    float outPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        outPeak = juce::jmax (outPeak, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));

    storePeak (meters.inputPeak, inPeak);
    storePeak (meters.outputPeak, outPeak);
    storePeak (meters.fetGr, blockFetGr);
    storePeak (meters.optoGr, blockOptoGr);
    storePeak (meters.deEssGr, blockDeGr);
    storePeak (meters.gateGr, blockGateGr);
    storePeak (meters.clipGr, blockClipGr);
    storePeak (meters.outputVu, outputVu.getLevel());
}

int FlowVocalStripProcessor::getNumPrograms()
{
    return static_cast<int> (flow::presets::all().size());
}

const juce::String FlowVocalStripProcessor::getProgramName (int i)
{
    const auto& list = flow::presets::all();
    return juce::isPositiveAndBelow (i, static_cast<int> (list.size())) ? list[static_cast<size_t> (i)].name : "";
}

void FlowVocalStripProcessor::setCurrentProgram (int i)
{
    // Hosts re-send the current program when restoring a session; only a real
    // change may overwrite the user's settings.
    if (i != currentProgram)
        loadPreset (i);
}

void FlowVocalStripProcessor::loadPreset (int i)
{
    const auto& list = flow::presets::all();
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

juce::AudioProcessorEditor* FlowVocalStripProcessor::createEditor()
{
    return new FlowVocalStripEditor (*this);
}

void FlowVocalStripProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("program", currentProgram, nullptr);
    tree.setProperty ("vuRef", getVuReferenceIndex(), nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void FlowVocalStripProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            setVuReferenceIndex (tree.getProperty ("vuRef", 0));
            analog::plugin::replaceStateAndSync (state, tree);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FlowVocalStripProcessor();
}
