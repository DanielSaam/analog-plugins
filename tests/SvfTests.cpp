#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/Svf.h>

using analog::dsp::Svf;

namespace
{
constexpr double fs = 48000.0;

/** Runs a sine through the filter and returns the measured gain at that frequency. */
double measuredGain (Svf filter, double freq)
{
    const int n = 48000;
    auto input = measure::sine (freq, fs, n, 0.5f);
    std::vector<float> output (input.size());

    filter.reset();
    for (size_t i = 0; i < input.size(); ++i)
        output[i] = filter.processSample (0, input[i]);

    // Skip the first half (settling), measure on the second half.
    return measure::amplitudeAt (output, n / 2, n / 2, freq, fs) / 0.5;
}
} // namespace

TEST_CASE ("Svf: high-pass is -3 dB at cutoff and flat in the passband")
{
    Svf f;
    f.prepare (fs);
    f.setParameters (Svf::Type::highPass, 100.0f, 0.7071f);

    EXPECT_NEAR (f.magnitudeAt (100.0), 0.7071, 0.005);
    EXPECT_NEAR (f.magnitudeAt (10000.0), 1.0, 0.005);
    EXPECT_TRUE (f.magnitudeAt (10.0) < 0.011); // 12 dB/oct: one decade down is ~ -40 dB
}

TEST_CASE ("Svf: processed signal matches the analytic response")
{
    struct Setting { Svf::Type type; float freq, q, gainDb; };
    const Setting settings[] = {
        { Svf::Type::highPass, 150.0f, 0.7071f, 0.0f },
        { Svf::Type::lowPass, 5000.0f, 1.2f, 0.0f },
        { Svf::Type::bell, 1000.0f, 1.0f, 6.0f },
        { Svf::Type::lowShelf, 200.0f, 0.7071f, -4.0f },
        { Svf::Type::highShelf, 8000.0f, 0.7071f, 5.0f },
    };

    for (const auto& s : settings)
    {
        Svf f;
        f.prepare (fs);
        f.setParameters (s.type, s.freq, s.q, s.gainDb);

        for (double freq : { 50.0, 150.0, 1000.0, 5000.0, 12000.0 })
            EXPECT_NEAR (measuredGain (f, freq), f.magnitudeAt (freq), 0.003);
    }
}

TEST_CASE ("Svf: bell and shelves reach their set gain")
{
    Svf f;
    f.prepare (fs);

    f.setParameters (Svf::Type::bell, 1000.0f, 1.0f, 6.0f);
    EXPECT_NEAR (analog::dsp::gainToDb (static_cast<float> (f.magnitudeAt (1000.0))), 6.0, 0.01);
    EXPECT_NEAR (f.magnitudeAt (20.0), 1.0, 0.01);

    f.setParameters (Svf::Type::lowShelf, 200.0f, 0.7071f, -4.0f);
    EXPECT_NEAR (analog::dsp::gainToDb (static_cast<float> (f.magnitudeAt (10.0))), -4.0, 0.05);
    EXPECT_NEAR (f.magnitudeAt (15000.0), 1.0, 0.01);

    f.setParameters (Svf::Type::highShelf, 3000.0f, 0.7071f, 5.0f);
    EXPECT_NEAR (analog::dsp::gainToDb (static_cast<float> (f.magnitudeAt (20000.0))), 5.0, 0.1);
    EXPECT_NEAR (f.magnitudeAt (30.0), 1.0, 0.01);
}
