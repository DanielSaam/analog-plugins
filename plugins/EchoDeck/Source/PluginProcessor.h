#pragma once

#include <analog/dsp/TapeDelay.h>
#include <analog/dsp/VuBallistics.h>

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

class EchoDeckProcessor : public juce::AudioProcessor
{
public:
    EchoDeckProcessor();
    ~EchoDeckProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** Delay time in ms the current settings ask for (tempo-synced or free). */
    float getTargetDelayMs() const noexcept { return targetDelayMs.load (std::memory_order_relaxed); }

    /** Record level with VU ballistics (linear) and the record peak of the last block. Any thread. */
    float getTapeVu() const noexcept { return tapeVu.load (std::memory_order_relaxed); }
    float getTapePeak() const noexcept { return tapePeak.load (std::memory_order_relaxed); }

    static constexpr float vuReferenceDb = -18.0f; // 0 VU on the tape meter

    /** Tempo used for sync when the host does not report one. */
    static constexpr double fallbackBpm = 120.0;

private:
    void updateSettings();

    juce::AudioProcessorValueTreeState state;

    std::atomic<float>* timeParam = nullptr;
    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* feedbackParam = nullptr;
    std::atomic<float>* pingPongParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* wowParam = nullptr;
    std::atomic<float>* flutterParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* duckParam = nullptr;
    std::atomic<float>* sendParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* outputParam = nullptr;

    analog::dsp::TapeDelay delay;
    analog::dsp::Ducker ducker;
    analog::dsp::VuBallistics vu;
    analog::dsp::Smoother mixSmoother, outputSmoother;
    double bpm = fallbackBpm;

    std::atomic<float> targetDelayMs { 0.0f };
    std::atomic<float> tapeVu { 0.0f }, tapePeak { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EchoDeckProcessor)
};
