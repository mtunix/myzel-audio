#include "dsp/analysis/AutoLoop.h"

#include "dsp/analysis/Fft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <numeric>

namespace agate::analysis
{

namespace
{
    struct Candidate
    {
        std::int64_t s = 0, e = 0;
        double ncc = 0.0;
    };

    /** scipy.signal.find_peaks (x, distance): local maxima, a flat top at its middle, then the higher of two closer than `distance` kept. */
    std::vector<std::int64_t> findPeaks (const std::vector<double>& x, std::int64_t distance)
    {
        std::vector<std::int64_t> peaks;
        const auto n = (std::int64_t) x.size();
        for (std::int64_t i = 1; i < n - 1; ++i)
        {
            if (! (x[(size_t) (i - 1)] < x[(size_t) i]))
                continue;
            auto ahead = i + 1;
            while (ahead < n - 1 && juce::exactlyEqual (x[(size_t) ahead], x[(size_t) i]))
                ++ahead;
            if (x[(size_t) ahead] < x[(size_t) i])
            {
                peaks.push_back ((i + ahead - 1) / 2);
                i = ahead;
            }
        }

        if (distance <= 1 || peaks.size() < 2)
            return peaks;

        std::vector<size_t> byHeight (peaks.size());
        std::iota (byHeight.begin(), byHeight.end(), size_t (0));
        std::stable_sort (byHeight.begin(), byHeight.end(), [&] (size_t a, size_t b) { return x[(size_t) peaks[a]] < x[(size_t) peaks[b]]; });
        std::vector<bool> keep (peaks.size(), true);
        for (auto it = byHeight.rbegin(); it != byHeight.rend(); ++it)
        {
            const auto j = *it;
            if (! keep[j])
                continue;
            for (auto k = (std::int64_t) j - 1; k >= 0 && peaks[j] - peaks[(size_t) k] < distance; --k)
                keep[(size_t) k] = false;
            for (auto k = j + 1; k < peaks.size() && peaks[k] - peaks[j] < distance; ++k)
                keep[k] = false;
        }

        std::vector<std::int64_t> kept;
        for (size_t i = 0; i < peaks.size(); ++i)
            if (keep[i])
                kept.push_back (peaks[i]);
        return kept;
    }

    double periodOf (double rate, double f0) noexcept { return f0 > 0.0 ? rate / f0 : 0.01 * rate; }

