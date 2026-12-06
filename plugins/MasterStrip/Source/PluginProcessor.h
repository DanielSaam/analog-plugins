#pragma once

#include <analog/dsp/Compressor.h>
#include <analog/dsp/LoudnessMeter.h>
#include <analog/dsp/PassiveEq.h>
#include <analog/dsp/SoftClipper.h>
#include <analog/dsp/StereoTools.h>
#include <analog/dsp/Svf.h>
#include <analog/dsp/TapeStage.h>
#include <analog/dsp/TruePeak.h>
#include <analog/dsp/VuBallistics.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>

/** Mastering strip: input and tape, passive program EQ (L/R or M/S), glue compressor,
    stereo width with mono bass, true-peak limiter with an optional clipper, and loudness
    metering (LUFS momentary / short-term / integrated, true peak, correlation, VU). */
class MasterStripProcessor : public juce::AudioProcessor
{
public:
    MasterStripProcessor();
    ~MasterStripProcessor() override = default;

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

    /** Readings for the editor, written by the audio thread. */
    struct Meters
    {
        std::array<std::atomic<float>, 2> vu {};         // output, VU ballistics, linear RMS-equivalent
        std::array<std::atomic<float>, 2> peak {};       // output sample peak of the last block, linear
        std::atomic<float> compGr { 0.0f };              // dB
        std::atomic<float> limiterGr { 0.0f };           // dB (peak of the last block)
        std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f }; // LUFS
        std::atomic<float> truePeakMax { -100.0f };      // dBTP since the last reset
        std::atomic<float> correlation { 0.0f };
    };

    const Meters& getMeters() const noexcept { return meters; }

    /** Starts a new integrated loudness and true-peak measurement (any thread). */
    void resetLoudness() noexcept { resetRequested.store (true); }

    // 0 VU on the output meters; a click on a meter steps through these (saved with the session).
    static constexpr std::array<float, 3> vuReferences { -18.0f, -14.0f, -10.0f };
    int getVuReferenceIndex() const noexcept { return vuReference.load(); }
    float getVuReferenceDb() const noexcept { return vuReferences[static_cast<size_t> (vuReference.load())]; }
    void setVuReferenceIndex (int i) noexcept { vuReference.store (juce::jlimit (0, static_cast<int> (vuReferences.size()) - 1, i)); }

    static constexpr int oversamplingFactorLog2 = 2; // 4x for the tape and the clipper
    static constexpr float clipSoftness = 0.35f;

private:
    void updateSettings();
    void processChunk (juce::dsp::AudioBlock<float> block);

    juce::AudioProcessorValueTreeState state;

    struct Params
    {
        std::atomic<float>* input = nullptr;
        std::atomic<float>* tapeOn = nullptr;
        std::atomic<float>* tapeDrive = nullptr;
        std::atomic<float>* eqOn = nullptr;
        std::atomic<float>* eqMode = nullptr;
        std::atomic<float>* lowFreq = nullptr;
        std::atomic<float>* lowBoost = nullptr;
        std::atomic<float>* lowAtten = nullptr;
        std::atomic<float>* highFreq = nullptr;
        std::atomic<float>* highBoost = nullptr;
        std::atomic<float>* highAttenFreq = nullptr;
        std::atomic<float>* highAtten = nullptr;
        std::atomic<float>* compOn = nullptr;
        std::atomic<float>* compThreshold = nullptr;
        std::atomic<float>* compRatio = nullptr;
        std::atomic<float>* compAttack = nullptr;
        std::atomic<float>* compRelease = nullptr;
        std::atomic<float>* compMakeup = nullptr;
        std::atomic<float>* compScHpf = nullptr;
        std::atomic<float>* compMix = nullptr;
        std::atomic<float>* stereoOn = nullptr;
        std::atomic<float>* width = nullptr;
        std::atomic<float>* monoBass = nullptr;
        std::atomic<float>* limiterOn = nullptr;
        std::atomic<float>* limitGain = nullptr;
        std::atomic<float>* ceiling = nullptr;
        std::atomic<float>* limitRelease = nullptr;
        std::atomic<float>* clip = nullptr;
    } p;

    std::unique_ptr<juce::dsp::Oversampling<float>> tapeOversampling, clipOversampling;
    int maxBlockSize = 0;
    int numChannels = 2;

    analog::dsp::TapeStage tape;
    analog::dsp::PassiveEq eq;
    analog::dsp::Compressor compressor;
    analog::dsp::Svf sidechainFilter;
    bool sidechainFilterEnabled = false;
    int lastScHpfIndex = -1;
    analog::dsp::StereoTools stereo;
    analog::dsp::SoftClipper clipper;
    std::array<analog::dsp::Svf, 2> clipLowPass;
    analog::dsp::TruePeakLimiter limiter;

    analog::dsp::Smoother inputGain, makeupGain, compMix, limitGain, clipAmount;

    analog::dsp::LoudnessMeter loudness;
    analog::dsp::CorrelationMeter correlation;
    analog::dsp::TruePeakDetector truePeak;
    std::array<analog::dsp::VuBallistics, 2> vu;
    float truePeakMax = 0.0f;
    std::array<float, 2> blockPeak {};
    float blockCompGr = 0.0f, blockLimiterGr = 0.0f;

    Meters meters;
    std::atomic<bool> resetRequested { false };
    std::atomic<int> vuReference { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterStripProcessor)
};
