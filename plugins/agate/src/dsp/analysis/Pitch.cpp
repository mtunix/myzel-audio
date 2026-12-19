#include "dsp/analysis/Pitch.h"

#include "dsp/analysis/Fft.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>

namespace agate::analysis
{

namespace
{
    constexpr double hopSeconds = 0.004;
    constexpr double centsPerBin = 10.0;
    constexpr int thresholds = 100;
    constexpr double absoluteMinimumWeight = 0.01;
    constexpr int maxJumpBins = 25;
    constexpr double switchProbability = 0.01;
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr int cancelStride = 64;

    struct Frames
    {
        int tauMin = 0, tauMax = 0, w = 0, l = 0, hop = 0;
    };

    Frames frameParams (double fs)
    {
        Frames p;
        p.tauMax = (int) std::ceil (fs / pitchFMin);
        p.tauMin = std::max (2, (int) std::floor (fs / pitchFMax));
        p.w = p.tauMax;
        p.l = p.w + p.tauMax + 2;
        p.hop = std::max (1, (int) std::nearbyint (hopSeconds * fs));
        return p;
    }

    /** numpy's median: the mean of the two middle values for an even count. */
    double median (std::vector<double> v)
    {
        if (v.empty())
            return nan;
        const auto n = v.size();
        std::sort (v.begin(), v.end());
        return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
    }

    struct Vertex
    {
        double position, value;
    };

    /** The prototype's parabolic: the vertex through y[i − 1], y[i], y[i + 1], kept only within ±1 sample. */
    Vertex parabolic (const double* y, int size, int i)
    {
        if (i <= 0 || i >= size - 1)
            return { (double) i, y[i] };
        const auto a = y[i - 1], b = y[i], c = y[i + 1];
        const auto den = a - 2.0 * b + c;
        if (std::fpclassify (den) == FP_ZERO)
            return { (double) i, b };
        const auto off = 0.5 * (a - c) / den;
        if (! (off >= -1.0 && off <= 1.0))
            return { (double) i, b };
        return { i + off, b - 0.25 * (a - c) * off };
    }

    /** Beta (2, 18) CDF: the regularised incomplete beta for integer parameters. */
    double betaCdf (double x)
    {
        const auto q = 1.0 - x;
        return 1.0 - std::pow (q, 19.0) - 19.0 * x * std::pow (q, 18.0);
    }

    struct Candidate
    {
        double f, p;
    };

    /** Everything the tracker computes per frame. */
    struct Track
    {
        Frames params;
        double fs = 0.0;
        int frames = 0;
        std::vector<double> dn;             // frames × (tauMax + 1), d′
        std::vector<double> rms;
        std::vector<std::vector<Candidate>> candidates;
        std::vector<double> f0;             // NaN when unvoiced
        bool cancelled = false;

        const double* row (int t) const noexcept { return dn.data() + (std::size_t) t * (std::size_t) (params.tauMax + 1); }
    };

    std::vector<double> padded (const std::vector<double>& x, int l)
    {
        auto y = x;
        if ((int) y.size() < l)
            y.resize ((std::size_t) l, 0.0);
        return y;
    }

    int frameCount (std::size_t length, const Frames& p)
    {
        const auto extra = (std::int64_t) length - p.l;
        return 1 + (int) std::max<std::int64_t> (0, extra >= 0 ? extra / p.hop : -1);
    }

