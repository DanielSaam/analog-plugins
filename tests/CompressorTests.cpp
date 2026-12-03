#include "TestFramework.h"

#include <analog/dsp/Compressor.h>

using analog::dsp::Compressor;
using analog::dsp::CompressorSettings;
using analog::dsp::dbToGain;

namespace
{
constexpr double fs = 48000.0;

int msToSamples (double ms) { return static_cast<int> (ms * 0.001 * fs + 0.5); }

float runConstant (Compressor& c, float levelDb, int samples)
{
    float gr = 0.0f;
    const float level = dbToGain (levelDb);
    for (int i = 0; i < samples; ++i)
        gr = c.processSample (level);
    return gr;
}
} // namespace

TEST_CASE ("Compressor: static curve below, inside and above the knee")
{
    CompressorSettings s;
    s.thresholdDb = -20.0f;
    s.ratio = 4.0f;
    s.kneeDb = 6.0f;

    EXPECT_NEAR (Compressor::computeOutputLevelDb (-40.0f, s), -40.0, 1e-5);        // below knee: unity
    EXPECT_NEAR (Compressor::computeOutputLevelDb (0.0f, s), -20.0 + 20.0 / 4.0, 1e-5); // above: T + (x-T)/R

    // Knee is continuous at both edges and gives half the "hard" reduction at threshold.
    EXPECT_NEAR (Compressor::computeOutputLevelDb (-23.0f, s), -23.0, 1e-4);
    EXPECT_NEAR (Compressor::computeOutputLevelDb (-17.0f, s), -20.0 + 3.0 / 4.0, 1e-4);
    EXPECT_NEAR (Compressor::computeOutputLevelDb (-20.0f, s), -20.0 - 0.75 * 3.0 / 4.0, 1e-4);
}

TEST_CASE ("Compressor: steady-state gain reduction matches threshold and ratio")
{
    for (float ratio : { 1.5f, 2.0f, 4.0f, 10.0f })
    {
        Compressor c;
        c.prepare (fs);
        CompressorSettings s;
        s.thresholdDb = -20.0f;
        s.ratio = ratio;
        s.kneeDb = 2.0f;
        s.attackMs = 1.0f;
        s.releaseMs = 100.0f;
        c.setSettings (s);

        const float gr = runConstant (c, 0.0f, msToSamples (200.0));
        EXPECT_NEAR (gr, 20.0 - 20.0 / ratio, 1e-3);
    }
}

TEST_CASE ("Compressor: no gain reduction well below threshold")
{
    Compressor c;
    c.prepare (fs);
    c.setSettings ({});
    EXPECT_NEAR (runConstant (c, -40.0f, 10000), 0.0, 0.0);
}

TEST_CASE ("Compressor: attack and release follow their time constants")
{
    for (float attackMs : { 0.1f, 1.0f, 10.0f, 30.0f })
    {
        Compressor c;
        c.prepare (fs);
        CompressorSettings s;
        s.thresholdDb = -20.0f;
        s.ratio = 4.0f;
        s.kneeDb = 0.0f;
        s.attackMs = attackMs;
        s.releaseMs = 300.0f;
        c.setSettings (s);

        const double target = 15.0; // 0 dBFS into -20 dB threshold at 4:1
        const float grAfterAttack = runConstant (c, 0.0f, msToSamples (attackMs));
        EXPECT_NEAR (grAfterAttack / target, 0.632, 0.03);

        runConstant (c, 0.0f, msToSamples (500.0));
        const float grAfterRelease = runConstant (c, -80.0f, msToSamples (300.0));
        EXPECT_NEAR (grAfterRelease / target, 0.368, 0.01);
    }
}

TEST_CASE ("Compressor: auto release recovers faster after transients than after sustained compression")
{
    auto grAfterBurst = [] (double burstMs)
    {
        Compressor c;
        c.prepare (fs);
        CompressorSettings s;
        s.thresholdDb = -20.0f;
        s.ratio = 4.0f;
        s.attackMs = 0.3f;
        s.autoRelease = true;
        c.setSettings (s);

        runConstant (c, 0.0f, msToSamples (burstMs));
        return runConstant (c, -80.0f, msToSamples (200.0));
    };

    const float afterTransient = grAfterBurst (10.0);
    const float afterSustained = grAfterBurst (3000.0);

    // After a short hit the GR is almost gone 200 ms later, after long compression it is still clearly there.
    EXPECT_TRUE (afterTransient < 2.0f);
    EXPECT_TRUE (afterSustained > 4.0f * afterTransient);
}
