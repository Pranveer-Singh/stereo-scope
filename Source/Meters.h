#pragma once
// Mastering meters for a stereo signal. No JUCE dependency, so it can be unit tested on its own.
//
//  * Loudness (ITU-R BS.1770 / EBU R128): momentary (400 ms), short-term (3 s) and gated integrated.
//  * True peak, estimated with 4x oversampling, and plain sample peak.
//  * RMS per channel.
//  * Stereo correlation (-1 out of phase, 0 unrelated, +1 mono) and stereo width (side vs mid level).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace scope
{

inline float gainToDb (double g, float floorDb = -144.0f)
{
    return g > 0.0 ? std::max (floorDb, (float) (20.0 * std::log10 (g))) : floorDb;
}

// Loudness in LUFS from a mean-square value of the K-weighted signal (summed over channels).
inline float powerToLufs (double p, float floorDb = -144.0f)
{
    return p > 0.0 ? std::max (floorDb, (float) (-0.691 + 10.0 * std::log10 (p))) : floorDb;
}

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

// The two-stage K-weighting filter from BS.1770, with coefficients worked out for any sample rate.
struct KWeighting
{
    Biquad shelf, highpass;

    void prepare (double sr)
    {
        const double pi = 3.14159265358979323846;
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / sr);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / sr);
            const double a0 = 1.0 + K / Q + K * K;
            highpass.b0 = 1.0;
            highpass.b1 = -2.0;
            highpass.b2 = 1.0;
            highpass.a1 = 2.0 * (K * K - 1.0) / a0;
            highpass.a2 = (1.0 - K / Q + K * K) / a0;
        }
        reset();
    }
    double process (double x) { return highpass.process (shelf.process (x)); }
    void reset() { shelf.reset(); highpass.reset(); }
};

// Estimates inter-sample peaks by upsampling 4x with a windowed-sinc polyphase filter.
class TruePeak
{
public:
    static constexpr int phases = 4, tapsPerPhase = 12;

    TruePeak()
    {
        const int total = phases * tapsPerPhase;
        const double pi = 3.14159265358979323846;
        const double centre = (total - 1) / 2.0;
        std::array<double, phases> sums {};
        for (int n = 0; n < total; ++n)
        {
            const double t = (n - centre) / phases;            // in input samples
            const double sinc = std::abs (t) < 1e-9 ? 1.0 : std::sin (pi * t * 0.9) / (pi * t * 0.9);
            const double w = 0.42 - 0.5 * std::cos (2.0 * pi * (n + 0.5) / total) + 0.08 * std::cos (4.0 * pi * (n + 0.5) / total);
            coeffs[n % phases][n / phases] = sinc * w;
            sums[n % phases] += sinc * w;
        }
        for (int p = 0; p < phases; ++p)
            for (auto& c : coeffs[p]) c /= sums[p];             // each phase has unity gain at DC
    }

    void reset() { history.fill (0.0); pos = 0; }

    // Returns the largest absolute value among the 4 interpolated points for this input sample.
    double process (double x)
    {
        history[pos] = x;
        double peak = 0.0;
        for (int p = 0; p < phases; ++p)
        {
            double acc = 0.0;
            for (int k = 0; k < tapsPerPhase; ++k)
                acc += coeffs[p][k] * history[(pos + tapsPerPhase - k) % tapsPerPhase];
            peak = std::max (peak, std::abs (acc));
        }
        pos = (pos + 1) % tapsPerPhase;
        return peak;
    }

private:
    std::array<std::array<double, tapsPerPhase>, phases> coeffs {};
    std::array<double, tapsPerPhase> history {};
    int pos = 0;
};

struct Readings
{
    float momentaryLufs  = -144.0f;
    float shortTermLufs  = -144.0f;
    float integratedLufs = -144.0f;
    float truePeakDb[2]  { -144.0f, -144.0f };   // highest since reset
    float samplePeakDb[2]{ -144.0f, -144.0f };   // highest since reset
    float rmsDb[2]       { -144.0f, -144.0f };   // over the last 300 ms or so
    float correlation    = 0.0f;
    float widthPercent   = 0.0f;                  // side RMS as a percentage of mid RMS
};