    void yinFrames (const std::vector<double>& input, double fs, Track& tr, const CancelToken& cancel)
    {
        tr.params = frameParams (fs);
        tr.fs = fs;
        const auto& p = tr.params;
        const auto x = padded (input, p.l);
        tr.frames = frameCount (input.size(), p);
        const auto width = (std::size_t) (p.tauMax + 1);
        tr.dn.assign ((std::size_t) tr.frames * width, 1.0);
        tr.rms.assign ((std::size_t) tr.frames, 0.0);
        tr.candidates.assign ((std::size_t) tr.frames, {});

        std::vector<double> sValues (thresholds), weights (thresholds);
        for (int i = 0; i < thresholds; ++i)
        {
            const auto s0 = (double) i * 0.01, s1 = (double) (i + 1) * 0.01;
            sValues[(std::size_t) i] = s1;
            weights[(std::size_t) i] = betaCdf (s1) - betaCdf (s0);
        }

        const Fft fft (nextPowerOfTwo ((std::size_t) (p.l + p.w)));
        const auto n = fft.size();
        std::vector<std::complex<double>> z (n), prod (n);
        std::vector<double> c ((std::size_t) p.l + 1), d (width), dnRow (width);
        std::vector<int> troughs;
        std::vector<double> probs;

        for (int t = 0; t < tr.frames; ++t)
        {
            if (t % cancelStride == 0 && cancel.cancelled())
            {
                tr.cancelled = true;
                return;
            }

            const auto* fr = x.data() + (std::size_t) t * (std::size_t) p.hop;

            // Two real transforms in one: a (the first W samples) in the real part, the frame in the imaginary.
            for (std::size_t j = 0; j < n; ++j)
                z[j] = { j < (std::size_t) p.w ? fr[j] : 0.0, j < (std::size_t) p.l ? fr[j] : 0.0 };
            fft.forward (z.data());
            for (std::size_t k = 0; k < n; ++k)
            {
                const auto zk = z[k], zn = std::conj (z[(n - k) & (n - 1)]);
                const auto a = 0.5 * (zk + zn);
                const auto b = std::complex<double> (0.0, -0.5) * (zk - zn);
                prod[k] = std::conj (a) * b;
            }
            fft.inverse (prod.data());

            c[0] = 0.0;
            for (int j = 0; j < p.l; ++j)
                c[(std::size_t) j + 1] = c[(std::size_t) j] + fr[j] * fr[j];
            const auto e0 = c[(std::size_t) p.w];
            for (int tau = 0; tau <= p.tauMax; ++tau)
            {
                const auto r = prod[(std::size_t) tau].real() / (double) n;
                const auto et = c[(std::size_t) (tau + p.w)] - c[(std::size_t) tau];
                d[(std::size_t) tau] = std::max (e0 + et - 2.0 * r, 0.0);
            }
            d[0] = 0.0;
            tr.rms[(std::size_t) t] = std::sqrt (e0 / (double) p.w);

            dnRow[0] = 1.0;
            double cumulative = 0.0;
            for (int tau = 1; tau <= p.tauMax; ++tau)
            {
                cumulative += d[(std::size_t) tau];
                dnRow[(std::size_t) tau] = cumulative > 0.0 ? d[(std::size_t) tau] * tau / cumulative : 1.0;
            }
            std::copy (dnRow.begin(), dnRow.end(), tr.dn.begin() + (std::ptrdiff_t) ((std::size_t) t * width));

            troughs.clear();
            for (int tau = p.tauMin + 1; tau <= p.tauMax - 2; ++tau)
                if (dnRow[(std::size_t) tau] < dnRow[(std::size_t) tau - 1] && dnRow[(std::size_t) tau] <= dnRow[(std::size_t) tau + 1])
                    troughs.push_back (tau);
            if (troughs.empty())
                continue;

            probs.assign (troughs.size(), 0.0);
            std::size_t globalMin = 0;
            for (std::size_t k = 1; k < troughs.size(); ++k)
                if (dnRow[(std::size_t) troughs[k]] < dnRow[(std::size_t) troughs[globalMin]])
                    globalMin = k;
            double unmatched = 0.0;
            for (int i = 0; i < thresholds; ++i)
            {
                bool found = false;
                for (std::size_t k = 0; k < troughs.size(); ++k)
                {
                    if (dnRow[(std::size_t) troughs[k]] < sValues[(std::size_t) i])
                    {
                        probs[k] += weights[(std::size_t) i];
                        found = true;
                        break;
                    }
                }
                if (! found)
                    unmatched += weights[(std::size_t) i];
            }
            probs[globalMin] += absoluteMinimumWeight * unmatched;

            auto& out = tr.candidates[(std::size_t) t];
            for (std::size_t k = 0; k < troughs.size(); ++k)
            {
                if (probs[k] <= 0.0)
                    continue;
                // The trough is found on d′, its position refined on the raw difference d.
                const auto lag = parabolic (d.data(), (int) width, troughs[k]).position;
                out.push_back ({ fs / lag, probs[k] });
            }
        }
    }

