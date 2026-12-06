#pragma once

// Plate and spring reverb, as on a studio's echo plate and a guitar amp's spring tank.
//
// Plate: a figure-of-eight tank in the topology J. Dattorro published for a plate
// reverb ("Effect Design, Part 1", JAES 1997): four input diffusers, then two
// tank halves (a modulated allpass, a delay, the damping low-pass, an allpass and
// a second delay each) that feed each other. Left and right are summed from taps
// all over the tank, so the two sides are dense and uncorrelated. Delay lengths
// are the published ones (at 29761 Hz), scaled to the host rate.
//
// Spring: two springs of different length (one per side), each a loop of a
// dispersive allpass chain, a low-pass and a delay. The chain is a cascade of
// "stretched" first-order allpasses (z^-1 replaced by z^-K), which delays the
// highs more than the lows below the spring's cut-off: every repeat arrives as a
// chirp (the "boing"), and the chirps smear more on every round trip, as on a
// real spring. Above the cut-off the low-pass in the loop takes the mirrored
// (unwanted) part of the stretched allpass away.
//
// Both tanks are fed in mono (as the hardware is) and both run all the time, so
// switching the type crossfades and lets the old tail ring out. In front of the
// tanks: pre-delay, the send EQ (low cut, high cut) and the driver stage, which
// saturates like the plate's driver amplifier when it is pushed.
//
// The decay time is the RT60 the tanks are set to: the loop gain per round trip
// is computed from the loop length, so the decay follows the knob at any rate.

#include "Math.h"
#include "Svf.h"
#include "TapeDelay.h" // AdaaTanh

#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace analog::dsp
{

namespace reverb
{

/** Delay line on a power-of-two buffer. read(d) returns the sample written d writes ago (d >= 1). */
class DelayLine
{
public:
    void prepare (int maxDelay)
    {
        size_t size = 1;
        while (size < static_cast<size_t> (maxDelay + 4))
            size <<= 1;
        buffer.assign (size, 0.0f);
        mask = size - 1;
        writeIndex = 0;
    }

    void reset() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writeIndex = 0;
    }

    void write (float x) noexcept
    {
        buffer[writeIndex] = x;
        writeIndex = (writeIndex + 1) & mask;
    }

    float read (int d) const noexcept { return buffer[(writeIndex - static_cast<size_t> (d)) & mask]; }

    /** Linear interpolation between whole delays; d >= 1. */
    float readFractional (float d) const noexcept
    {
        const int i = static_cast<int> (d);
        const float f = d - static_cast<float> (i);
        const float a = read (i), b = read (i + 1);
        return a + f * (b - a);
    }

private:
    std::vector<float> buffer;
    size_t mask = 0, writeIndex = 0;
};

/** Schroeder allpass around a delay line: w = x + g z, y = z - g w (z = w delayed). */
class Allpass
{
public:
    void prepare (int maxDelay) { line.prepare (maxDelay + 2); }
    void reset() noexcept { line.reset(); }

    float process (float x, int delay, float g) noexcept { return processWith (x, line.read (delay), g); }
    float processModulated (float x, float delay, float g) noexcept { return processWith (x, line.readFractional (delay), g); }

    float tap (int d) const noexcept { return line.read (d); }

private:
    float processWith (float x, float z, float g) noexcept
    {
        const float w = x + g * z;
        line.write (w);
        return z - g * w;
    }

    DelayLine line;
};

/** A plain delay with a fixed length. */
class FixedDelay
{
public:
    void prepare (int newLength)
    {
        length = std::max (1, newLength);
        line.prepare (length + 1);
    }
    void reset() noexcept { line.reset(); }

    float process (float x) noexcept
    {
        const float y = line.read (length);
        line.write (x);
        return y;
    }

    float tap (int d) const noexcept { return line.read (d); }

private:
    DelayLine line;
    int length = 1;
};

} // namespace reverb

/** The plate: Dattorro's figure-of-eight tank. Mono in, stereo out. */
class PlateTank
{
public:
    static constexpr double referenceRate = 29761.0;
    static constexpr float modulationHz = 0.9f;
    static constexpr float maxExcursion = 24.0f; // samples at the reference rate, at modulation = 1

