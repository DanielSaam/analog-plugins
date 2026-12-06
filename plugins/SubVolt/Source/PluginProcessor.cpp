#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"
#include "Presets.h"

#include <analog/plugin/StateRestore.h>

struct SubVoltProcessor::Params
{
    explicit Params (juce::AudioProcessorValueTreeState& s)
    {
        namespace P = subvolt::params;
        const auto get = [&s] (const char* id) { return s.getRawParameterValue (id); };
        modeP = get (P::mode);
        glideP = get (P::glide);
        bendRangeP = get (P::bendRange);
        velFilterP = get (P::velFilter);
        velAmpP = get (P::velAmp);
        osc1WaveP = get (P::osc1Wave);
        osc1OctaveP = get (P::osc1Octave);
        osc1LevelP = get (P::osc1Level);
        osc2WaveP = get (P::osc2Wave);
        osc2OctaveP = get (P::osc2Octave);
        osc2SemiP = get (P::osc2Semi);
        osc2DetuneP = get (P::osc2Detune);
        osc2LevelP = get (P::osc2Level);
        subWaveP = get (P::subWave);
        subLevelP = get (P::subLevel);
        noiseP = get (P::noise);
        cutoffP = get (P::cutoff);
        resonanceP = get (P::resonance);
        driveP = get (P::drive);
        keyTrackP = get (P::keyTrack);
        envAmountP = get (P::envAmount);
        envPitchP = get (P::envPitch);
        filterAttackP = get (P::filterAttack);
        filterDecayP = get (P::filterDecay);
        filterSustainP = get (P::filterSustain);
        filterReleaseP = get (P::filterRelease);
        ampAttackP = get (P::ampAttack);
        ampDecayP = get (P::ampDecay);
        ampSustainP = get (P::ampSustain);
        ampReleaseP = get (P::ampRelease);
        lfoWaveP = get (P::lfoWave);
        lfoRateP = get (P::lfoRate);
        lfoSyncP = get (P::lfoSync);
        lfoDivisionP = get (P::lfoDivision);
        lfoPitchP = get (P::lfoPitch);
        lfoFilterP = get (P::lfoFilter);
        driftP = get (P::drift);
        tapeP = get (P::tape);
        chorusP = get (P::chorus);
        echoMixP = get (P::echoMix);
        echoTimeP = get (P::echoTime);
        echoFeedbackP = get (P::echoFeedback);
        outputP = get (P::output);
    }

    std::atomic<float>*modeP, *glideP, *bendRangeP, *velFilterP, *velAmpP, *osc1WaveP, *osc1OctaveP, *osc1LevelP, *osc2WaveP,
        *osc2OctaveP, *osc2SemiP, *osc2DetuneP, *osc2LevelP, *subWaveP, *subLevelP, *noiseP, *cutoffP, *resonanceP, *driveP,
        *keyTrackP, *envAmountP, *envPitchP, *filterAttackP, *filterDecayP, *filterSustainP, *filterReleaseP, *ampAttackP,
        *ampDecayP, *ampSustainP, *ampReleaseP, *lfoWaveP, *lfoRateP, *lfoSyncP, *lfoDivisionP, *lfoPitchP, *lfoFilterP, *driftP,
        *tapeP, *chorusP, *echoMixP, *echoTimeP, *echoFeedbackP, *outputP;
};

namespace
{
int indexOf (const std::atomic<float>* p, int count) { return juce::jlimit (0, count - 1, juce::roundToInt (p->load())); }
} // namespace

SubVoltProcessor::SubVoltProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "SubVolt", subvolt::params::createLayout()),
      p (std::make_unique<Params> (state))
{
    tapeSaturator.setSpeed (1.0f); // 15 ips
}

SubVoltProcessor::~SubVoltProcessor() = default;

bool SubVoltProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SubVoltProcessor::prepareToPlay (double sampleRate, int)
{
    const double osRate = sampleRate * static_cast<double> (1 << oversamplingFactorLog2);

    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        1, oversamplingFactorLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing (maxChunk);
    setLatencySamples (juce::roundToInt (oversampling->getLatencyInSamples()));
    monoBuffer.setSize (1, maxChunk, false, true, true);

    engine.prepare (osRate);
    tapeSaturator.prepare (osRate);
    chorus.prepare (sampleRate);
    echo.prepare (sampleRate, maxEchoMs, 2);
    tapeMix.prepare (osRate, 30.0f);
    tapeGain.prepare (osRate, 30.0f);
    echoMix.prepare (sampleRate, 30.0f);
    outputGain.prepare (sampleRate, 20.0f);
    vu.prepare (sampleRate);
    reset();
}

void SubVoltProcessor::reset()
{
    updateSettings (120.0);
    engine.reset();
    tapeSaturator.reset();
    chorus.reset();
    echo.reset();
    tapeMix.snapToTarget();
    tapeGain.snapToTarget();
    echoMix.snapToTarget();
    outputGain.snapToTarget();
    vu.reset();
    if (oversampling != nullptr)
        oversampling->reset();
    outputVu.store (0.0f);
    outputPeak.store (0.0f);
    activeVoices.store (0);
}