    void viterbi (Track& tr, const CancelToken& cancel)
    {
        const auto nb = (int) std::ceil (1200.0 * std::log2 (pitchFMax / pitchFMin) / centsPerBin) + 1;
        const auto states = 2 * nb;
        const auto frames = tr.frames;
        tr.f0.assign ((std::size_t) frames, nan);
        if (frames == 0)
            return;

        auto observation = [&] (int t, std::vector<double>& lo)
        {
            std::fill (lo.begin(), lo.end(), 1e-12);
            double total = 0.0;
            for (const auto& c : tr.candidates[(std::size_t) t])
            {
                const auto b = (int) std::nearbyint (1200.0 * std::log2 (c.f / pitchFMin) / centsPerBin);
                if (b >= 0 && b < nb)
                {
                    lo[(std::size_t) b] += c.p;
                    total += c.p;
                }
            }
            const auto unvoiced = std::max (0.0, 1.0 - total) / nb;
            for (int b = nb; b < states; ++b)
                lo[(std::size_t) b] += unvoiced;
            for (auto& v : lo)
                v = std::log (v);
        };

        constexpr int span = 2 * maxJumpBins + 1;
        double tri[span];
        double triSum = 0.0;
        for (int o = -maxJumpBins; o <= maxJumpBins; ++o)
            triSum += tri[o + maxJumpBins] = (double) (maxJumpBins + 1 - std::abs (o));
        double logTri[span];
        for (int o = 0; o < span; ++o)
            logTri[o] = std::log (tri[o] / triSum);
        const auto logSwitch = std::log (switchProbability), logStay = std::log (1.0 - switchProbability);

        std::vector<double> lo ((std::size_t) states), delta ((std::size_t) states), next ((std::size_t) states);
        std::vector<double> best[2] = { std::vector<double> ((std::size_t) nb), std::vector<double> ((std::size_t) nb) };
        std::vector<int> from[2] = { std::vector<int> ((std::size_t) nb), std::vector<int> ((std::size_t) nb) };
        std::vector<std::uint16_t> back ((std::size_t) frames * (std::size_t) states, 0);

        observation (0, lo);
        for (int s = 0; s < states; ++s)
            delta[(std::size_t) s] = lo[(std::size_t) s] - std::log ((double) states);

        for (int t = 1; t < frames; ++t)
        {
            if (t % cancelStride == 0 && cancel.cancelled())
            {
                tr.cancelled = true;
                return;
            }
            for (int h = 0; h < 2; ++h)
            {
                const auto* src = delta.data() + h * nb;
                for (int i = 0; i < nb; ++i)
                {
                    // From bin i − o to bin i, offsets in the prototype's order (−J … +J), the first maximum kept.
                    auto m = -std::numeric_limits<double>::infinity();
                    int arg = -1;
                    for (int o = -maxJumpBins; o <= maxJumpBins; ++o)
                    {
                        const auto j = i - o;
                        if (j < 0 || j >= nb)
                            continue;
                        const auto v = src[j] + logTri[o + maxJumpBins];
                        if (arg < 0 || v > m)
                        {
                            m = v;
                            arg = j;
                        }
                    }
                    best[h][(std::size_t) i] = m;
                    from[h][(std::size_t) i] = arg + h * nb;
                }
            }
            auto* row = back.data() + (std::size_t) t * (std::size_t) states;
            for (int h = 0; h < 2; ++h)
            {
                for (int i = 0; i < nb; ++i)
                {
                    const auto stay = best[h][(std::size_t) i] + logStay;
                    const auto sw = best[1 - h][(std::size_t) i] + logSwitch;
                    const auto s = (std::size_t) (h * nb + i);
                    if (stay >= sw)
                    {
                        next[s] = stay;
                        row[s] = (std::uint16_t) from[h][(std::size_t) i];
                    }
                    else
                    {
                        next[s] = sw;
                        row[s] = (std::uint16_t) from[1 - h][(std::size_t) i];
                    }
                }
            }
            observation (t, lo);
            for (int s = 0; s < states; ++s)
                delta[(std::size_t) s] = next[(std::size_t) s] + lo[(std::size_t) s];
        }

        std::vector<int> path ((std::size_t) frames);
        path.back() = (int) (std::max_element (delta.begin(), delta.end()) - delta.begin());
        for (int t = frames - 1; t > 0; --t)
            path[(std::size_t) t - 1] = back[(std::size_t) t * (std::size_t) states + (std::size_t) path[(std::size_t) t]];

        for (int t = 0; t < frames; ++t)
        {
            const auto s = path[(std::size_t) t];
            if (s >= nb)
                continue;
            const auto fb = pitchFMin * std::pow (2.0, s * centsPerBin / 1200.0);
            double bestF = fb, bestP = -1.0;
            for (const auto& c : tr.candidates[(std::size_t) t])
            {
                const auto cents = std::abs (1200.0 * std::log2 (c.f / fb));
                if (cents <= centsPerBin * 1.5 && c.p > bestP)
                {
                    bestF = c.f;
                    bestP = c.p;
                }
            }
            tr.f0[(std::size_t) t] = bestF;
        }
    }