    /** Total length of the tank loop (both halves) in seconds, independent of the rate. */
    static constexpr double loopSeconds = (672 + 4453 + 1800 + 3720 + 908 + 4217 + 2656 + 3163) / referenceRate;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        ratio = sampleRate / referenceRate;
        const auto n = [this] (int samplesAtReference) { return std::max (1, static_cast<int> (std::lround (samplesAtReference * ratio))); };

        inputLengths = { n (142), n (107), n (379), n (277) };
        for (size_t i = 0; i < input.size(); ++i)
            input[i].prepare (inputLengths[i]);

        modLength = { static_cast<float> (672 * ratio), static_cast<float> (908 * ratio) };
        const int maxExc = static_cast<int> (std::ceil (maxExcursion * ratio)) + 2;
        for (size_t s = 0; s < 2; ++s)
            modulated[s].prepare (static_cast<int> (modLength[s]) + maxExc);

        decayAllpassLength = { n (1800), n (2656) };
        for (size_t s = 0; s < 2; ++s)
            decayAllpass[s].prepare (decayAllpassLength[s]);

        firstDelay[0].prepare (n (4453));
        firstDelay[1].prepare (n (4217));
        secondDelay[0].prepare (n (3720));
        secondDelay[1].prepare (n (3163));

        // Output taps (Dattorro's table), scaled.
        tapsL = { n (266), n (2974), n (1913), n (1996), n (1990), n (187), n (1066) };
        tapsR = { n (353), n (3627), n (1228), n (2673), n (2111), n (335), n (121) };

        lfoIncrement = static_cast<float> (2.0 * pi * modulationHz / sampleRate);
        reset();
    }

    void reset() noexcept
    {
        for (auto& a : input)
            a.reset();
        for (size_t s = 0; s < 2; ++s)
        {
            modulated[s].reset();
            decayAllpass[s].reset();
            firstDelay[s].reset();
            secondDelay[s].reset();
        }
        damp = { 0.0f, 0.0f };
        feedback = { 0.0f, 0.0f };
        lfoPhase = 0.0f;
    }

    /** decay: loop gain per tank half; damping: coefficient of the one-pole low-pass in the loop. */
    void setLoop (float newDecay, float newDamping, float newModulation) noexcept
    {
        decay = newDecay;
        damping = newDamping;
        excursion = static_cast<float> (maxExcursion * ratio) * std::clamp (newModulation, 0.0f, 1.0f);
    }

    /** Loop gain per tank half for a decay time (RT60) in seconds: the gain is applied
        twice per half, four times per round trip. */
    static float decayGainFor (float rt60Seconds) noexcept
    {
        return static_cast<float> (std::pow (10.0, -3.0 * loopSeconds / (4.0 * static_cast<double> (std::max (0.05f, rt60Seconds)))));
    }

    void process (float in, float& outL, float& outR) noexcept
    {
        // Input diffusion.
        float x = input[0].process (in, inputLengths[0], 0.75f);
        x = input[1].process (x, inputLengths[1], 0.75f);
        x = input[2].process (x, inputLengths[2], 0.625f);
        x = input[3].process (x, inputLengths[3], 0.625f);

        lfoPhase += lfoIncrement;
        if (lfoPhase > static_cast<float> (2.0 * pi))
            lfoPhase -= static_cast<float> (2.0 * pi);
        const float lfo[2] { std::sin (lfoPhase), std::cos (lfoPhase) };

        const std::array<float, 2> fromOther { feedback[1], feedback[0] };
        for (size_t s = 0; s < 2; ++s)
        {
            float v = x + fromOther[s];
            v = modulated[s].processModulated (v, modLength[s] + excursion * (0.5f + 0.5f * lfo[s]) + 1.0f, -0.7f);
            v = firstDelay[s].process (v);
            damp[s] = v + damping * (damp[s] - v);
            v = damp[s] * decay;
            v = decayAllpass[s].process (v, decayAllpassLength[s], 0.5f);
            feedback[s] = secondDelay[s].process (v) * decay;
        }

        // Left half: index 0 (4453 / 1800 / 3720), right half: index 1 (4217 / 2656 / 3163).
        outL = 0.6f * (firstDelay[1].tap (tapsL[0]) + firstDelay[1].tap (tapsL[1]) - decayAllpass[1].tap (tapsL[2])
                       + secondDelay[1].tap (tapsL[3]) - firstDelay[0].tap (tapsL[4]) - decayAllpass[0].tap (tapsL[5])
                       - secondDelay[0].tap (tapsL[6]));
        outR = 0.6f * (firstDelay[0].tap (tapsR[0]) + firstDelay[0].tap (tapsR[1]) - decayAllpass[0].tap (tapsR[2])
                       + secondDelay[0].tap (tapsR[3]) - firstDelay[1].tap (tapsR[4]) - decayAllpass[1].tap (tapsR[5])
                       - secondDelay[1].tap (tapsR[6]));
    }