    /** Integer search of s within ±2 for the smallest value and slope step at the seam (the prototype's refine). */
    std::int64_t refine (const std::vector<float>& y, std::int64_t s, std::int64_t e) noexcept
    {
        const auto at = [&] (std::int64_t i) { return (double) y[(size_t) i]; };
        double best = std::numeric_limits<double>::infinity();
        auto chosen = s;
        for (std::int64_t ds = -2; ds <= 2; ++ds)
        {
            const auto s2 = s + ds;
            if (s2 < 1 || s2 >= (std::int64_t) y.size())
                continue;
            const auto err = std::abs (at (s2) - at (e)) + std::abs ((at (s2) - at (s2 - 1)) - (at (e) - at (e - 1)));
            if (err < best)
            {
                best = err;
                chosen = s2;
            }
        }
        return chosen;
    }
} // namespace

std::int64_t corrCrossfade (std::int64_t s, std::int64_t e, std::int64_t stableStart, double ncc, double rate, double f0) noexcept
{
    const auto p = periodOf (rate, f0);
    const auto x = std::min ({ 0.25 * (double) (e - s), (double) (s - stableStart), std::max (0.01 * rate, 4.0 * p) * (1.0 + 50.0 * (1.0 - ncc)) });
    return std::max<std::int64_t> (0, (std::int64_t) x);
}

double crossfadeCorrelation (const std::vector<float>& y, std::int64_t s, std::int64_t e, std::int64_t x) noexcept
{
    if (x <= 0 || s - x < 0 || e > (std::int64_t) y.size())
        return 1.0;

    double ma = 0.0, mb = 0.0;
    for (std::int64_t i = 0; i < x; ++i)
    {
        ma += y[(size_t) (e - x + i)];
        mb += y[(size_t) (s - x + i)];
    }
    ma /= (double) x;
    mb /= (double) x;
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (std::int64_t i = 0; i < x; ++i)
    {
        const auto a = (double) y[(size_t) (e - x + i)] - ma, b = (double) y[(size_t) (s - x + i)] - mb;
        ab += a * b;
        aa += a * a;
        bb += b * b;
    }
    return ab / std::sqrt (std::max (aa * bb, 1.0e-30));
}

double correlatedGain (double alpha, double r) noexcept
{
    const auto a = std::clamp (alpha, 0.0, 1.0);
    const auto c = std::clamp (r, -0.5, 1.0);
    return a / std::sqrt (std::max ((1.0 - a) * (1.0 - a) + 2.0 * c * a * (1.0 - a) + a * a, 1.0e-12));
}

std::vector<double> bakedLoopBody (const std::vector<float>& y, const LoopCandidate& c)
{
    std::vector<double> body ((size_t) (c.end - c.start));
    for (std::int64_t i = c.start; i < c.end; ++i)
        body[(size_t) (i - c.start)] = y[(size_t) i];

    // The end fades into the material before the start (a pre-loop crossfade), as the player plays it.
    const auto x = c.crossfade;
    for (std::int64_t i = 0; i < x; ++i)
    {
        const auto alpha = ((double) i + 0.5) / (double) x;
        const auto gIn = correlatedGain (alpha, c.r), gOut = correlatedGain (1.0 - alpha, c.r);
        body[(size_t) (c.end - c.start - x + i)] = gOut * y[(size_t) (c.end - x + i)] + gIn * y[(size_t) (c.start - x + i)];
    }
    return body;
}

std::vector<LoopCandidate> findLoops (const LoopSearch& in, int count, const CancelToken& cancel)
{
    if (in.mono == nullptr || in.rate <= 0.0)
        return {};
    const auto& y = *in.mono;
    const auto fs = in.rate;
    const auto a = in.stableStart, b = std::min<std::int64_t> (in.stableEnd, (std::int64_t) y.size());
    const auto p = periodOf (fs, in.f0);

    const auto half = (std::int64_t) std::max (2.0 * p, 0.010 * fs);
    const auto span = (double) (b - a);
    const auto eLo = (std::int64_t) ((double) b - 0.3 * span), eHi = b - half - 1;
    const auto sLo = (std::int64_t) ((double) a + 0.1 * span) + half;
    const auto minLength = (std::int64_t) std::max (0.1 * fs, 8.0 * p);
    if (b - a < 4 || eHi <= eLo || sLo - half < 0)
        return {};

    constexpr int endPoints = 24, perEnd = 4;
    std::vector<std::int64_t> ends;
    for (int k = 0; k < endPoints; ++k)
        ends.push_back ((std::int64_t) ((double) eLo + (double) k * (double) (eHi - eLo) / (double) (endPoints - 1)));

    const auto sHiMax = ends.back() - minLength;
    if (sHiMax <= sLo + 2)
        return {};

    // One segment for every end point: y[sLo − h, sHiMax + h); its spectrum is shared, each template's is not.
    const auto segFirst = sLo - half;
    const auto segLength = sHiMax + half - segFirst;
    const auto window = 2 * half;
    const Fft fft (nextPowerOfTwo ((size_t) (segLength + window)));
    const auto n = fft.size();

    std::vector<std::complex<double>> segSpectrum (n), work (n);
    for (std::int64_t i = 0; i < segLength; ++i)
        segSpectrum[(size_t) i] = { (double) y[(size_t) (segFirst + i)], 0.0 };
    fft.forward (segSpectrum.data());

    std::vector<double> cumulative ((size_t) segLength + 1, 0.0);
    for (std::int64_t i = 0; i < segLength; ++i)
        cumulative[(size_t) i + 1] = cumulative[(size_t) i] + (double) y[(size_t) (segFirst + i)] * (double) y[(size_t) (segFirst + i)];

    // The guards (NOTES.md, Auto-loop, Match): no window 60 dB below the stable part's mean, NCC within [−1, 1].
    double stableEnergy = 0.0;
    for (auto i = a; i < b; ++i)
        stableEnergy += (double) y[(size_t) i] * (double) y[(size_t) i];
    const auto floorEnergy = 1.0e-6 * stableEnergy / (double) (b - a) * (double) window;
    constexpr double guarded = -2.0;

    std::vector<Candidate> out;
    std::vector<double> c;
    for (const auto e : ends)
    {
        if (cancel.cancelled())
            return {};
        const auto sHi = e - minLength;
        if (sHi <= sLo + 2)
            continue;

        double tt = 0.0;
        std::fill (work.begin(), work.end(), std::complex<double> {});
        for (std::int64_t j = 0; j < window; ++j)
        {
            const auto v = (double) y[(size_t) (e - half + j)];
            work[(size_t) j] = { v, 0.0 };
            tt += v * v;
        }
        if (tt < floorEnergy)
            continue;
        fft.forward (work.data());
        for (size_t k = 0; k < n; ++k)
            work[k] = segSpectrum[k] * std::conj (work[k]);
        fft.inverse (work.data());

        const auto count0 = sHi - sLo;
        c.assign ((size_t) count0, 0.0);
        for (std::int64_t k = 0; k < count0; ++k)
        {
            const auto energy = cumulative[(size_t) (k + window)] - cumulative[(size_t) k];
            if (energy < floorEnergy)
            {
                c[(size_t) k] = guarded;
                continue;
            }
            const auto num = work[(size_t) k].real() / (double) n;
            c[(size_t) k] = std::clamp (num / std::sqrt (std::max (energy * tt, 1.0e-30)), -1.0, 1.0);
        }

        auto peaks = findPeaks (c, std::max<std::int64_t> (1, (std::int64_t) (p * 0.8)));
        peaks.erase (std::remove_if (peaks.begin(), peaks.end(), [&] (std::int64_t k) { return c[(size_t) k] <= guarded; }), peaks.end());
        std::stable_sort (peaks.begin(), peaks.end(), [&] (std::int64_t u, std::int64_t v) { return c[(size_t) u] > c[(size_t) v]; });
        for (size_t i = 0; i < peaks.size() && i < (size_t) perEnd; ++i)
            out.push_back ({ sLo + peaks[i], e, c[(size_t) peaks[i]] });
    }
    if (out.empty())
        return {};

    // Seam error 1 − NCC in octave buckets above the best; within a bucket the longer loop first.
    double bestNcc = -1.0;
    for (const auto& k : out)
        bestNcc = std::max (bestNcc, k.ncc);
    const auto best = std::max (1.0e-6, 1.0 - bestNcc);
    const auto bucket = [best] (double ncc) { return (int) std::ceil (std::log2 (std::max (1.0e-6, 1.0 - ncc) / best - 1.0e-9)); };
    std::stable_sort (out.begin(), out.end(), [&] (const Candidate& u, const Candidate& v)
                      {
                          const auto bu = bucket (u.ncc), bv = bucket (v.ncc);
                          if (bu != bv)
                              return bu < bv;
                          return (u.e - u.s) > (v.e - v.s);
                      });

    // A candidate within one period of an earlier one at both ends is dropped.
    std::vector<Candidate> kept;
    for (const auto& k : out)
    {
        const bool distinct = std::all_of (kept.begin(), kept.end(), [&] (const Candidate& q)
                                           { return std::abs ((double) (k.s - q.s)) > p || std::abs ((double) (k.e - q.e)) > p; });
        if (distinct)
            kept.push_back (k);
    }

    std::vector<LoopCandidate> result;
    for (size_t i = 0; i < kept.size() && (int) i < count; ++i)
    {
        LoopCandidate loop;
        loop.end = kept[i].e;
        loop.start = refine (y, kept[i].s, kept[i].e);
        loop.ncc = (float) kept[i].ncc;
        loop.crossfade = corrCrossfade (loop.start, loop.end, a, kept[i].ncc, fs, in.f0);
        loop.r = (float) std::clamp (crossfadeCorrelation (y, loop.start, loop.end, loop.crossfade), -0.5, 1.0);
        result.push_back (loop);
    }
    return result;
}

void runLoopStage (StageContext& ctx)
{
    LoopResult result;
    const auto& pitch = ctx.result.pitch;
    if (pitch.has_value() && pitch->voiced && pitch->stableEnd > pitch->stableStart)
    {
        LoopSearch search;
        search.mono = &ctx.audio.mono;
        search.rate = ctx.audio.rate;
        search.stableStart = pitch->stableStart - ctx.audio.offset;
        search.stableEnd = pitch->stableEnd - ctx.audio.offset;
        search.f0 = pitch->trackerF0;
        result.candidates = findLoops (search, keptLoopCandidates, ctx.cancel);
        for (auto& c : result.candidates)
        {
            c.start += ctx.audio.offset;
            c.end += ctx.audio.offset;
        }
    }
    if (ctx.progress != nullptr)
        ctx.progress->store (1.0f, std::memory_order_relaxed);
    ctx.result.loop = std::move (result);
}

} // namespace agate::analysis
