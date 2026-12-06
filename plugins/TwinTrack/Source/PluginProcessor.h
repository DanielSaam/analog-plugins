#pragma once

#include <analog/dsp/Doubler.h>
#include <analog/dsp/LoudnessMeter.h>
#include <analog/dsp/VuBallistics.h>

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

/** TwinTrack: a vocal doubler for rap hooks, doubles and ad-libs.
    The lead (mono sum of the input) feeds two or four artificial double-tracks, each a few
    cents off pitch, a little late and drifting like a real second take (analog::dsp::Doubler),
    panned across the stereo field and filtered. The dry lead passes untouched (no latency);
    Mix blends the doubles in, Mono Check folds the output to mono to check the sum. */
class TwinTrackProcessor : public juce::AudioProcessor
{
public:
    TwinTrackProcessor();
    ~TwinTrackProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.15; } // the latest double

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    /** Applies a factory preset (call on the message thread). */
    void loadPreset (int index);

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** Level of the doubles (mono sum, VU ballistics, linear) and its peak in the last block. Any thread. */
    float getDoublesVu() const noexcept { return doublesVu.load (std::memory_order_relaxed); }
    float getDoublesPeak() const noexcept { return doublesPeak.load (std::memory_order_relaxed); }
    /** Phase correlation of the output, -1..+1 (+1 = mono). Any thread. */
    float getCorrelation() const noexcept { return correlation.load (std::memory_order_relaxed); }

    static constexpr float vuReferenceDb = -18.0f;

    /** Gains of the lead and the doubles for a Mix setting (0..1): the lead stays at full level
        up to the middle while the doubles come up, then the lead fades out (100 % = doubles only). */
    static float dryGainFor (float mix) noexcept { return juce::jlimit (0.0f, 1.0f, 2.0f * (1.0f - mix)); }
    static float wetGainFor (float mix) noexcept { return juce::jlimit (0.0f, 1.0f, 2.0f * mix); }

private:
    void updateSettings();

    juce::AudioProcessorValueTreeState state;

    std::atomic<float>* voicesParam = nullptr;
    std::atomic<float>* detuneParam = nullptr;
    std::atomic<float>* timeParam = nullptr;
    std::atomic<float>* driftParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::atomic<float>* monoParam = nullptr;

    analog::dsp::Doubler doubler;
    analog::dsp::Smoother dryGain, wetGain, outputGain, monoAmount;
    analog::dsp::VuBallistics vu;
    analog::dsp::CorrelationMeter correlationMeter;

    std::atomic<float> doublesVu { 0.0f }, doublesPeak { 0.0f }, correlation { 0.0f };
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TwinTrackProcessor)
};