private:
    double sampleRate = 48000.0, ratio = 1.0;
    std::array<reverb::Allpass, 4> input;
    std::array<int, 4> inputLengths {};
    std::array<reverb::Allpass, 2> modulated, decayAllpass;
    std::array<float, 2> modLength {};
    std::array<int, 2> decayAllpassLength {};
    std::array<reverb::FixedDelay, 2> firstDelay, secondDelay;
    std::array<int, 7> tapsL {}, tapsR {};
    std::array<float, 2> damp {}, feedback {};
    float decay = 0.5f, damping = 0.2f, excursion = 0.0f;
    float lfoPhase = 0.0f, lfoIncrement = 0.0f;
};

/** Chain of stretched first-order allpasses, H(z) = prod (a + z^-K) / (1 + a z^-K).
    Below fs / 2K the group delay rises with frequency: the spring's chirp. */
class SpringDispersion
{
public:
    static constexpr int numStages = 80;

    void prepare (int newStretch, float newCoefficient)
    {
        stretch = std::max (1, newStretch);
        coefficient = newCoefficient;
        state.assign (static_cast<size_t> (numStages * stretch), 0.0f);
        index = 0;
    }

    void reset() noexcept
    {
        std::fill (state.begin(), state.end(), 0.0f);
        index = 0;
    }

    int getStretch() const noexcept { return stretch; }

    float process (float x) noexcept
    {
        const float a = coefficient;
        float* s = state.data() + index;
        for (int i = 0; i < numStages; ++i, s += stretch)
        {
            const float vK = *s;
            const float v = x - a * vK;
            x = a * v + vK;
            *s = v;
        }
        index = (index + 1) % static_cast<size_t> (stretch);
        return x;
    }

    /** Group delay of the whole chain at a frequency, in samples. */
    double groupDelaySamples (double freq, double sampleRate) const noexcept
    {
        const double a = coefficient;
        const double w = 2.0 * pi * freq / sampleRate * stretch;
        return numStages * stretch * (1.0 - a * a) / (1.0 + 2.0 * a * std::cos (w) + a * a);
    }

private:
    std::vector<float> state;
    size_t index = 0;
    int stretch = 1;
    float coefficient = 0.65f;
};

