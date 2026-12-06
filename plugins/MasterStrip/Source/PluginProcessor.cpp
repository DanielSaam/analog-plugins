#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"

#include <analog/dsp/Math.h>
#include <analog/plugin/StateRestore.h>

namespace
{
template <size_t N>
float pick (const std::array<float, N>& values, const std::atomic<float>* choiceParam) noexcept
{
    const auto index = static_cast<size_t> (juce::jlimit (0, static_cast<int> (N) - 1, juce::roundToInt (choiceParam->load())));
    return values[index];
}

bool isOn (const std::atomic<float>* boolParam) noexcept { return boolParam->load() > 0.5f; }

constexpr auto vuReferenceProperty = "vuReference";
} // namespace

MasterStripProcessor::MasterStripProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "MasterStrip", masterstrip::params::createLayout())
{
    namespace id = masterstrip::params;
    const auto raw = [this] (const char* paramId) { return state.getRawParameterValue (paramId); };
    p.input = raw (id::input);
    p.tapeOn = raw (id::tapeOn);
    p.tapeDrive = raw (id::tapeDrive);
    p.eqOn = raw (id::eqOn);
    p.eqMode = raw (id::eqMode);
    p.lowFreq = raw (id::lowFreq);
    p.lowBoost = raw (id::lowBoost);
    p.lowAtten = raw (id::lowAtten);
    p.highFreq = raw (id::highFreq);
    p.highBoost = raw (id::highBoost);
    p.highAttenFreq = raw (id::highAttenFreq);
    p.highAtten = raw (id::highAtten);
    p.compOn = raw (id::compOn);
    p.compThreshold = raw (id::compThreshold);
    p.compRatio = raw (id::compRatio);
    p.compAttack = raw (id::compAttack);
    p.compRelease = raw (id::compRelease);
    p.compMakeup = raw (id::compMakeup);
    p.compScHpf = raw (id::compScHpf);
    p.compMix = raw (id::compMix);
    p.stereoOn = raw (id::stereoOn);
    p.width = raw (id::width);
    p.monoBass = raw (id::monoBass);
    p.limiterOn = raw (id::limiterOn);
    p.limitGain = raw (id::limitGain);
    p.ceiling = raw (id::ceiling);
    p.limitRelease = raw (id::limitRelease);
    p.clip = raw (id::clip);
}

bool MasterStripProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void MasterStripProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    numChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());
    const auto maxBlock = static_cast<juce::uint32> (juce::jmax (1, samplesPerBlock));
    maxBlockSize = static_cast<int> (maxBlock);

    const auto makeOversampling = [this, maxBlock]
    {
        auto os = std::make_unique<juce::dsp::Oversampling<float>> (static_cast<size_t> (numChannels), oversamplingFactorLog2,
                                                                    juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
                                                                    true /* max quality */, true /* integer latency */);
        os->initProcessing (maxBlock);
        return os;
    };
    tapeOversampling = makeOversampling();
    clipOversampling = makeOversampling();
    const double highRate = sampleRate * static_cast<double> (1 << oversamplingFactorLog2);

    tape.prepare (highRate);
    eq.prepare (sampleRate);
    compressor.prepare (sampleRate);
    sidechainFilter.prepare (sampleRate);
    lastScHpfIndex = -1;
    stereo.prepare (sampleRate);
    clipper.prepare (highRate);
    for (size_t k = 0; k < clipLowPass.size(); ++k)
    {
        // 4th-order Butterworth just below the base rate's Nyquist (20 kHz at 44.1 / 48 kHz).
        const float q[] { 0.5412f, 1.3066f };
        clipLowPass[k].prepare (highRate);
        clipLowPass[k].setParameters (analog::dsp::Svf::Type::lowPass, static_cast<float> (juce::jmin (20000.0, sampleRate * 0.42)), q[k]);
    }
    limiter.prepare (sampleRate);

    inputGain.prepare (sampleRate, 20.0f);
    makeupGain.prepare (sampleRate, 20.0f);
    compMix.prepare (sampleRate, 20.0f);
    limitGain.prepare (sampleRate, 20.0f);
    clipAmount.prepare (highRate, 10.0f);

    loudness.prepare (sampleRate);
    correlation.prepare (sampleRate);
    for (auto& v : vu)
        v.prepare (sampleRate);

    setLatencySamples (juce::roundToInt (tapeOversampling->getLatencyInSamples() + clipOversampling->getLatencyInSamples())
                       + limiter.getLatencySamples());

    reset();
}

