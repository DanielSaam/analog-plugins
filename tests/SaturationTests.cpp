#include "Measure.h"
#include "TestFramework.h"

#include <analog/dsp/Saturation.h>

using analog::dsp::Saturation;

namespace
{
constexpr double fs = 192000.0; // saturation runs oversampled in the plugin
constexpr double f0 = 1000.0;

std::vector<float> process (float drive, float amplitude)
{
    Saturation sat;
    sat.setDrive (drive);
    sat.prepare (fs);

    auto signal = measure::sine (f0, fs, static_cast<int> (fs), amplitude);
    for (auto& x : signal)
    {
        sat.tick();
        x = sat.processSample (0, x);
    }
    return signal;
}

double harmonicDb (const std::vector<float>& y, int harmonic)
{
    const int start = static_cast<int> (y.size() / 2);
    const int len = static_cast<int> (y.size() / 2);
    const double fundamental = measure::amplitudeAt (y, start, len, f0, fs);
    const double h = measure::amplitudeAt (y, start, len, f0 * harmonic, fs);
    return 20.0 * std::log10 (h / fundamental);
}
} // namespace

TEST_CASE ("Saturation: drive 0 is bit-transparent")
{
    const auto in = measure::sine (f0, fs, 4096, 0.9f);
    const auto out = process (0.0f, 0.9f);

    bool identical = true;
    for (size_t i = 0; i < in.size(); ++i)
        identical = identical && in[i] == out[i];
    EXPECT_TRUE (identical);
}

TEST_CASE ("Saturation: small-signal gain is unity at any drive")
{
    for (float drive : { 0.25f, 0.5f, 1.0f })
        EXPECT_NEAR (Saturation::shape (1.0e-4f, drive) / 1.0e-4f, 1.0, 0.01);
}

TEST_CASE ("Saturation: curve is monotonic")
{
    float previous = Saturation::shape (-2.0f, 1.0f);
    bool monotonic = true;
    for (float x = -2.0f; x <= 2.0f; x += 0.001f)
    {
        const float y = Saturation::shape (x, 1.0f);
        monotonic = monotonic && y >= previous;
        previous = y;
    }
    EXPECT_TRUE (monotonic);
}

TEST_CASE ("Saturation: harmonics grow with drive, 2nd harmonic present, no DC")
{
    const auto light = process (0.3f, 0.25f);
    const auto heavy = process (1.0f, 0.25f);

    const double h3Light = harmonicDb (light, 3);
    const double h3Heavy = harmonicDb (heavy, 3);
    const double h2Heavy = harmonicDb (heavy, 2);

    std::printf ("    H2 heavy %.1f dB, H3 light %.1f dB, H3 heavy %.1f dB\n", h2Heavy, h3Light, h3Heavy);

    EXPECT_TRUE (h3Heavy > h3Light + 6.0);
    EXPECT_TRUE (h2Heavy > -60.0); // asymmetry produces even harmonics
    EXPECT_TRUE (h2Heavy < h3Heavy); // but odd ones dominate, as in a VCA stage

    EXPECT_NEAR (measure::mean (heavy, static_cast<int> (fs / 2), static_cast<int> (fs / 2)), 0.0, 1.0e-4);
}