/** The spring tank: two springs (left, right), each a dispersive feedback loop. */
class SpringTank
{
public:
    static constexpr float cutoffHz = 4300.0f;     // where the springs stop carrying sound
    static constexpr float lowCutHz = 110.0f;      // the transducers do not move the lowest notes
    static constexpr std::array<float, 2> loopMs { 31.0f, 37.3f };
    static constexpr std::array<float, 2> dispersionCoefficients { 0.65f, 0.6f }; // the two springs differ a little
    static constexpr float lowPassQ = 0.7071f;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const int stretch = std::max (1, static_cast<int> (std::lround (sampleRate / (2.0 * cutoffHz))));
        for (size_t s = 0; s < 2; ++s)
        {
            dispersion[s].prepare (stretch, dispersionCoefficients[s]);
            delayLength[s] = std::max (1, static_cast<int> (std::lround (loopMs[s] * 0.001 * sampleRate)));
            delay[s].prepare (delayLength[s]);
        }
        lowPass.prepare (sampleRate);
        lowPass.setParameters (Svf::Type::lowPass, std::min (cutoffHz, static_cast<float> (0.45 * sampleRate)), lowPassQ);
        highPassCoeff = static_cast<float> (std::exp (-2.0 * pi * lowCutHz / sampleRate));
        reset();
    }

    void reset() noexcept
    {
        for (size_t s = 0; s < 2; ++s)
        {
            dispersion[s].reset();
            delay[s].reset();
        }
        lowPass.reset();
        damp = { 0.0f, 0.0f };
        feedback = { 0.0f, 0.0f };
        hpX = hpY = 0.0f;
    }

    /** Length of one round trip of a spring at 1 kHz, in seconds (the decay is set from it). */
    double loopSeconds (size_t spring) const noexcept
    {
        return (delayLength[spring] + dispersion[spring].groupDelaySamples (1000.0, sampleRate)) / sampleRate;
    }

    const SpringDispersion& getDispersion (size_t spring) const noexcept { return dispersion[spring]; }

    /** The loop gain is set so that the decay at 1 kHz is the RT60 asked for: the
        low-passes in the loop take a little at 1 kHz on every round trip, which the
        loop gain makes up for (but never above unity). */
    void setLoop (float rt60Seconds, float newDamping) noexcept
    {
        damping = newDamping;
        const double w = 2.0 * pi * 1000.0 / sampleRate;
        const double dampingAt1k = (1.0 - damping) / std::abs (std::complex<double> (1.0 - damping * std::cos (w), damping * std::sin (w)));
        const double r = 1000.0 / std::min (static_cast<double> (cutoffHz), 0.45 * sampleRate);
        const double lowPassAt1k = 1.0 / std::sqrt ((1.0 - r * r) * (1.0 - r * r) + (r / lowPassQ) * (r / lowPassQ));
        for (size_t s = 0; s < 2; ++s)
        {
            const double target = std::pow (10.0, -3.0 * loopSeconds (s) / static_cast<double> (std::max (0.05f, rt60Seconds)));
            gain[s] = static_cast<float> (std::min (0.999, target / (dampingAt1k * lowPassAt1k)));
        }
    }

    void process (float in, float& outL, float& outR) noexcept
    {
        // One-pole high-pass: the transducer.
        const float hp = highPassCoeff * (hpY + in - hpX);
        hpX = in;
        hpY = hp;

        float out[2] {};
        for (size_t s = 0; s < 2; ++s)
        {
            float v = dispersion[s].process (hp + feedback[s]);
            v = lowPass.processSample (static_cast<int> (s), v);
            damp[s] = v + damping * (damp[s] - v);
            out[s] = delay[s].process (damp[s]);
            feedback[s] = out[s] * gain[s];
        }
        outL = out[0];
        outR = out[1];
    }

private:
    double sampleRate = 48000.0;
    std::array<SpringDispersion, 2> dispersion;
    std::array<reverb::FixedDelay, 2> delay;
    std::array<int, 2> delayLength {};
    Svf lowPass;
    std::array<float, 2> damp {}, feedback {}, gain { 0.5f, 0.5f };
    float damping = 0.0f, highPassCoeff = 0.0f, hpX = 0.0f, hpY = 0.0f;
};

struct PlateReverbSettings
{
    float spring = 0.0f;         // 0 = plate, 1 = spring
    float preDelayMs = 20.0f;
    float decaySeconds = 2.0f;   // RT60
    float dampingHz = 7000.0f;   // high frequencies above this die away faster in the tank
    float lowCutHz = 150.0f;     // send EQ
    float highCutHz = 12000.0f;
    float modulation = 0.3f;     // 0 .. 1, plate only
    float drive = 0.2f;          // 0 .. 1, driver amplifier
    float width = 1.0f;          // 0 = mono, 1 = full stereo
};

class PlateReverb
{
public:
    static constexpr float maxPreDelayMs = 250.0f;
    static constexpr float maxDriveDb = 15.0f;
    // Wet level of each tank, so that both sound about as loud as the dry signal
    // at the same decay (checked by a test).
    static constexpr float plateGain = 0.92f;
    static constexpr float springGain = 0.94f;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        preDelay.prepare (static_cast<int> (std::ceil (maxPreDelayMs * 0.001 * sampleRate)) + 4);
        plate.prepare (sampleRate);
        spring.prepare (sampleRate);
        lowCut.prepare (sampleRate);
        highCut.prepare (sampleRate);