void MasterStripProcessor::reset()
{
    updateSettings();
    for (auto* s : { &inputGain, &makeupGain, &compMix, &limitGain, &clipAmount })
        s->snapToTarget();

    if (tapeOversampling != nullptr)
    {
        tapeOversampling->reset();
        clipOversampling->reset();
    }
    tape.snapToTargets();
    tape.reset();
    eq.snapToTargets();
    eq.reset();
    compressor.reset();
    sidechainFilter.reset();
    stereo.snapToTargets();
    stereo.reset();
    for (auto& f : clipLowPass)
        f.reset();
    limiter.reset();

    loudness.reset();
    correlation.reset();
    truePeak.reset();
    for (auto& v : vu)
        v.reset();
    truePeakMax = 0.0f;
    resetRequested.store (false);

    for (auto& v : meters.vu)
        v.store (0.0f);
    for (auto& v : meters.peak)
        v.store (0.0f);
    meters.compGr.store (0.0f);
    meters.limiterGr.store (0.0f);
    meters.momentary.store (analog::dsp::LoudnessMeter::silenceLufs);
    meters.shortTerm.store (analog::dsp::LoudnessMeter::silenceLufs);
    meters.integrated.store (analog::dsp::LoudnessMeter::silenceLufs);
    meters.truePeakMax.store (-100.0f);
    meters.correlation.store (0.0f);
}

void MasterStripProcessor::updateSettings()
{
    using namespace masterstrip::params;
    using analog::dsp::dbToGain;

    inputGain.setTarget (dbToGain (p.input->load()));
    tape.setDrive (isOn (p.tapeOn) ? p.tapeDrive->load() * 0.01f : 0.0f);

    // EQ: out means all bands at 0, which the EQ glides to and then skips.
    analog::dsp::PassiveEq::Settings e;
    const bool eqIn = isOn (p.eqOn);
    e.mode = static_cast<analog::dsp::PassiveEq::Mode> (juce::jlimit (0, 2, juce::roundToInt (p.eqMode->load())));
    e.lowFrequency = pick (lowFreqValues, p.lowFreq);
    e.lowBoost = eqIn ? p.lowBoost->load() : 0.0f;
    e.lowAtten = eqIn ? p.lowAtten->load() : 0.0f;
    e.highFrequency = pick (highFreqValues, p.highFreq);
    e.highBoost = eqIn ? p.highBoost->load() : 0.0f;
    e.highAttenFrequency = pick (highAttenFreqValues, p.highAttenFreq);
    e.highAtten = eqIn ? p.highAtten->load() : 0.0f;
    eq.setSettings (e);

    // Glue compressor (the BusComp core).
    const auto releaseIndex = juce::roundToInt (p.compRelease->load());
    const bool autoRelease = releaseIndex >= static_cast<int> (releaseValuesMs.size());
    analog::dsp::CompressorSettings c;
    c.thresholdDb = p.compThreshold->load();
    c.ratio = pick (ratioValues, p.compRatio);
    c.kneeDb = compKneeDb;
    c.attackMs = pick (attackValuesMs, p.compAttack);
    c.releaseMs = autoRelease ? releaseValuesMs.back() : pick (releaseValuesMs, p.compRelease);
    c.autoRelease = autoRelease;
    compressor.setSettings (c);

    const int hpfIndex = juce::roundToInt (p.compScHpf->load());
    if (hpfIndex != lastScHpfIndex)
    {
        lastScHpfIndex = hpfIndex;
        const float hz = pick (scHpfValuesHz, p.compScHpf);
        sidechainFilterEnabled = hz > 0.0f;
        if (sidechainFilterEnabled)
            sidechainFilter.setParameters (analog::dsp::Svf::Type::highPass, hz, 0.7071f);
        sidechainFilter.reset();
    }

    const bool compIn = isOn (p.compOn);
    makeupGain.setTarget (p.compMakeup->load());
    compMix.setTarget (compIn ? p.compMix->load() * 0.01f : 0.0f);

    const bool stereoIn = isOn (p.stereoOn);
    stereo.setSettings ({ stereoIn ? p.width->load() * 0.01f : 1.0f, stereoIn ? pick (monoBassValuesHz, p.monoBass) : 0.0f });

    const bool limiterIn = isOn (p.limiterOn);
    limitGain.setTarget (limiterIn ? dbToGain (p.limitGain->load()) : 1.0f);
    clipAmount.setTarget (limiterIn && isOn (p.clip) ? 1.0f : 0.0f);
    clipper.setSettings ({ p.ceiling->load(), clipSoftness });
    limiter.setSettings ({ p.ceiling->load(), p.limitRelease->load(), limiterIn });
}

void MasterStripProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int channels = juce::jmin (buffer.getNumChannels(), numChannels);
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    if (resetRequested.exchange (false))
    {
        loudness.resetIntegrated();
        truePeakMax = 0.0f;
    }

    updateSettings();

    // Block meters (peaks) start fresh for every host block.
    blockPeak = { 0.0f, 0.0f };
    blockCompGr = blockLimiterGr = 0.0f;

    // Hosts may send blocks larger than announced (FL Studio does), so work in chunks
    // that fit the oversampling buffers.
    for (int start = 0; start < buffer.getNumSamples(); start += maxBlockSize)
    {
        const int n = juce::jmin (maxBlockSize, buffer.getNumSamples() - start);
        processChunk (juce::dsp::AudioBlock<float> (buffer)
                          .getSubsetChannelBlock (0, static_cast<size_t> (channels))
                          .getSubBlock (static_cast<size_t> (start), static_cast<size_t> (n)));
    }

    for (size_t ch = 0; ch < 2; ++ch)
    {
        const auto src = juce::jmin (ch, static_cast<size_t> (channels - 1));
        meters.vu[ch].store (vu[src].getLevel(), std::memory_order_relaxed);
        meters.peak[ch].store (blockPeak[src], std::memory_order_relaxed);
    }
    meters.compGr.store (isOn (p.compOn) ? blockCompGr : 0.0f, std::memory_order_relaxed);
    meters.limiterGr.store (blockLimiterGr, std::memory_order_relaxed);
    meters.momentary.store (loudness.getMomentaryLufs(), std::memory_order_relaxed);
    meters.shortTerm.store (loudness.getShortTermLufs(), std::memory_order_relaxed);
    meters.integrated.store (loudness.getIntegratedLufs(), std::memory_order_relaxed);
    meters.truePeakMax.store (analog::dsp::gainToDb (truePeakMax, -100.0f), std::memory_order_relaxed);
    meters.correlation.store (channels > 1 ? correlation.getCorrelation() : 1.0f, std::memory_order_relaxed);
}