    /** The stable part's frame indices (NOTES.md, The stable part). */
    std::vector<int> stablePart (const std::vector<double>& f0, const std::vector<double>& rms, int hop, double fs)
    {
        const auto n = (int) f0.size();
        std::vector<char> voiced ((std::size_t) n);
        bool any = false;
        for (int i = 0; i < n; ++i)
            any |= (voiced[(std::size_t) i] = ! std::isnan (f0[(std::size_t) i])) != 0;
        if (! any)
            return {};

        std::vector<double> level ((std::size_t) n), energy ((std::size_t) n);
        auto maxLevel = -std::numeric_limits<double>::infinity(), maxVoiced = maxLevel;
        for (int i = 0; i < n; ++i)
        {
            level[(std::size_t) i] = 20.0 * std::log10 (std::max (rms[(std::size_t) i], 1e-12));
            energy[(std::size_t) i] = rms[(std::size_t) i] * rms[(std::size_t) i];
            maxLevel = std::max (maxLevel, level[(std::size_t) i]);
            if (voiced[(std::size_t) i])
                maxVoiced = std::max (maxVoiced, level[(std::size_t) i]);
        }
        int onset = 0;
        while (onset < n && ! (level[(std::size_t) onset] > maxLevel - 40.0))
            ++onset;
        const auto skip = onset + (int) std::nearbyint (0.05 * fs / hop);

        std::vector<char> ok ((std::size_t) n);
        int count = 0;
        for (int i = 0; i < n; ++i)
        {
            ok[(std::size_t) i] = voiced[(std::size_t) i] && level[(std::size_t) i] >= maxVoiced - 20.0 && i >= skip;
            count += ok[(std::size_t) i];
        }
        if (count < 3)
            ok = voiced;

        std::vector<double> cents ((std::size_t) n, nan);
        std::vector<int> members;
        for (int i = 0; i < n; ++i)
            if (ok[(std::size_t) i])
            {
                cents[(std::size_t) i] = 1200.0 * std::log2 (f0[(std::size_t) i] / 440.0);
                members.push_back (i);
            }
        auto sorted = members;
        std::stable_sort (sorted.begin(), sorted.end(), [&] (int a, int b) { return cents[(std::size_t) a] < cents[(std::size_t) b]; });
        std::vector<double> cw (sorted.size());
        double acc = 0.0;
        for (std::size_t k = 0; k < sorted.size(); ++k)
            cw[k] = acc += energy[(std::size_t) sorted[k]];
        const auto half = 0.5 * cw.back();
        const auto pos = (std::size_t) (std::lower_bound (cw.begin(), cw.end(), half) - cw.begin());
        const auto reference = cents[(std::size_t) sorted[std::min (pos, sorted.size() - 1)]];

        std::vector<char> good ((std::size_t) n);
        for (int i = 0; i < n; ++i)
            good[(std::size_t) i] = ok[(std::size_t) i] && std::abs (cents[(std::size_t) i] - reference) <= 50.0;

        struct Run { int first, last; };
        std::vector<Run> runs;
        int start = -1, last = -1;
        for (int i = 0; i < n; ++i)
        {
            if (! good[(std::size_t) i])
                continue;
            if (start < 0)
                start = last = i;
            else if (i - last <= 3 + 1)
                last = i;
            else
            {
                runs.push_back ({ start, last });
                start = last = i;
            }
        }
        if (start >= 0)
            runs.push_back ({ start, last });
        if (runs.empty())
            return members;

        auto runEnergy = [&] (const Run& r)
        {
            double e = 0.0;
            for (int i = r.first; i <= r.last; ++i)
                if (good[(std::size_t) i])
                    e += energy[(std::size_t) i];
            return e;
        };
        auto chosen = runs.front();
        auto chosenEnergy = runEnergy (chosen);
        for (std::size_t k = 1; k < runs.size(); ++k)
        {
            const auto e = runEnergy (runs[k]);
            if (e > chosenEnergy)
            {
                chosen = runs[k];
                chosenEnergy = e;
            }
        }
        std::vector<int> idx;
        for (int i = chosen.first; i <= chosen.last; ++i)
            if (good[(std::size_t) i])
                idx.push_back (i);
        return idx;
    }

    double medianLog (const std::vector<double>& f0, const std::vector<int>& idx)
    {
        std::vector<double> logs;
        logs.reserve (idx.size());
        for (auto i : idx)
            logs.push_back (std::log (f0[(std::size_t) i]));
        return std::exp (median (std::move (logs)));
    }

    /** Mean over the frames of the minimum of d′ at the rounded lag ± 1. */
    double meanDPrime (const Track& tr, const std::vector<int>& idx, double tau)
    {
        const auto i = (int) std::nearbyint (tau);
        if (i < std::max (1, tr.params.tauMin - 1) || i >= tr.params.tauMax - 1 || idx.empty())
            return nan;
        double sum = 0.0;
        for (auto t : idx)
        {
            const auto* y = tr.row (t);
            sum += std::min ({ y[i - 1], y[i], y[i + 1] });
        }
        return sum / (double) idx.size();
    }

    struct Spectrum
    {
        std::vector<double> db;     // bins 0 … n/2
        std::size_t n = 0;
    };