        preDelaySmoother.prepare (sampleRate, 60.0f);
        typeSmoother.prepare (sampleRate, 40.0f);
        driveSmoother.prepare (sampleRate, 20.0f);
        widthSmoother.prepare (sampleRate, 20.0f);
        prepared = true;
        applySettings (true);
        reset();
    }

    void reset() noexcept
    {
        preDelay.reset();
        plate.reset();
        spring.reset();
        lowCut.reset();
        highCut.reset();
        driver.reset();
        preDelaySmoother.snapToTarget();
        typeSmoother.snapToTarget();
        driveSmoother.snapToTarget();
        widthSmoother.snapToTarget();
    }

    void setSettings (const PlateReverbSettings& s) noexcept
    {
        settings = s;
        if (prepared)
            applySettings (false);
    }

    const PlateTank& getPlate() const noexcept { return plate; }
    const SpringTank& getSpring() const noexcept { return spring; }

    /** in: the input frame (numChannels samples, summed to mono). wet: two samples.
        Returns the driver's output sample (what goes into the tanks), for a meter. */
    float processFrame (const float* in, int numChannels, float* wet) noexcept
    {
        float mono = in[0];
        if (numChannels > 1)
            mono = 0.5f * (in[0] + in[1]);

        const float delayed = preDelay.readFractional (std::max (1.0f, preDelaySmoother.next()));
        preDelay.write (mono);

        float x = highCut.processSample (0, lowCut.processSample (0, delayed));

        // Driver amplifier: unity for small signals, rounds off the peaks when pushed.
        const float driveGain = dbToGain (maxDriveDb * driveSmoother.next());
        x = driver.process (x * driveGain) / driveGain;
        const float driven = x;

        float pl = 0.0f, pr = 0.0f, sl = 0.0f, sr = 0.0f;
        plate.process (x, pl, pr);
        spring.process (x, sl, sr);

        const float t = typeSmoother.next();
        const float plateWeight = plateGain * std::cos (t * static_cast<float> (pi / 2));
        const float springWeight = springGain * std::sin (t * static_cast<float> (pi / 2));
        const float l = plateWeight * pl + springWeight * sl;
        const float r = plateWeight * pr + springWeight * sr;

        const float mid = 0.5f * (l + r);
        const float side = 0.5f * (l - r) * widthSmoother.next();
        wet[0] = mid + side;
        wet[1] = mid - side;
        return driven;
    }

private:
    void applySettings (bool snap) noexcept
    {
        const auto& s = settings;
        preDelaySmoother.setTarget (std::clamp (s.preDelayMs, 0.0f, maxPreDelayMs) * 0.001f * static_cast<float> (sampleRate) + 1.0f);
        typeSmoother.setTarget (std::clamp (s.spring, 0.0f, 1.0f));
        driveSmoother.setTarget (std::clamp (s.drive, 0.0f, 1.0f));
        widthSmoother.setTarget (std::clamp (s.width, 0.0f, 1.0f));

        const float nyquistSafe = static_cast<float> (0.45 * sampleRate);
        lowCut.setParameters (Svf::Type::highPass, std::clamp (s.lowCutHz, 10.0f, nyquistSafe), 0.7071f);
        highCut.setParameters (Svf::Type::lowPass, std::clamp (s.highCutHz, 200.0f, nyquistSafe), 0.7071f);

        const float damping = static_cast<float> (std::exp (-2.0 * pi * std::clamp (static_cast<double> (s.dampingHz), 200.0, 0.49 * sampleRate) / sampleRate));
        plate.setLoop (PlateTank::decayGainFor (s.decaySeconds), damping, s.modulation);
        spring.setLoop (s.decaySeconds, damping);

        if (snap)
        {
            preDelaySmoother.snapToTarget();
            typeSmoother.snapToTarget();
            driveSmoother.snapToTarget();
            widthSmoother.snapToTarget();
        }
    }

    double sampleRate = 48000.0;
    bool prepared = false;
    PlateReverbSettings settings;
    reverb::DelayLine preDelay;
    PlateTank plate;
    SpringTank spring;
    Svf lowCut, highCut;
    AdaaTanh driver;
    Smoother preDelaySmoother, typeSmoother, driveSmoother, widthSmoother;
};

} // namespace analog::dsp
