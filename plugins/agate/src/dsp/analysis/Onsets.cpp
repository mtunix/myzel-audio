#include "dsp/analysis/Onsets.h"

#include "dsp/analysis/AutoLoop.h"
#include "dsp/analysis/Fft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace agate::analysis
{

namespace
{
    /** A triangular quarter-tone filter over FFT bins [lo, mid, hi], peak 1 at mid (not area-normalised). */
    struct Band
    {
        int lo = 0, mid = 0, hi = 0;
    };

    std::vector<Band> quarterToneBands (int fftSize, double rate)
    {
        const auto fMax = std::min (16000.0, rate / 2.0);
        const auto bins = fftSize / 2 + 1;
        std::vector<int> centres;
        for (int j = -200; j < 200; ++j)
        {
            const auto f = 440.0 * std::exp2 ((double) j / 24.0);
            if (f < 27.5 || f > fMax)
                continue;
            // numpy's round: halves to even.
            const auto bin = (int) std::nearbyint (f * fftSize / rate);
            if (bin < bins && (centres.empty() || centres.back() != bin))
                centres.push_back (bin);
        }

        std::vector<Band> bands;
        for (size_t i = 0; i + 2 < centres.size(); ++i)
            bands.push_back ({ centres[i], centres[i + 1], centres[i + 2] });
        return bands;
    }

    double bandWeight (const Band& b, int k) noexcept
    {
        if (k < b.lo || k > b.hi)
            return 0.0;
        if (k == b.mid)
            return 1.0;
        if (k < b.mid)
            return (double) (k - b.lo) / (double) (b.mid - b.lo);
        return 1.0 - (double) (k - b.mid) / (double) (b.hi - b.mid);
    }

    constexpr int preMax = 6, postMax = 6, preAvg = 20, postAvg = 14;      // round (t · 200) of 30, 30, 100, 70 ms
    constexpr double combineFrames = 0.03 * onsetFramesPerSecond;
} // namespace

std::vector<double> superFlux (const std::vector<float>& mono, double rate, int* lag, const CancelToken& cancel)
{
    const auto n = (int) std::exp2 (std::nearbyint (std::log2 (2048.0 * rate / 44100.0)));
    const auto hop = rate / onsetFramesPerSecond;
    const auto length = (std::int64_t) mono.size();
    const auto frames = (std::int64_t) std::ceil ((double) length / hop);

    // numpy.hanning (N + 1) without its last point: the periodic Hann.
    std::vector<double> window ((size_t) n);
    for (int k = 0; k < n; ++k)
        window[(size_t) k] = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * (double) k / (double) n);
    int above = 0;
    while (! (window[(size_t) above] > 0.5))
        ++above;
    const auto mu = std::max (1, (int) std::floor (((double) n / 2.0 - (double) above) / hop + 0.5));
    if (lag != nullptr)
        *lag = mu;

    const auto bands = quarterToneBands (n, rate);
    const auto numBands = bands.size();
    const Fft fft ((size_t) n);
    std::vector<std::complex<double>> spectrum ((size_t) n);
    std::vector<double> magnitude ((size_t) n / 2 + 1);
    std::vector<std::vector<double>> logBands ((size_t) frames, std::vector<double> (numBands));

    for (std::int64_t i = 0; i < frames; ++i)
    {
        if ((i & 63) == 0 && cancel.cancelled())
            return {};
        // Frame i covers x[start − N/2, start + N/2): the signal padded by N/2 in front.
        const auto start = (std::int64_t) ((double) i * hop) - n / 2;
        for (int k = 0; k < n; ++k)
        {
            const auto t = start + k;
            const auto v = t >= 0 && t < length ? (double) mono[(size_t) t] : 0.0;
            spectrum[(size_t) k] = { v * window[(size_t) k], 0.0 };
        }
        fft.forward (spectrum.data());
        for (size_t k = 0; k < magnitude.size(); ++k)
            magnitude[k] = std::abs (spectrum[k]);

        auto& row = logBands[(size_t) i];
        for (size_t m = 0; m < numBands; ++m)
        {
            const auto& b = bands[m];
            double sum = 0.0;
            for (int k = b.lo; k <= b.hi; ++k)
                sum += magnitude[(size_t) k] * bandWeight (b, k);
            row[m] = std::log10 (sum + 1.0);
        }
    }

    // The difference to the maximum over ±1 band of the frame μ before (the vibrato suppression).
    std::vector<double> odf ((size_t) frames, 0.0);
    for (std::int64_t i = mu; i < frames; ++i)
    {
        const auto& now = logBands[(size_t) i];
        const auto& before = logBands[(size_t) (i - mu)];
        double sum = 0.0;
        for (size_t m = 0; m < numBands; ++m)
        {
            auto widest = before[m];
            if (m > 0)
                widest = std::max (widest, before[m - 1]);
            if (m + 1 < numBands)
                widest = std::max (widest, before[m + 1]);
            sum += std::max (0.0, now[m] - widest);
        }
        odf[(size_t) i] = sum;
    }
    return odf;
}

std::vector<OdfPeak> odfPeaks (const std::vector<double>& odf)
{
    std::vector<OdfPeak> peaks;
    const auto n = (std::int64_t) odf.size();
    for (std::int64_t i = 0; i < n; ++i)
    {
        const auto v = odf[(size_t) i];
        bool isMax = true;
        for (auto j = std::max<std::int64_t> (0, i - preMax); j < std::min (n, i + postMax + 1) && isMax; ++j)
            isMax = ! (v < odf[(size_t) j]);
        if (! isMax)
            continue;

        const auto lo = std::max<std::int64_t> (0, i - preAvg), hi = std::min (n, i + postAvg + 1);
        double mean = 0.0;
        for (auto j = lo; j < hi; ++j)
            mean += odf[(size_t) j];
        mean /= (double) (hi - lo);
        peaks.push_back ({ i, v - mean });
    }
    return peaks;
}