void SubVoltProcessor::updateSettings (double bpm)
{
    using Osc = analog::dsp::SynthOscillator::Wave;
    using Lfo = analog::dsp::SynthLfo::Wave;
    constexpr Osc oscWaves[] { Osc::saw, Osc::square, Osc::triangle, Osc::sine };
    constexpr Lfo lfoWaves[] { Lfo::sine, Lfo::triangle, Lfo::saw, Lfo::square, Lfo::sampleHold };
    const auto pct = [] (const std::atomic<float>* v) { return v->load() * 0.01f; };

    auto& s = settings;
    s.mono = p->modeP->load() > 0.5f;
    s.glideMs = p->glideP->load();
    s.bendRange = p->bendRangeP->load();
    s.velocityToFilter = pct (p->velFilterP);
    s.velocityToAmp = pct (p->velAmpP);

    s.osc1Wave = oscWaves[indexOf (p->osc1WaveP, 4)];
    s.osc1Octave = juce::roundToInt (p->osc1OctaveP->load());
    s.osc1Level = pct (p->osc1LevelP);
    s.osc2Wave = oscWaves[indexOf (p->osc2WaveP, 4)];
    s.osc2Octave = juce::roundToInt (p->osc2OctaveP->load());
    s.osc2Semi = juce::roundToInt (p->osc2SemiP->load());
    s.osc2DetuneCents = p->osc2DetuneP->load();
    s.osc2Level = pct (p->osc2LevelP);
    s.subSquare = p->subWaveP->load() > 0.5f;
    s.subLevel = pct (p->subLevelP);
    s.noiseLevel = pct (p->noiseP);

    s.cutoffHz = p->cutoffP->load();
    s.resonance = pct (p->resonanceP);
    s.drive = pct (p->driveP);
    s.keyTrack = pct (p->keyTrackP);
    s.envAmount = pct (p->envAmountP);
    s.envPitch = p->envPitchP->load();
    s.filterAttackMs = p->filterAttackP->load();
    s.filterDecayMs = p->filterDecayP->load();
    s.filterSustain = pct (p->filterSustainP);
    s.filterReleaseMs = p->filterReleaseP->load();
    s.ampAttackMs = p->ampAttackP->load();
    s.ampDecayMs = p->ampDecayP->load();
    s.ampSustain = pct (p->ampSustainP);
    s.ampReleaseMs = p->ampReleaseP->load();

    s.lfoWave = lfoWaves[indexOf (p->lfoWaveP, 5)];
    const bool sync = p->lfoSyncP->load() > 0.5f;
    const double beats = subvolt::params::lfoDivisionBeats[static_cast<size_t> (indexOf (p->lfoDivisionP, 14))];
    s.lfoRateHz = sync ? static_cast<float> (bpm / 60.0 / beats) : p->lfoRateP->load();
    s.lfoPitch = p->lfoPitchP->load();
    s.lfoFilter = pct (p->lfoFilterP);
    s.drift = pct (p->driftP);
    engine.setSettings (s);

    const float tapeAmount = pct (p->tapeP);
    tapeGain.setTarget (analog::dsp::dbToGain (maxTapeDriveDb * tapeAmount));
    tapeMix.setTarget (juce::jmin (1.0f, 5.0f * tapeAmount));
    chorus.setAmount (pct (p->chorusP));

    analog::dsp::TapeDelaySettings e;
    const double echoBeats = subvolt::params::echoTimeBeats[static_cast<size_t> (indexOf (p->echoTimeP, 8))];
    e.delayMs = juce::jmin (maxEchoMs, static_cast<float> (echoBeats * 60000.0 / bpm));
    e.feedback = pct (p->echoFeedbackP);
    e.pingPong = true;
    e.lowCutHz = 150.0f;
    e.highCutHz = 5500.0f;
    e.drive = 0.25f;
    e.wow = 0.15f;
    e.flutter = 0.1f;
    echo.setSettings (e);
    echoMix.setTarget (pct (p->echoMixP));
    outputGain.setTarget (analog::dsp::dbToGain (p->outputP->load()));
}

void SubVoltProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())
        engine.setPitchBend (static_cast<float> (m.getPitchWheelValue() - 8192) / 8191.0f);
    else if (m.isAllNotesOff())
        engine.allNotesOff();
    else if (m.isAllSoundOff())
        engine.allSoundOff();
    else if (m.isResetAllControllers())
    {
        engine.setPitchBend (0.0f);
        engine.setModWheel (0.0f);
        engine.setSustainPedal (false);
    }
    else if (m.isController() && m.getControllerNumber() == 1)
        engine.setModWheel (static_cast<float> (m.getControllerValue()) / 127.0f);
    else if (m.isSustainPedalOn())
        engine.setSustainPedal (true);
    else if (m.isSustainPedalOff())
        engine.setSustainPedal (false);
}

