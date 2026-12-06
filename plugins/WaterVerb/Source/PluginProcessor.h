#pragma once

#include <analog/dsp/PlateReverb.h>
#include <analog/dsp/VuBallistics.h>

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

class WaterVerbProcessor : public juce::AudioProcessor
{
public:
    WaterVerbProcessor();
    ~WaterVerbProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** Level into the tank (after the driver) with VU ballistics (linear), and its peak in the last block. Any thread. */
    float getDriveVu() const noexcept { return driveVu.load (std::memory_order_relaxed); }
    float getDrivePeak() const noexcept { return drivePeak.load (std::memory_order_relaxed); }

    static constexpr float vuReferenceDb = -18.0f; // 0 VU on the driver meter

private:
    void updateSettings();

    juce::AudioProcessorValueTreeState state;

    std::atomic<float>* typeParam = nullptr;
    std::atomic<float>* preDelayParam = nullptr;
    std::atomic<float>* decayParam = nullptr;
    std::atomic<float>* dampingParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* modulationParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* duckParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* outputParam = nullptr;

    analog::dsp::PlateReverb reverb;
    analog::dsp::Ducker ducker;
    analog::dsp::VuBallistics vu;
    analog::dsp::Smoother mixSmoother, outputSmoother;

    std::atomic<float> driveVu { 0.0f }, drivePeak { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaterVerbProcessor)
};