    /** Up to 2 s of the stable part, mean removed, Hann window, zero-padded to ≥ 4× its length (NOTES.md, Octave check). */
    std::optional<Spectrum> stableSpectrum (const std::vector<double>& x, double fs, double t0, double t1)
    {
        const auto a = (std::int64_t) (t0 * fs);
        const auto b = std::min ((std::int64_t) (t1 * fs), a + (std::int64_t) (2.0 * fs));
        const auto end = std::min<std::int64_t> (b, (std::int64_t) x.size());
        const auto length = end - a;
        if (length < (std::int64_t) (0.1 * fs) || a < 0)
            return std::nullopt;
        std::vector<double> seg (x.begin() + a, x.begin() + end);
        const auto mean = std::accumulate (seg.begin(), seg.end(), 0.0) / (double) seg.size();
        const auto window = hanning (seg.size());
        for (std::size_t k = 0; k < seg.size(); ++k)
            seg[k] = (seg[k] - mean) * window[k];

        Spectrum s;
        s.n = nextPowerOfTwo (seg.size() * 4);
        const Fft fft (s.n);
        std::vector<std::complex<double>> bins;
        fft.realForward (seg.data(), seg.size(), bins);
        s.db.resize (bins.size());
        for (std::size_t k = 0; k < bins.size(); ++k)
            s.db[k] = 20.0 * std::log10 (std::abs (bins[k]) + 1e-30);
        return s;
    }

    struct Partial
    {
        double level, prominence;
    };

    /** The partial near fk in a ±30 cent band, its prominence over the median level within ±spacing/2. */
    std::optional<Partial> partial (const Spectrum& s, double fs, double fk, double spacing)
    {
        const auto n = (double) s.n;
        const auto size = (std::int64_t) s.db.size();
        const auto lo = (std::int64_t) (fk * std::pow (2.0, -30.0 / 1200.0) * n / fs);
        const auto hi = (std::int64_t) std::ceil (fk * std::pow (2.0, 30.0 / 1200.0) * n / fs) + 1;
        if (hi >= size || hi - lo < 3)
            return std::nullopt;
        auto peak = s.db[(std::size_t) lo];
        for (auto k = lo + 1; k < hi; ++k)
            peak = std::max (peak, s.db[(std::size_t) k]);
        const auto nb = 0.5 * spacing;
        const auto a = std::max<std::int64_t> (0, (std::int64_t) ((fk - nb) * n / fs));
        const auto b = std::min<std::int64_t> (size, (std::int64_t) std::ceil ((fk + nb) * n / fs) + 1);
        std::vector<double> around (s.db.begin() + a, s.db.begin() + b);
        return Partial { peak, peak - median (std::move (around)) };
    }

    std::optional<Partial> counting (const Spectrum& s, double fs, double fk, double spacing)
    {
        auto p = partial (s, fs, fk, spacing);
        if (p && p->prominence >= 10.0)
            return p;
        return std::nullopt;
    }

    /** The octave factor (NOTES.md, Octave check). */
    double spectralOctave (const Spectrum& s, double fs, double f)
    {
        constexpr double floorDb = -25.0;
        double factor = 1.0;
        bool halved = false;
        for (int pass = 0; pass < 2; ++pass)
        {
            const auto g = f * factor;
            auto top = -300.0;
            for (int k = 1; k <= 8; ++k)
                if (k * g < 0.45 * fs)
                    if (auto p = counting (s, fs, k * g, g))
                        top = std::max (top, p->level);
            bool halve = false;
            for (int m = 0; m < 4; ++m)
            {
                const auto fk = (2 * m + 1) * g / 2.0;
                if (fk < 0.45 * fs)
                    if (auto p = counting (s, fs, fk, g / 2.0); p && p->level >= top + floorDb)
                        halve = true;
            }
            if (g / 2.0 >= pitchFMin && halve)
            {
                factor /= 2.0;
                halved = true;
                continue;
            }
            break;
        }
        if (! halved)
        {
            for (int m : { 2, 3 })
            {
                if (m * f > pitchFMax)
                    continue;
                auto onMax = -std::numeric_limits<double>::infinity();
                bool anyOn = false;
                std::vector<std::optional<Partial>> off;
                for (int k = 1; k <= 4 * m; ++k)
                {
                    if (! (k * f < 0.45 * fs))
                        continue;
                    auto p = counting (s, fs, k * f, f);
                    if (k % m == 0)
                    {
                        if (p)
                        {
                            anyOn = true;
                            onMax = std::max (onMax, p->level);
                        }
                    }
                    else
                        off.push_back (p);
                }
                if (anyOn && std::all_of (off.begin(), off.end(), [&] (const auto& p) { return ! p || p->level < onMax + floorDb; }))
                {
                    factor = (double) m;
                    break;
                }
            }
        }
        return factor;
    }

    /** Fine tune over period multiples (NOTES.md, Fine tune). */
    double periodRefine (const Track& tr, const std::vector<double>& f0, const std::vector<int>& idx, double f, double fTracker)
    {
        const auto fs = tr.fs;
        const auto tauMax = tr.params.tauMax;
        const auto width = tauMax + 1;
        const auto m = std::max (1, std::min (8, (int) (0.5 * tauMax * f / fs)));
        std::vector<double> logs;
        for (auto t : idx)
        {
            const auto ft = f0[(std::size_t) t] * (f / fTracker);
            const auto lag = m * fs / ft;
            const auto w = std::max (1, std::min (m / 2 + 2, (int) (fs / ft / 3.0)));
            const auto lo = (int) lag - w, hi = (int) lag + w + 2;
            if (lo < 2 || hi >= width - 1)
                continue;
            const auto* y = tr.row (t);
            auto i = lo;
            for (int k = lo + 1; k < hi; ++k)
                if (y[k] < y[i])
                    i = k;
            const auto tt = parabolic (y, width, i).position;
            logs.push_back (std::log (fs * m / tt));
        }
        if (logs.empty())
            return f;
        return std::exp (median (std::move (logs)));
    }