void SubVoltProcessor::renderChunk (float* left, float* right, int numSamples, const juce::MidiBuffer& midi,
                                    juce::MidiBufferIterator& it, int chunkStart)
{
    // Voices and tape at 2x: an empty block goes up, the voices write into it, it comes down.
    monoBuffer.clear (0, 0, numSamples);
    juce::dsp::AudioBlock<float> block (monoBuffer);
    auto sub = block.getSubBlock (0, static_cast<size_t> (numSamples));
    auto up = oversampling->processSamplesUp (sub);
    auto* u = up.getChannelPointer (0);
    const int factor = 1 << oversamplingFactorLog2;

    for (int j = 0; j < numSamples * factor; ++j)
    {
        // MIDI events land on the first oversampled sample of their host sample.
        if ((j % factor) == 0)
            for (; it != midi.cend() && (*it).samplePosition <= chunkStart + j / factor; ++it)
                handleMidi ((*it).getMessage());

        const float x = engine.renderSample();
        const float g = tapeGain.next();
        const float mix = tapeMix.next();
        float frame = x * g;
        tapeSaturator.processFrame (&frame, 1);
        u[j] = x + mix * (frame / g - x);
    }
    oversampling->processSamplesDown (sub);

    const auto* mono = monoBuffer.getReadPointer (0);
    float peak = outputPeak.load (std::memory_order_relaxed);
    for (int i = 0; i < numSamples; ++i)
    {
        float l = 0.0f, r = 0.0f;
        chorus.process (mono[i], l, r);

        const float in[] { l, r };
        float wet[] { 0.0f, 0.0f };
        echo.processFrame (in, wet);
        const float e = echoMix.next(), g = outputGain.next();
        l = g * (l + e * wet[0]);
        r = g * (r + e * wet[1]);

        const float frame[] { l, r };
        vu.processFrame (frame, 2);
        peak = juce::jmax (peak, std::abs (l), std::abs (r));

        if (right != nullptr)
        {
            left[i] = l;
            right[i] = r;
        }
        else
        {
            left[i] = 0.5f * (l + r);
        }
    }
    outputPeak.store (peak, std::memory_order_relaxed);
}

void SubVoltProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numOut = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    for (int ch = numOut; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
    if (numOut == 0 || oversampling == nullptr)
    {
        buffer.clear();
        return;
    }

    double bpm = 120.0;
    std::optional<double> ppq;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            if (const auto hostBpm = position->getBpm(); hostBpm.hasValue() && *hostBpm > 1.0)
                bpm = *hostBpm;
            if (position->getIsPlaying())
                if (const auto pos = position->getPpqPosition(); pos.hasValue())
                    ppq = *pos;
        }

    updateSettings (bpm);

    // Tempo-synced LFO: locked to the song position while the host plays.
    if (ppq.has_value() && p->lfoSyncP->load() > 0.5f)
    {
        const double beats = subvolt::params::lfoDivisionBeats[static_cast<size_t> (indexOf (p->lfoDivisionP, 14))];
        engine.getLfo().setPhase (*ppq / beats);
    }

    auto* left = buffer.getWritePointer (0);
    auto* right = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    outputPeak.store (0.0f, std::memory_order_relaxed);

    auto it = midi.cbegin();
    for (int start = 0; start < buffer.getNumSamples(); start += maxChunk)
    {
        const int n = juce::jmin (maxChunk, buffer.getNumSamples() - start);
        renderChunk (left + start, right != nullptr ? right + start : nullptr, n, midi, it, start);
    }
    // Events at or past the end of the block (a host may send them): play them now.
    for (; it != midi.cend(); ++it)
        handleMidi ((*it).getMessage());

    outputVu.store (vu.getLevel(), std::memory_order_relaxed);
    activeVoices.store (engine.getNumActiveVoices(), std::memory_order_relaxed);
}

int SubVoltProcessor::getNumPrograms()
{
    return static_cast<int> (subvolt::presets::all().size());
}

const juce::String SubVoltProcessor::getProgramName (int i)
{
    const auto& list = subvolt::presets::all();
    return juce::isPositiveAndBelow (i, static_cast<int> (list.size())) ? list[static_cast<size_t> (i)].name : "";
}

void SubVoltProcessor::setCurrentProgram (int i)
{
    // Hosts re-send the current program when restoring a session; only a real
    // change may overwrite the user's settings.
    if (i != currentProgram)
        loadPreset (i);
}

void SubVoltProcessor::loadPreset (int i)
{
    const auto& list = subvolt::presets::all();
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

juce::AudioProcessorEditor* SubVoltProcessor::createEditor()
{
    return new SubVoltEditor (*this);
}

void SubVoltProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("program", currentProgram, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void SubVoltProcessor::setStateInformation (const void* data, int sizeInBytes)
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
    return new SubVoltProcessor();
}