double deltaOf (double sensitivityPercent) noexcept
{
    return 0.4 * std::exp2 ((50.0 - std::clamp (sensitivityPercent, 0.0, 100.0)) / 12.5);
}

std::vector<std::int64_t> pickOnsets (const std::vector<OdfPeak>& peaks, double delta)
{
    std::vector<std::int64_t> onsets;
    double last = -1.0e9;
    for (const auto& p : peaks)
    {
        if (p.height < delta || (double) p.frame - last <= combineFrames)
            continue;
        onsets.push_back (p.frame);
        last = (double) p.frame;
    }
    return onsets;
}

std::vector<double> onsetSeconds (const std::vector<std::int64_t>& frames)
{
    std::vector<double> t;
    t.reserve (frames.size());
    for (const auto f : frames)
        t.push_back ((double) f / onsetFramesPerSecond);
    return t;
}

std::int64_t sliceStart (const std::vector<float>& y, double rate, std::int64_t odfFrame) noexcept
{
    const auto n = (std::int64_t) y.size();
    if (n == 0)
        return 0;
    const auto onset = std::clamp<std::int64_t> ((std::int64_t) std::llround ((double) odfFrame * rate / onsetFramesPerSecond), 0, n - 1);
    const auto w = std::max<std::int64_t> (1, std::llround (0.001 * rate));
    const auto back = std::llround (0.020 * rate);
    // A centred 2048-frame window sees a sharp attack up to two hops before it: search 10 ms past the onset too.
    const auto ahead = std::llround (0.010 * rate);

    // The 1 ms RMS envelope centred on each frame, compared as energy; of the frames within 1 dB of the
    // least, the latest, so a flat floor before a hit does not pull the start back by 20 ms.
    const auto first = std::max<std::int64_t> (0, onset - back);
    const auto last = std::min<std::int64_t> (n - 1, onset + ahead);
    std::vector<double> energy ((size_t) (last - first + 1));
    for (auto f = first; f <= last; ++f)
    {
        double e = 0.0;
        for (auto k = f - w / 2; k < f - w / 2 + w; ++k)
            if (k >= 0 && k < n)
                e += (double) y[(size_t) k] * (double) y[(size_t) k];
        energy[(size_t) (f - first)] = e;
    }
    const auto least = *std::min_element (energy.begin(), energy.end());
    auto quietest = first;
    for (auto f = last; f >= first; --f)
        if (energy[(size_t) (f - first)] <= least * 1.2589254117941673)
        {
            quietest = f;
            break;
        }

    for (auto k = quietest; k >= std::max<std::int64_t> (1, quietest - w); --k)
        if (juce::exactlyEqual (y[(size_t) k], 0.0f) || ((y[(size_t) (k - 1)] < 0.0f) != (y[(size_t) k] < 0.0f)))
            return k;
    return quietest;
}

void runOnsetStage (StageContext& ctx)
{
    const auto& audio = ctx.audio;
    const auto odf = superFlux (audio.mono, audio.rate, nullptr, ctx.cancel);
    if (ctx.progress != nullptr)
        ctx.progress->store (0.9f, std::memory_order_relaxed);

    OnsetResult result;
    for (const auto& p : odfPeaks (odf))
        result.peaks.push_back ({ sliceStart (audio.mono, audio.rate, p.frame) + audio.offset, (float) p.height });
    if (ctx.progress != nullptr)
        ctx.progress->store (1.0f, std::memory_order_relaxed);
    ctx.result.onsets = std::move (result);
}

void addTimeStages (Stages& stages)
{
    stages.onsets = runOnsetStage;
    stages.loop = runLoopStage;
}

//==============================================================================
OnsetScore scoreOnsets (std::vector<double> det, std::vector<double> ref, double window)
{
    std::sort (det.begin(), det.end());
    std::sort (ref.begin(), ref.end());
    std::vector<bool> used (det.size(), false);
    OnsetScore s;
    for (const auto r : ref)
    {
        auto j = (size_t) (std::lower_bound (det.begin(), det.end(), r - window) - det.begin());
        std::ptrdiff_t best = -1;
        for (; j < det.size() && det[j] <= r + window; ++j)
            if (! used[j] && (best < 0 || std::abs (det[j] - r) < std::abs (det[(size_t) best] - r)))
                best = (std::ptrdiff_t) j;
        if (best >= 0)
        {
            used[(size_t) best] = true;
            ++s.truePositives;
        }
    }
    s.falsePositives = (int) det.size() - s.truePositives;
    s.falseNegatives = (int) ref.size() - s.truePositives;
    s.precision = (double) s.truePositives / (double) std::max (1, s.truePositives + s.falsePositives);
    s.recall = (double) s.truePositives / (double) std::max (1, s.truePositives + s.falseNegatives);
    s.f = 2.0 * s.precision * s.recall / std::max (1.0e-12, s.precision + s.recall);
    return s;
}

std::vector<double> combineOnsets (std::vector<double> t, double width)
{
    std::sort (t.begin(), t.end());
    std::vector<double> out;
    for (const auto v : t)
        if (out.empty() || v - out.back() > width)
            out.push_back (v);
    return out;
}

} // namespace agate::analysis