    /** McLeod's normalised square difference per frame (NOTES.md, MPM fallback): f0 (NaN below clarity 0.8) and RMS. */
    void mpmTrack (const std::vector<double>& input, double fs, std::vector<double>& f0, std::vector<double>& rms, const CancelToken& cancel)
    {
        const auto p = frameParams (fs);
        const auto x = padded (input, p.l);
        const auto frames = frameCount (input.size(), p);
        f0.assign ((std::size_t) frames, nan);
        rms.assign ((std::size_t) frames, 0.0);
        const Fft fft (nextPowerOfTwo ((std::size_t) (2 * p.l)));
        const auto n = fft.size();
        std::vector<std::complex<double>> z (n);
        std::vector<double> c ((std::size_t) p.l + 1), nsdf ((std::size_t) p.tauMax + 1);
        std::vector<int> keys;

        for (int t = 0; t < frames; ++t)
        {
            if (t % cancelStride == 0 && cancel.cancelled())
                return;
            const auto* fr = x.data() + (std::size_t) t * (std::size_t) p.hop;
            for (std::size_t j = 0; j < n; ++j)
                z[j] = { j < (std::size_t) p.l ? fr[j] : 0.0, 0.0 };
            fft.forward (z.data());
            for (auto& v : z)
                v = std::norm (v);
            fft.inverse (z.data());

            c[0] = 0.0;
            for (int j = 0; j < p.l; ++j)
                c[(std::size_t) j + 1] = c[(std::size_t) j] + fr[j] * fr[j];
            rms[(std::size_t) t] = std::sqrt (c[(std::size_t) p.l] / p.l);
            for (int tau = 0; tau <= p.tauMax; ++tau)
            {
                const auto r = z[(std::size_t) tau].real() / (double) n;
                const auto m = (c[(std::size_t) p.l] - c[(std::size_t) tau]) + c[(std::size_t) (p.l - tau)];
                nsdf[(std::size_t) tau] = m > 0.0 ? 2.0 * r / m : 0.0;
            }

            // Key maxima: the highest point of each positive lobe from tau_min, over lags 0 … tau_max − 1.
            keys.clear();
            const auto size = p.tauMax;
            int k = 1;
            while (k < size)
            {
                while (k < size && ! (nsdf[(std::size_t) k - 1] < 0.0 && nsdf[(std::size_t) k] >= 0.0))
                    ++k;
                if (k >= size)
                    break;
                const auto up = k;
                int down = up + 1;
                while (down < size && ! (nsdf[(std::size_t) down - 1] >= 0.0 && nsdf[(std::size_t) down] < 0.0))
                    ++down;
                if (down >= size)
                    break;
                const auto lo = std::max (up, p.tauMin);
                if (down > lo)
                {
                    auto best = lo;
                    for (int j = lo + 1; j < down; ++j)
                        if (nsdf[(std::size_t) j] > nsdf[(std::size_t) best])
                            best = j;
                    keys.push_back (best);
                }
                k = up + 1;
            }
            if (keys.empty())
                continue;
            auto highest = nsdf[(std::size_t) keys[0]];
            for (auto key : keys)
                highest = std::max (highest, nsdf[(std::size_t) key]);
            int chosen = keys[0];
            for (auto key : keys)
                if (nsdf[(std::size_t) key] >= 0.9 * highest)
                {
                    chosen = key;
                    break;
                }
            const auto v = parabolic (nsdf.data(), (int) nsdf.size(), chosen);
            if (v.value >= 0.8)
                f0[(std::size_t) t] = fs / v.position;
        }
    }

    std::vector<double> toDouble (const std::vector<float>& x, std::size_t limit)
    {
        const auto n = std::min (x.size(), limit);
        return std::vector<double> (x.begin(), x.begin() + (std::ptrdiff_t) n);
    }

