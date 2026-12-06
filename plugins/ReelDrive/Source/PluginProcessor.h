#pragma once

#include <analog/dsp/TapeMachine.h>
#include <analog/dsp/VuBallistics.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>

/** ReelDrive: a tape machine for buses, drums, 808s and vocals.
    Input -> tape saturation (4x oversampled, with record/playback emphasis) -> playback
    colour (head bump, gap loss, bias tilt) -> auto gain -> mix against the dry signal -> output. */
class ReelDriveProcessor : public juce::AudioProcessor
{
public:
    ReelDriveProcessor();
    ~ReelDriveProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** Record level (after the input knob) per channel with VU ballistics (linear), and its peak
        in the last block. A mono signal shows on both meters. Any thread. */
    float getRecordVu (int channel) const noexcept { return recordVu[static_cast<size_t> (channel & 1)].load (std::memory_order_relaxed); }
    float getRecordPeak (int channel) const noexcept { return recordPeak[static_cast<size_t> (channel & 1)].load (std::memory_order_relaxed); }

    static constexpr float vuReferenceDb = -18.0f; // 0 VU = operating level of the tape

    /** Output gain the auto gain applies for these settings: keeps a 0 VU tone at its level. */
    static float autoGainFor (float inputDb, float biasAmount) noexcept;

private:
    void updateSettings();

    juce::AudioProcessorValueTreeState state;

    std::atomic<float>* inputParam = nullptr;
    std::atomic<float>* biasParam = nullptr;
    std::atomic<float>* speedParam = nullptr;
    std::atomic<float>* bumpParam = nullptr;
    std::atomic<float>* autoGainParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* outputParam = nullptr;

    static constexpr int oversamplingFactorLog2 = 2;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::dsp::DryWetMixer<float> dryWet { 256 };
    int maxBlockSize = 512;

    analog::dsp::TapeSaturator saturator;
    analog::dsp::TapeTone tone;
    std::array<analog::dsp::VuBallistics, 2> vu;
    analog::dsp::Smoother inputGain, makeup, outputGain;

    std::array<std::atomic<float>, 2> recordVu {}, recordPeak {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReelDriveProcessor)
};