class MasteringMeters
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& k : kw) k.prepare (sr);
        blockLength = std::max (1, (int) std::lround (sr * 0.1));
        // ~300 ms time constant for RMS and correlation
        smoothing = 1.0 - std::exp (-1.0 / (0.3 * sr));
        // Room for three hours of gating blocks, so the audio thread does not allocate.
        gatingBlocks.reserve (10 * 60 * 60 * 3);
        reset();
    }

    void reset()
    {
        for (auto& k : kw) k.reset();
        for (auto& t : tp) t.reset();
        blockSum = 0.0;
        blockFill = 0;
        recentCount = recentPos = 0;
        gatingBlocks.clear();
        maxTrue[0] = maxTrue[1] = 0.0;
        maxSample[0] = maxSample[1] = 0.0;
        msL = msR = msLR = msM = msS = 0.0;
        readings = Readings {};
    }

    void process (const float* left, const float* right, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const double l = left[i], r = right[i];

            // Loudness: K-weighted energy, summed into 100 ms blocks
            const double kl = kw[0].process (l), kr = kw[1].process (r);
            blockSum += kl * kl + kr * kr;
            if (++blockFill == blockLength)
                finishBlock();

            // Peaks
            maxSample[0] = std::max (maxSample[0], std::abs (l));
            maxSample[1] = std::max (maxSample[1], std::abs (r));
            maxTrue[0] = std::max (maxTrue[0], std::max (std::abs (l), tp[0].process (l)));
            maxTrue[1] = std::max (maxTrue[1], std::max (std::abs (r), tp[1].process (r)));

            // RMS, correlation and width, smoothed with a one-pole filter
            const double m = 0.5 * (l + r), s = 0.5 * (l - r);
            msL  += smoothing * (l * l - msL);
            msR  += smoothing * (r * r - msR);
            msLR += smoothing * (l * r - msLR);
            msM  += smoothing * (m * m - msM);
            msS  += smoothing * (s * s - msS);
        }

        for (int c = 0; c < 2; ++c)
        {
            readings.truePeakDb[c]   = gainToDb (maxTrue[c]);
            readings.samplePeakDb[c] = gainToDb (maxSample[c]);
        }
        readings.rmsDb[0] = gainToDb (std::sqrt (std::max (0.0, msL)));
        readings.rmsDb[1] = gainToDb (std::sqrt (std::max (0.0, msR)));

        const double denom = std::sqrt (msL * msR);
        readings.correlation = denom > 1e-12 ? (float) std::clamp (msLR / denom, -1.0, 1.0) : 0.0f;
        readings.widthPercent = msM > 1e-12 ? (float) std::min (999.0, 100.0 * std::sqrt (msS / msM))
                                            : (msS > 1e-12 ? 999.0f : 0.0f);
    }

    const Readings& getReadings() const { return readings; }

private:
    void finishBlock()
    {
        recentBlocks[recentPos] = blockSum / blockLength;
        recentPos = (recentPos + 1) % recentBlocks.size();
        recentCount = std::min (recentCount + 1, recentBlocks.size());
        blockSum = 0.0;
        blockFill = 0;

        auto meanOfLast = [this] (size_t n)
        {
            n = std::min (n, recentCount);
            double sum = 0.0;
            for (size_t i = 1; i <= n; ++i)
                sum += recentBlocks[(recentPos + recentBlocks.size() - i) % recentBlocks.size()];
            return sum / (double) n;
        };

        if (recentCount >= 4)
        {
            const double momentary = meanOfLast (4);
            readings.momentaryLufs = powerToLufs (momentary);
            // Each 400 ms window, stepped every 100 ms (75 % overlap), is a gating block.
            if (gatingBlocks.size() < gatingBlocks.capacity())
                gatingBlocks.push_back (momentary);
            readings.integratedLufs = integrated();
        }
        if (recentCount >= 30)
            readings.shortTermLufs = powerToLufs (meanOfLast (30));
    }

    float integrated() const
    {
        // Absolute gate at -70 LUFS, then a relative gate 10 LU below the mean of what is left.
        const double absGate = std::pow (10.0, (-70.0 + 0.691) / 10.0);
        double sum = 0.0;
        size_t n = 0;
        for (double b : gatingBlocks)
            if (b > absGate) { sum += b; ++n; }
        if (n == 0) return -144.0f;

        const double relGate = (sum / (double) n) * std::pow (10.0, -10.0 / 10.0);
        double sum2 = 0.0;
        size_t n2 = 0;
        for (double b : gatingBlocks)
            if (b > absGate && b > relGate) { sum2 += b; ++n2; }
        return n2 > 0 ? powerToLufs (sum2 / (double) n2) : -144.0f;
    }

    double sr = 48000.0;
    KWeighting kw[2];
    TruePeak tp[2];
    int blockLength = 4800, blockFill = 0;
    double blockSum = 0.0, smoothing = 0.0;
    std::array<double, 30> recentBlocks {};
    size_t recentCount = 0, recentPos = 0;
    std::vector<double> gatingBlocks;
    double maxTrue[2] {}, maxSample[2] {};
    double msL = 0, msR = 0, msLR = 0, msM = 0, msS = 0;
    Readings readings;
};

} // namespace scope
