#pragma once

#include <analog/dsp/Synth.h>
#include <analog/dsp/TapeDelay.h>
#include <analog/dsp/TapeMachine.h>
#include <analog/dsp/VuBallistics.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <memory>

/** SubVolt: an analog-style synth for rap beats, from 808s to pads.
    Signal flow: voices (analog::dsp::SynthEngine: 2 oscillators + sub + noise, ladder filter,
    two envelopes, drift; mono with glide or 8-voice poly) -> tape saturation (ReelDrive's tape
    curve), both at 2x oversampling -> chorus -> tape echo (EchoDeck's delay, tempo synced,
    ping-pong) -> output. */
class SubVoltProcessor : public juce::AudioProcessor
{
public:
    SubVoltProcessor();
    ~SubVoltProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; } // longest release, plus the echo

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

    /** Output level (VU ballistics, linear) and the peak in the last block. Any thread. */
    float getOutputVu() const noexcept { return outputVu.load (std::memory_order_relaxed); }
    float getOutputPeak() const noexcept { return outputPeak.load (std::memory_order_relaxed); }
    /** Number of sounding voices. Any thread. */
    int getActiveVoices() const noexcept { return activeVoices.load (std::memory_order_relaxed); }

    static constexpr float vuReferenceDb = -18.0f;
    static constexpr int oversamplingFactorLog2 = 1; // the voices and the tape run at 2x
    static constexpr int maxChunk = 256;             // internal block size (MIDI is split sample-accurately inside)
    static constexpr float maxTapeDriveDb = 18.0f;
    static constexpr float maxEchoMs = 3000.0f;

private:
    void updateSettings (double bpm);
    void handleMidi (const juce::MidiMessage&);
    void renderChunk (float* left, float* right, int numSamples, const juce::MidiBuffer&, juce::MidiBufferIterator&, int chunkStart);

    juce::AudioProcessorValueTreeState state;

    struct Params;
    std::unique_ptr<Params> p;

    analog::dsp::SynthEngine engine;
    analog::dsp::SynthSettings settings;
    analog::dsp::TapeSaturator tapeSaturator;
    analog::dsp::SynthChorus chorus;
    analog::dsp::TapeDelay echo;
    analog::dsp::Smoother tapeMix, tapeGain, echoMix, outputGain;
    analog::dsp::VuBallistics vu;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> monoBuffer;

    std::atomic<float> outputVu { 0.0f }, outputPeak { 0.0f };
    std::atomic<int> activeVoices { 0 };
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SubVoltProcessor)
};