    std::vector<float> halfBandDown (const std::vector<float>& x)
    {
        // A 63-tap half-band (Kaiser β 8): passband to 0.4 of the new Nyquist, the analysis range's top an octave below.
        constexpr int taps = 63, centre = taps / 2;
        static const auto h = []
        {
            std::array<double, taps> k {};
            const auto bessel = [] (double v)
            {
                double sum = 1.0, term = 1.0;
                for (int i = 1; i < 30; ++i)
                {
                    term *= (v / (2.0 * i)) * (v / (2.0 * i));
                    sum += term;
                }
                return sum;
            };
            constexpr double beta = 8.0;
            for (int i = 0; i < taps; ++i)
            {
                const auto m = i - centre;
                const auto r = (double) m / centre;
                const auto win = bessel (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel (beta);
                const auto sinc = m == 0 ? 0.5 : std::sin (std::numbers::pi * m / 2.0) / (std::numbers::pi * m);
                k[(std::size_t) i] = sinc * win;
            }
            return k;
        }();
        std::vector<float> y (x.size() / 2);
        for (std::size_t o = 0; o < y.size(); ++o)
        {
            double acc = 0.0;
            const auto c = (std::int64_t) (2 * o);
            for (int i = 0; i < taps; ++i)
            {
                const auto j = c + i - centre;
                if (j >= 0 && j < (std::int64_t) x.size())
                    acc += h[(std::size_t) i] * x[(std::size_t) j];
            }
            y[o] = (float) acc;
        }
        return y;
    }

    double normalisedCorrelation (const std::vector<double>& x, std::size_t length, int tau)
    {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (std::size_t j = 0; j < length; ++j)
        {
            const auto a = x[j], b = x[j + (std::size_t) tau];
            xy += a * b;
            xx += a * a;
            yy += b * b;
        }
        return (xx > 0.0 && yy > 0.0) ? xy / std::sqrt (xx * yy) : 0.0;
    }
}

KeyAndCents keyOf (double f) noexcept
{
    const auto m = 69.0 + 12.0 * std::log2 (f / 440.0);
    KeyAndCents k;
    k.key = (int) std::nearbyint (m);
    k.cents = 100.0 * (m - k.key);
    return k;
}

std::vector<float> decimateForPitch (const std::vector<float>& mono, double rate, double& outRate)
{
    outRate = rate;
    auto y = mono;
    while (outRate > 48000.0 + 1.0)
    {
        y = halfBandDown (y);
        outRate *= 0.5;
    }
    return y;
}

PitchDetail analysePitch (const std::vector<float>& monoIn, double rateIn, const PitchOptions& options, const CancelToken& cancel)
{
    PitchDetail out;
    double fs = rateIn;
    const auto decimated = decimateForPitch (monoIn, rateIn, fs);
    const auto factor = rateIn / fs;
    out.rate = fs;
    const auto x = toDouble (decimated, (std::size_t) (options.maxSeconds * fs));
    if (x.empty())
        return out;

    Track tr;
    yinFrames (x, fs, tr, cancel);
    if (tr.cancelled)
        return out;
    viterbi (tr, cancel);
    if (tr.cancelled)
        return out;

    auto idx = stablePart (tr.f0, tr.rms, tr.params.hop, fs);
    std::vector<double> frameF0 = tr.f0;
    out.trackerStable = idx.size() >= 10;
    if (! idx.empty())
        out.trackerF0 = medianLog (tr.f0, idx);

    if (! out.trackerStable || options.alwaysRunMpm)
    {
        std::vector<double> mf0, mrms;
        mpmTrack (x, fs, mf0, mrms, cancel);
        if (cancel.cancelled())
            return out;
        const auto midx = stablePart (mf0, mrms, tr.params.hop, fs);
        if (! midx.empty())
            out.mpmF0 = medianLog (mf0, midx);
        if (! out.trackerStable && (double) midx.size() * hopSeconds >= 0.1)
        {
            idx = midx;
            frameF0 = mf0;
            out.result.fromMpm = true;
        }
    }
    if (idx.empty())
        return out;

    const auto f = medianLog (frameF0, idx);
    const auto hop = tr.params.hop;
    const auto t0 = idx.front() * hop / fs, t1 = idx.back() * hop / fs;
    const auto spectrum = stableSpectrum (x, fs, t0, t1);
    double octave = 1.0;
    if (spectrum)
        octave = spectralOctave (*spectrum, fs, f);
    const auto fine = periodRefine (tr, frameF0, idx, f * octave, f);

    auto& r = out.result;
    r.trackerF0 = f;
    r.octaveFactor = octave;
    out.octaveFactor = octave;
    r.f0 = fine;
    out.stableFrames = (int) idx.size();
    r.stableSeconds = (double) idx.size() * hopSeconds;
    r.meanDPrime = meanDPrime (tr, idx, fs / f);
    r.stableStart = (std::int64_t) std::llround ((double) idx.front() * hop * factor);
    r.stableEnd = (std::int64_t) std::llround ((double) idx.back() * hop * factor);

    const auto kc = keyOf (fine);
    r.rootKey = kc.key;
    r.cents = (float) kc.cents;
    r.fineTune = (float) (std::nearbyint (-kc.cents * 10.0) / 10.0);
    r.voiced = std::isfinite (fine) && kc.key >= 21 && kc.key <= 108;
    r.confident = r.voiced && r.stableSeconds >= 0.10 && r.meanDPrime <= 0.20;

    if (options.labelHz > 0.0 && spectrum)
    {
        const auto fl = options.labelHz;
        auto& audit = out.audit;
        std::vector<std::optional<Partial>> ps;
        for (int k = 1; k <= 6; ++k)
            if (k * fl < 0.45 * fs)
                ps.push_back (counting (*spectrum, fs, k * fl, fl));
        auto top = -std::numeric_limits<double>::infinity();
        for (auto& p : ps)
            if (p)
                top = std::max (top, p->level);
        if (std::isfinite (top))
        {
            audit.measured = true;
            for (std::size_t k = 0; k < ps.size(); ++k)
                if (ps[k] && (k + 1) % 2 == 1)
                    audit.oddDb = std::max (audit.oddDb, ps[k]->level - top);
            for (int m : { 1, 3, 5 })
                if (m * fl / 2.0 < 0.45 * fs && fl / 2.0 >= 20.0)
                    if (auto p = counting (*spectrum, fs, m * fl / 2.0, fl / 2.0))
                        audit.subDb = std::max (audit.subDb, p->level - top);
        }
    }
    return out;
}

void runPitchStage (StageContext& context)
{
    auto detail = analysePitch (context.audio.mono, context.audio.rate, {}, context.cancel);
    auto r = detail.result;
    r.stableStart += context.audio.offset;
    r.stableEnd += context.audio.offset;
    context.result.pitch = r;
}

Periodicity periodicityOfLabel (const std::vector<float>& mono, double rateIn, double labelHz)
{
    Periodicity out;
    double fs = rateIn;
    const auto decimated = decimateForPitch (mono, rateIn, fs);
    std::vector<double> x (decimated.begin(), decimated.end());
    const auto block = std::max<std::size_t> (1, (std::size_t) std::nearbyint (0.01 * fs));
    const auto blocks = x.size() / block;
    if (blocks < 2 || labelHz <= 0.0)
        return out;

    std::vector<double> level (blocks);
    auto top = -std::numeric_limits<double>::infinity();
    for (std::size_t b = 0; b < blocks; ++b)
    {
        double e = 0.0;
        for (std::size_t j = 0; j < block; ++j)
            e += x[b * block + j] * x[b * block + j];
        level[b] = 10.0 * std::log10 (std::max (e / (double) block, 1e-24));
        top = std::max (top, level[b]);
    }
    std::size_t onset = 0;
    while (onset < blocks && ! (level[onset] > top - 40.0))
        ++onset;
    const auto firstBlock = onset + 5;                                  // 50 ms after the onset
    auto lastBlock = std::min (blocks, firstBlock + 100);               // at most 1 s
    for (auto b = firstBlock; b < lastBlock; ++b)
        if (level[b] < top - 20.0)
        {
            lastBlock = b;
            break;
        }
    if (lastBlock <= firstBlock)
        return out;

    const auto period = fs / labelHz;
    const auto widen = std::pow (2.0, 1.0 / 24.0);
    const auto maxLag = (int) std::ceil (2.0 * period * widen) + 1;
    const auto start = firstBlock * block;
    const auto span = (lastBlock - firstBlock) * block;
    if (span < (std::size_t) std::max (0.1 * fs, 4.0 * period) || start + span > x.size())
        return out;
    std::vector<double> seg (x.begin() + (std::ptrdiff_t) start, x.begin() + (std::ptrdiff_t) (start + span));
    const auto mean = std::accumulate (seg.begin(), seg.end(), 0.0) / (double) seg.size();
    for (auto& v : seg)
        v -= mean;
    if ((std::size_t) maxLag >= seg.size())
        return out;
    const auto length = seg.size() - (std::size_t) maxLag;

    auto around = [&] (double t)
    {
        const auto lo = std::max (1, (int) std::nearbyint (t / widen)), hi = std::min (maxLag, (int) std::nearbyint (t * widen));
        auto best = -1.0;
        for (int tau = lo; tau <= hi; ++tau)
            best = std::max (best, normalisedCorrelation (seg, length, tau));
        return best;
    };

    out.measured = true;
    out.atPeriod = around (period);
    out.atDouble = around (2.0 * period);
    out.halfMeasured = period / 2.0 >= 4.0;
    if (out.halfMeasured)
        out.atHalf = around (period / 2.0);

    if (out.atDouble - out.atPeriod >= 0.2)
        out.verdict = Periodicity::Verdict::octaveBelow;
    else if (out.halfMeasured && out.atHalf >= 0.8 && out.atHalf >= out.atPeriod - 0.05)
        out.verdict = Periodicity::Verdict::octaveAbove;
    else
        out.verdict = Periodicity::Verdict::label;
    return out;
}

} // namespace agate::analysis
