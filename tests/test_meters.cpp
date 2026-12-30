// Builds without JUCE: g++ -std=c++17 -O2 -I Source tests/test_meters.cpp
#include "Meters.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); ++failures; } } while (0)

static const double pi = 3.14159265358979323846;

// Feeds a sine to the meters in 512-sample blocks, like a host would.
static void feedSine (scope::MasteringMeters& m, double sr, double seconds, double hz, double dbfs,
                      double phase = 0.0, bool rightInverted = false, bool rightSilent = false)
{
    const double amp = std::pow (10.0, dbfs / 20.0);
    const int total = (int) (seconds * sr);
    std::vector<float> l (512), r (512);
    static double t0 = 0.0;
    for (int done = 0; done < total; done += 512)
    {
        const int n = std::min (512, total - done);
        for (int i = 0; i < n; ++i)
        {
            const double s = amp * std::sin (2.0 * pi * hz * (t0 + i) / sr + phase);
            l[(size_t) i] = (float) s;
            r[(size_t) i] = rightSilent ? 0.0f : (float) (rightInverted ? -s : s);
        }
        m.process (l.data(), r.data(), n);
        t0 += n;
    }
}

static void testLoudnessSine (double sr)
{
    // EBU Tech 3341 case 1: a stereo 1 kHz sine at -23 dBFS reads -23 LUFS
    scope::MasteringMeters m;
    m.prepare (sr);
    feedSine (m, sr, 20.0, 1000.0, -23.0);
    const auto& r = m.getReadings();
    CHECK (std::abs (r.momentaryLufs + 23.0f) < 0.1f,  "%g Hz: momentary %.2f, expected -23", sr, r.momentaryLufs);
    CHECK (std::abs (r.shortTermLufs + 23.0f) < 0.1f,  "%g Hz: short-term %.2f, expected -23", sr, r.shortTermLufs);
    CHECK (std::abs (r.integratedLufs + 23.0f) < 0.1f, "%g Hz: integrated %.2f, expected -23", sr, r.integratedLufs);
}

static void testGating()
{
    // EBU Tech 3341 case 3: 10 s at -36, 60 s at -23, 10 s at -36 integrates to -23 LUFS
    const double sr = 48000.0;
    scope::MasteringMeters m;
    m.prepare (sr);
    feedSine (m, sr, 10.0, 1000.0, -36.0);
    feedSine (m, sr, 60.0, 1000.0, -23.0);
    feedSine (m, sr, 10.0, 1000.0, -36.0);
    CHECK (std::abs (m.getReadings().integratedLufs + 23.0f) < 0.1f, "gated integrated %.2f, expected -23", m.getReadings().integratedLufs);

    // Silence is below the absolute gate and must not pull the number down
    scope::MasteringMeters q;
    q.prepare (sr);
    feedSine (q, sr, 20.0, 1000.0, -20.0);
    feedSine (q, sr, 20.0, 1000.0, -200.0);
    CHECK (std::abs (q.getReadings().integratedLufs + 20.0f) < 0.1f, "integrated with silence %.2f, expected -20", q.getReadings().integratedLufs);
}

static void testTruePeak()
{
    // A sine at a quarter of the sample rate, shifted 45 degrees, has samples at 0.707 of its real peak.
    const double sr = 48000.0;
    scope::MasteringMeters m;
    m.prepare (sr);
    feedSine (m, sr, 1.0, sr / 4.0, 0.0, pi / 4.0);
    const auto& r = m.getReadings();
    CHECK (std::abs (r.samplePeakDb[0] + 3.01f) < 0.1f, "sample peak %.2f, expected -3.01", r.samplePeakDb[0]);
    CHECK (std::abs (r.truePeakDb[0]) < 0.3f, "true peak %.2f dB, expected about 0", r.truePeakDb[0]);

    // At a low frequency true peak and sample peak agree
    scope::MasteringMeters q;
    q.prepare (sr);
    feedSine (q, sr, 1.0, 100.0, -6.0);
    CHECK (std::abs (q.getReadings().truePeakDb[0] - q.getReadings().samplePeakDb[0]) < 0.1f, "100 Hz true peak and sample peak differ");
}

static void testStereoField()
{
    const double sr = 48000.0;
    scope::MasteringMeters mono, inverted, single;
    mono.prepare (sr); inverted.prepare (sr); single.prepare (sr);
    feedSine (mono, sr, 2.0, 440.0, -12.0);
    feedSine (inverted, sr, 2.0, 440.0, -12.0, 0.0, true);
    feedSine (single, sr, 2.0, 440.0, -12.0, 0.0, false, true);

    CHECK (mono.getReadings().correlation > 0.99f, "mono correlation %.3f", mono.getReadings().correlation);
    CHECK (mono.getReadings().widthPercent < 1.0f, "mono width %.1f%%", mono.getReadings().widthPercent);
    CHECK (inverted.getReadings().correlation < -0.99f, "inverted correlation %.3f", inverted.getReadings().correlation);
    CHECK (inverted.getReadings().widthPercent > 900.0f, "inverted width %.1f%%", inverted.getReadings().widthPercent);
    CHECK (std::abs (single.getReadings().widthPercent - 100.0f) < 1.0f, "one-sided width %.1f%%", single.getReadings().widthPercent);
    CHECK (std::abs (mono.getReadings().rmsDb[0] + 15.01f) < 0.2f, "RMS %.2f dB, expected -15.01", mono.getReadings().rmsDb[0]);
}

int main()
{
    testLoudnessSine (44100.0);
    testLoudnessSine (48000.0);
    testLoudnessSine (96000.0);
    testGating();
    testTruePeak();
    testStereoField();
    if (failures == 0) std::printf ("All meter tests passed\n");
    return failures == 0 ? 0 : 1;
}
