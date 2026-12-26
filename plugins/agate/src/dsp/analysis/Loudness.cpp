#include "dsp/analysis/Loudness.h"

#include "dsp/analysis/Fft.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace agate::analysis
{

namespace
{
    constexpr double minusInfinity = -std::numeric_limits<double>::infinity();

    struct Biquad
    {
        double b0, b1, b2, a1, a2;

        /** Direct form II transposed, as scipy.signal.lfilter. */
        void run (std::vector<double>& x) const noexcept
        {
            double z1 = 0.0, z2 = 0.0;
            for (auto& v : x)
            {
                const auto in = v;
                const auto out = b0 * in + z1;
                z1 = b1 * in - a1 * out + z2;
                z2 = b2 * in - a2 * out;
                v = out;
            }
        }
    };

    /**
        K-weighting at any rate from the analogue prototype the Recommendation's 48 kHz coefficients
        imply (NOTES.md, Velocity layers; the constants are the M0 prototype's).
    */
    std::pair<Biquad, Biquad> kWeighting (double fs)
    {
        // Below twice the shelf's corner the transform has no stable shelf, and the file nothing for it to raise.
        Biquad shelf { 1.0, 0.0, 0.0, 0.0, 0.0 }, highPass {};
        if (const double f0 = 1681.974450955533; fs > 2.0 * f0)
        {
            const double g = 3.999843853973347, q = 0.7071752369554196;
            const auto k = std::tan (std::numbers::pi * f0 / fs);
            const auto vh = std::pow (10.0, g / 20.0);
            const auto vb = std::pow (vh, 0.4996667741545416);
            const auto a0 = 1.0 + k / q + k * k;
            shelf = { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                      2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        }
        {
            const double f0 = 38.13547087602444, q = 0.5003270373238773;
            const auto k = std::tan (std::numbers::pi * f0 / fs);
            const auto a0 = 1.0 + k / q + k * k;
            highPass = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        }
        return { shelf, highPass };
    }

    /** Block powers: Σ over channels of the K-weighted mean square of each block. */
    std::vector<double> blockPowers (const std::vector<std::vector<float>>& channels, double fs, double block, double step)
    {
        if (channels.empty() || channels.front().empty())
            return {};
        const auto [shelf, highPass] = kWeighting (fs);
        const auto length = (std::int64_t) channels.front().size();
        const auto b = (std::int64_t) std::nearbyint (block * fs);
        const auto s = (std::int64_t) std::nearbyint (step * fs);
        const auto n = 1 + std::max<std::int64_t> (0, length >= b ? (length - b) / s : -1);
        std::vector<double> z ((std::size_t) n, 0.0);
        std::vector<double> y;
        for (const auto& ch : channels)
        {
            y.assign (ch.begin(), ch.end());
            shelf.run (y);
            highPass.run (y);
            for (std::int64_t i = 0; i < n; ++i)
            {
                const auto a = i * s;
                const auto e = std::min (length, a + b);
                double sum = 0.0;
                for (auto j = a; j < e; ++j)
                    sum += y[(std::size_t) j] * y[(std::size_t) j];
                z[(std::size_t) i] += e > a ? sum / (double) (e - a) : 0.0;
            }
        }
        return z;
    }

    double lufs (double power) noexcept { return -0.691 + 10.0 * std::log10 (std::max (power, 1e-20)); }
}

namespace
{
    template <typename T>
    double gatedLoudness (const std::vector<T>& blocks, double gain)
    {
        double sum = 0.0;
        int count = 0;
        for (auto b : blocks)
        {
            const auto p = (double) b * gain;
            if (lufs (p) > -70.0)
            {
                sum += p;
                ++count;
            }
        }
        if (count == 0)
            return minusInfinity;
        const auto relative = -0.691 + 10.0 * std::log10 (sum / count) - 10.0;
        double gated = 0.0;
        int kept = 0;
        for (auto b : blocks)
        {
            const auto p = (double) b * gain;
            const auto l = lufs (p);
            if (l > -70.0 && l > relative)
            {
                gated += p;
                ++kept;
            }
        }
        return -0.691 + 10.0 * std::log10 (gated / kept);
    }
}

double integratedLoudness (const std::vector<float>& blocks, double gain)
{
    return gatedLoudness (blocks, gain);
}

double integratedLoudness (const std::vector<std::vector<float>>& channels, double rate)
{
    return gatedLoudness (blockPowers (channels, rate, 0.4, 0.1), 1.0);
}

double attackLoudness (const std::vector<std::vector<float>>& channels, double rate, double tau)
{
    constexpr double step = 0.05;
    const auto z = blockPowers (channels, rate, 0.4, step);
    if (z.empty())
        return minusInfinity;
    auto top = minusInfinity;
    bool any = false;
    for (auto p : z)
    {
        top = std::max (top, lufs (p));
        any |= lufs (p) > -70.0;
    }
    if (! any)
        return minusInfinity;
    std::size_t onset = 0;
    while (onset < z.size() && ! (lufs (z[onset]) > top - 20.0))
        ++onset;
    double num = 0.0, den = 0.0;
    for (auto i = onset; i < z.size(); ++i)
    {
        if (! (lufs (z[i]) > -70.0))
            continue;
        const auto w = std::exp (-(double) (i - onset) * step / tau);
        num += w * z[i];
        den += w;
    }
    return -0.691 + 10.0 * std::log10 (num / den);
}

double peakDb (const std::vector<std::vector<float>>& channels)
{
    float peak = 0.0f;
    for (const auto& ch : channels)
        for (auto v : ch)
            peak = std::max (peak, std::abs (v));
    return 20.0 * std::log10 (std::max ((double) peak, 1e-12));
}

double onsetCentroid (const std::vector<float>& mono, double rate)
{
    const auto n = (std::int64_t) mono.size();
    if (n == 0)
        return 0.0;
    // numpy.convolve (x², ones (L), "same"): a running sum over [i − L + 1 + (L − 1) / 2, i + (L − 1) / 2].
    const auto l = std::max<std::int64_t> (1, (std::int64_t) (0.005 * rate));
    const auto shift = (l - 1) / 2;
    std::vector<double> sq ((std::size_t) n + 1, 0.0);
    for (std::int64_t i = 0; i < n; ++i)
        sq[(std::size_t) i + 1] = sq[(std::size_t) i] + (double) mono[(std::size_t) i] * mono[(std::size_t) i];
    auto energy = [&] (std::int64_t i)
    {
        const auto hi = std::min (n, i + shift + 1), lo = std::max<std::int64_t> (0, i + shift + 1 - l);
        return hi > lo ? sq[(std::size_t) hi] - sq[(std::size_t) lo] : 0.0;
    };
    double top = 0.0;
    for (std::int64_t i = 0; i < n; ++i)
        top = std::max (top, energy (i));
    std::int64_t onset = 0;
    while (onset < n && ! (energy (onset) > top * 1e-4))
        ++onset;
    if (onset >= n)
        return 0.0;

    const auto end = std::min (n, onset + (std::int64_t) (0.5 * rate));
    std::vector<double> seg (mono.begin() + onset, mono.begin() + end);
    const auto w = hanning (seg.size());
    for (std::size_t k = 0; k < seg.size(); ++k)
        seg[k] *= w[k];
    const auto mags = dftMagnitudes (seg);
    double num = 0.0, den = 0.0;
    for (std::size_t k = 0; k < mags.size(); ++k)
    {
        num += mags[k] * ((double) k * rate / (double) seg.size());
        den += mags[k];
    }
    return num / std::max (den, 1e-12);
}

LoudnessResult measureLoudness (const Audio& audio)
{
    LoudnessResult r;
    r.integrated = integratedLoudness (audio.channels, audio.rate);
    r.attack = attackLoudness (audio.channels, audio.rate);
    r.peakDb = peakDb (audio.channels);
    r.centroid = onsetCentroid (audio.mono, audio.rate);
    for (auto p : blockPowers (audio.channels, audio.rate, 0.4, 0.1))
        r.blockPowers.push_back ((float) p);
    return r;
}

void runLoudnessStage (StageContext& context)
{
    context.result.loudness = measureLoudness (context.audio);
}

float normaliseGainDb (double integrated, double target) noexcept
{
    if (! std::isfinite (integrated))
        return 0.0f;
    return (float) std::clamp (target - integrated, -96.0, 24.0);
}

float normaliseGainDb (const LoudnessResult& r, double target)
{
    if (! std::isfinite (r.integrated) || r.blockPowers.empty())
        return normaliseGainDb (r.integrated, target);
    // Fixed point on the gated loudness; the gates make it piecewise, so keep the closest iterate.
    auto gain = std::clamp (target - r.integrated, -96.0, 24.0);
    auto best = gain;
    auto bestError = std::numeric_limits<double>::infinity();
    for (int i = 0; i < 8; ++i)
    {
        const auto level = gatedLoudness (r.blockPowers, std::pow (10.0, gain / 10.0));
        if (! std::isfinite (level))
            break;
        const auto error = std::abs (target - level);
        if (error < bestError)
        {
            bestError = error;
            best = gain;
        }
        if (error < 1.0e-4)
            break;
        gain = std::clamp (gain + target - level, -96.0, 24.0);
    }
    return (float) best;
}

} // namespace agate::analysis
