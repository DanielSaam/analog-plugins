#pragma once

#include <analog/dsp/ConsoleEq.h>
#include <analog/dsp/DeEsser.h>
#include <analog/dsp/FetCompressor.h>
#include <analog/dsp/Gate.h>
#include <analog/dsp/Math.h>
#include <analog/dsp/OptoCompressor.h>
#include <analog/dsp/Preamp.h>
#include <analog/dsp/SoftClipper.h>
#include <analog/dsp/VuBallistics.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>

/** Console-style vocal channel:
    Preamp -> Gate -> EQ -> [FET -> Opto, parallel mix] -> De-esser -> Output fader -> Clipper.
    The EQ can be moved after the dynamics. The whole chain runs at 4x oversampling. */
class FlowVocalStripProcessor : public juce::AudioProcessor
{
public:
    FlowVocalStripProcessor();
    ~FlowVocalStripProcessor() override = default;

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

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** Applies a factory preset (call on the message thread). */
    void loadPreset (int index);

    struct Meters
    {
        std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
        std::atomic<float> fetGr { 0.0f }, optoGr { 0.0f }, deEssGr { 0.0f };
        std::atomic<float> gateGr { 0.0f }, clipGr { 0.0f };
        std::atomic<float> outputVu { 0.0f }; // linear, RMS-equivalent reading with VU ballistics
    };

    const Meters& getMeters() const noexcept { return meters; }

    /** Where 0 VU sits on the output meter, in dBFS (RMS of a sine). Saved with the session,
        not a parameter: it changes the meter, not the sound. */
    static constexpr std::array<float, 3> vuReferences { -18.0f, -14.0f, -10.0f };
    int getVuReferenceIndex() const noexcept { return vuReference.load(); }
    float getVuReferenceDb() const noexcept { return vuReferences[static_cast<size_t> (vuReference.load())]; }
    void setVuReferenceIndex (int i) noexcept { vuReference.store (juce::jlimit (0, static_cast<int> (vuReferences.size()) - 1, i)); }

private:
    void updateSettings();
    void processFrame (float* frame, int numChannels) noexcept;
    void processEq (float* frame, int numChannels) noexcept;

    juce::AudioProcessorValueTreeState state;
    int currentProgram = 0;

    struct
    {
        std::atomic<float>* preOn; std::atomic<float>* preGain; std::atomic<float>* prePhase;
        std::atomic<float>* preHpf; std::atomic<float>* preCharacter; std::atomic<float>* preDrive;
        std::atomic<float>* gateOn; std::atomic<float>* gateThreshold; std::atomic<float>* gateRange;
        std::atomic<float>* gateRelease; std::atomic<float>* gateExpander;
        std::atomic<float>* eqOn; std::atomic<float>* eqPost;
        std::atomic<float>* lfGain; std::atomic<float>* lfFreq;
        std::atomic<float>* lmfGain; std::atomic<float>* lmfFreq; std::atomic<float>* lmfQ;
        std::atomic<float>* hmfGain; std::atomic<float>* hmfFreq; std::atomic<float>* hmfQ;
        std::atomic<float>* hfGain; std::atomic<float>* hfFreq;
        std::atomic<float>* fetOn; std::atomic<float>* fetInput; std::atomic<float>* fetOutput;
        std::atomic<float>* fetAttack; std::atomic<float>* fetRelease; std::atomic<float>* fetRatio;
        std::atomic<float>* optoOn; std::atomic<float>* optoPeak; std::atomic<float>* optoGain;
        std::atomic<float>* deOn; std::atomic<float>* deFreq; std::atomic<float>* deThreshold; std::atomic<float>* deListen;
        std::atomic<float>* outGain; std::atomic<float>* dynMix;
        std::atomic<float>* clipOn; std::atomic<float>* clipCeiling; std::atomic<float>* clipSoft;
    } p {};

    analog::dsp::Preamp preamp;
    analog::dsp::Gate gate;
    analog::dsp::SoftClipper clipper;
    analog::dsp::ConsoleEq eq;
    analog::dsp::FetCompressor fet;
    analog::dsp::OptoCompressor opto;
    analog::dsp::DeEsser deEsser;
    analog::dsp::VuBallistics outputVu; // at the host rate, on the final output

    // Module in/out crossfades (click-free bypass) and output gain.
    analog::dsp::Smoother preMix, gateMix, eqMix, fetMix, optoMix, deMix, clipMix, outputGain;
    // Parallel mix: dry (into the FET) against wet (out of the Opto).
    analog::dsp::Smoother parallelMix;

    // Moving the EQ before/after the dynamics: raised-cosine fade out, switch at
    // silence (and clear the EQ state), fade back in.
    float eqMovePosition = 1.0f, eqMoveStep = 0.0f;
    int eqMoveDirection = 0;
    bool eqPostActive = false;

    static constexpr int oversamplingFactorLog2 = 2;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int maxBlockSize = 0;

    // Per-block meter peaks (written by the audio thread).
    float blockFetGr = 0.0f, blockOptoGr = 0.0f, blockDeGr = 0.0f, blockGateGr = 0.0f, blockClipGr = 0.0f;
    Meters meters;
    std::atomic<int> vuReference { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlowVocalStripProcessor)
};