void MasterStripProcessor::processChunk (juce::dsp::AudioBlock<float> block)
{
    using analog::dsp::dbToGain;
    const int n = static_cast<int> (block.getNumSamples());
    const int channels = static_cast<int> (block.getNumChannels());

    const auto readFrame = [channels] (const juce::dsp::AudioBlock<float>& b, size_t i, float* frame)
    {
        for (int ch = 0; ch < channels; ++ch)
            frame[ch] = b.getChannelPointer (static_cast<size_t> (ch))[i];
    };
    const auto writeFrame = [channels] (juce::dsp::AudioBlock<float>& b, size_t i, const float* frame)
    {
        for (int ch = 0; ch < channels; ++ch)
            b.getChannelPointer (static_cast<size_t> (ch))[i] = frame[ch];
    };

    // Input gain.
    for (int i = 0; i < n; ++i)
    {
        const float g = inputGain.next();
        for (int ch = 0; ch < channels; ++ch)
            block.getChannelPointer (static_cast<size_t> (ch))[i] *= g;
    }

    // Tape, 4x oversampled.
    {
        auto up = tapeOversampling->processSamplesUp (block);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            float frame[2] {};
            readFrame (up, i, frame);
            tape.processFrame (frame, channels);
            writeFrame (up, i, frame);
        }
        tapeOversampling->processSamplesDown (block);
    }

    // EQ, glue compressor, stereo and the push into the limiter, at the base rate.
    for (size_t i = 0; i < static_cast<size_t> (n); ++i)
    {
        float frame[2] {};
        readFrame (block, i, frame);

        eq.processFrame (frame, channels);

        // Linked detector after the sidechain high-pass. Dry and compressed signal only
        // differ by gain, so the parallel mix is a mix of two gains.
        float level = 0.0f;
        for (int ch = 0; ch < channels; ++ch)
            level = juce::jmax (level, std::abs (sidechainFilterEnabled ? sidechainFilter.processSample (ch, frame[ch]) : frame[ch]));
        const float grDb = compressor.processSample (level);
        blockCompGr = juce::jmax (blockCompGr, grDb);
        const float mix = compMix.next();
        const float compGain = (1.0f - mix) + mix * dbToGain (makeupGain.next() - grDb);

        if (channels == 2)
        {
            frame[0] *= compGain;
            frame[1] *= compGain;
            stereo.process (frame[0], frame[1]);
        }
        else
        {
            frame[0] *= compGain;
        }

        const float push = limitGain.next();
        for (int ch = 0; ch < channels; ++ch)
            frame[ch] *= push;

        writeFrame (block, i, frame);
    }

    // Clipper, 4x oversampled (crossfaded in, so the switch does not click).
    {
        auto up = clipOversampling->processSamplesUp (block);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            const float amount = clipAmount.next();
            if (amount <= 0.0f)
                continue;
            float frame[2] {}, clipped[2] {};
            readFrame (up, i, frame);
            readFrame (up, i, clipped);
            clipper.processFrame (clipped, channels);
            for (int ch = 0; ch < channels; ++ch)
            {
                // Only what the clipper adds is low-passed: its harmonics above ~20 kHz would
                // alias, and the true-peak detector after it could not see them reliably.
                float added = clipped[ch] - frame[ch];
                for (auto& f : clipLowPass)
                    added = f.processSample (ch, added);
                frame[ch] += amount * added;
            }
            writeFrame (up, i, frame);
        }
        clipOversampling->processSamplesDown (block);
    }

    // True-peak limiter, then the output meters.
    for (size_t i = 0; i < static_cast<size_t> (n); ++i)
    {
        float frame[2] {};
        readFrame (block, i, frame);
        blockLimiterGr = juce::jmax (blockLimiterGr, limiter.processFrame (frame, channels));
        writeFrame (block, i, frame);

        loudness.processFrame (frame, channels);
        truePeakMax = juce::jmax (truePeakMax, truePeak.processFrame (frame, channels));
        if (channels == 2)
            correlation.process (frame[0], frame[1]);
        for (int ch = 0; ch < channels; ++ch)
        {
            vu[static_cast<size_t> (ch)].processFrame (&frame[ch], 1);
            blockPeak[static_cast<size_t> (ch)] = juce::jmax (blockPeak[static_cast<size_t> (ch)], std::abs (frame[ch]));
        }
    }
}

juce::AudioProcessorEditor* MasterStripProcessor::createEditor()
{
    return new MasterStripEditor (*this);
}

void MasterStripProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty (vuReferenceProperty, vuReference.load(), nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void MasterStripProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasProperty (vuReferenceProperty))
                setVuReferenceIndex (static_cast<int> (tree.getProperty (vuReferenceProperty)));
            analog::plugin::replaceStateAndSync (state, tree);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MasterStripProcessor();
}
