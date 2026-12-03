#pragma once

#include <analog/dsp/Compressor.h>
#include <analog/dsp/Saturation.h>
#include <analog/dsp/Svf.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>

class BusCompProcessor : public juce::AudioProcessor
{
public:
    BusCompProcessor();
    ~BusCompProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** Peak gain reduction (dB, >= 0) of the most recent audio block. Safe to call from any thread. */
    float getGainReductionDb() const noexcept { return meterGainReductionDb.load (std::memory_order_relaxed); }

private:
    void updateDspSettings();

    juce::AudioProcessorValueTreeState state;

    // Cached raw parameter pointers (lock-free reads on the audio thread).
    std::atomic<float>* thresholdParam = nullptr;
    std::atomic<float>* ratioParam = nullptr;
    std::atomic<float>* attackParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* makeupParam = nullptr;
    std::atomic<float>* hpfParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* mixParam = nullptr;

    analog::dsp::Compressor compressor;
    analog::dsp::Svf sidechainFilter;
    analog::dsp::Saturation saturation;
    bool sidechainFilterEnabled = false;
    int maxBlockSize = 0;
    int lastHpfIndex = -1;

    // 4x oversampling for the saturation stage (integer latency, reported to the host).
    static constexpr int oversamplingFactorLog2 = 2;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::dsp::DryWetMixer<float> dryWet { 256 };
    juce::SmoothedValue<float> makeupDb;

    std::atomic<float> meterGainReductionDb { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BusCompProcessor)
};
