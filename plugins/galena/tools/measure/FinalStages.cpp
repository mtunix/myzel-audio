// The final-stage study (src/dsp/clip/NOTES.md, Final stages against the safety clip; issue #52).
// Every candidate runs offline on what the safety clip sees (the probe's "before"), so the shipped
// chain stays as it is; the margin candidates re-render with the oversampled stage's Ceiling lowered.

#include "FinalStages.h"

#include "common/dsp/FloatCompare.h"
#include "support/Corpus.h"
#include "support/MeasureKit.h"
#include "support/Rig.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <complex>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <numeric>
#include <numbers>
#include <stdexcept>

namespace galena::measure
{

namespace
{
    constexpr int fftSize = 16384;
    constexpr double ceilingDb = -6.0;
    constexpr int limiterSpans[] { 8, 32, 128, 480 };
    constexpr double limiterRelease = 0.05;    // s
    constexpr double margins[] { 1.0, 2.0, 3.0, 4.5, 6.0, 9.0, 12.0 };

    // ITU-R BS.1770-5, Annex 2: the 48-tap 4-phase interpolator; phase p, tap k is h[4k + p].
    constexpr double tpPhases[4][12] {
        { 0.0017089843750, 0.0109863281250, -0.0196533203125, 0.0332031250000, -0.0594482421875, 0.1373291015625, 0.9721679687500,
          -0.1022949218750, 0.0476074218750, -0.0266113281250, 0.0148925781250, -0.0083007812500 },
        { -0.0291748046875, 0.0292968750000, -0.0517578125000, 0.0891113281250, -0.1665039062500, 0.4650878906250, 0.7797851562500,
          -0.2003173828125, 0.1015625000000, -0.0582275390625, 0.0330810546875, -0.0189208984375 },
        { -0.0189208984375, 0.0330810546875, -0.0582275390625, 0.1015625000000, -0.2003173828125, 0.7797851562500, 0.4650878906250,
          -0.1665039062500, 0.0891113281250, -0.0517578125000, 0.0292968750000, -0.0291748046875 },
        { -0.0083007812500, 0.0148925781250, -0.0266113281250, 0.0476074218750, -0.1022949218750, 0.9721679687500, 0.1373291015625,
          -0.0594482421875, 0.0332031250000, -0.0196533203125, 0.0109863281250, 0.0017089843750 },
    };
    constexpr double tpDelay = 23.5 / 4.0;     // host samples: the 48-tap filter's centre

    /** out[4m + p] = Σ_k h_p[k] x[m − k] (zero before the start), at time m + p/4 − tpDelay. */
    template <typename Visit>
    void truePeakStream (const std::vector<float>& x, size_t from, size_t to, Visit&& visit)
    {
        for (size_t m = from; m < to; ++m)
            for (int p = 0; p < 4; ++p)
            {
                auto sum = 0.0;
                for (int k = 0; k < 12 && k <= (int) m; ++k)
                    sum += tpPhases[p][k] * (double) x[m - (size_t) k];
                visit (m, p, sum);
            }
    }

    /** BS.1770 true peak of x over output indices [from, to) (the interpolator reads before `from`). */
    double truePeak (const std::vector<float>& x, size_t from, size_t to)
    {
        auto peak = 0.0;
        truePeakStream (x, from, to, [&peak] (size_t, int, double v) { peak = std::max (peak, std::abs (v)); });
        return peak;
    }

    float hardClip (float v, float c) noexcept
    {
        return std::abs (v) > c ? std::copysign (c, v) : v;
    }

    int clipAll (std::vector<float>& y, float c)
    {
        auto changed = 0;
        for (auto& v : y)
            if (std::abs (v) > c)
            {
                v = std::copysign (c, v);
                ++changed;
            }
        return changed;
    }

    /** The polyBLAMP residual r(t) = (K * ramp)(t) − ramp(t) for a B-spline kernel K, tabulated. */
    struct Blamp
    {
        int half = 1;                      // the kernel's support is [−half, half]
        std::vector<double> table;         // r at t = −half + i / resolution
        static constexpr int resolution = 4096;

        double operator() (double t) const
        {
            if (t <= -half || t >= half)
                return 0.0;
            const auto x = (t + half) * resolution;
            const auto i = std::min ((size_t) x, table.size() - 2);
            const auto f = x - (double) i;
            return table[i] + f * (table[i + 1] - table[i]);
        }
    };

    Blamp makeBlamp (int points)
    {
        Blamp b;
        b.half = points / 2;
        const auto kernel = [points] (double t)
        {
            const auto a = std::abs (t);
            if (points == 2)
                return std::max (0.0, 1.0 - a);
            if (a < 1.0)
                return (4.0 - 6.0 * a * a + 3.0 * a * a * a) / 6.0;
            return a < 2.0 ? (2.0 - a) * (2.0 - a) * (2.0 - a) / 6.0 : 0.0;
        };
        const auto steps = 4000;
        const auto h = 2.0 * b.half / steps;
        b.table.resize ((size_t) (2 * b.half * Blamp::resolution + 1));
        for (size_t i = 0; i < b.table.size(); ++i)
        {
            const auto t = -b.half + (double) i / Blamp::resolution;
            auto sum = 0.0;
            for (int s = 0; s <= steps; ++s)
            {
                const auto tau = -b.half + s * h;
                const auto w = (s == 0 || s == steps) ? 0.5 : 1.0;
                sum += w * kernel (tau) * std::max (t - tau, 0.0);
            }
            b.table[i] = sum * h - std::max (t, 0.0);
        }
        return b;
    }

    const Blamp& blampFor (int points)
    {
        static const Blamp two = makeBlamp (2), four = makeBlamp (4);
        return points == 2 ? two : four;
    }

    /**
        The safety clip with polyBLAMP (Esqueda, Bilbao, Välimäki 2016): each crossing of ±c between
        two samples is located on the cubic through four samples, and the corner's bandlimited residual,
        scaled by the slope there, is added around it; then the hard clip again for the guarantee.
    */
    int blampClip (const std::vector<float>& v, float c, std::vector<float>& y, int points)
    {
        const auto& r = blampFor (points);
        const auto n = v.size();
        std::vector<double> acc (n);
        for (size_t i = 0; i < n; ++i)
            acc[i] = hardClip (v[i], c);

        const auto cubic = [&v] (size_t i, double t)
        {
            const double a = v[i - 1], b = v[i], d = v[i + 1], e = v[i + 2];
            // Lagrange through t = −1, 0, 1, 2.
            const auto l0 = -t * (t - 1.0) * (t - 2.0) / 6.0, l1 = (t + 1.0) * (t - 1.0) * (t - 2.0) / 2.0;
            const auto l2 = -(t + 1.0) * t * (t - 2.0) / 2.0, l3 = (t + 1.0) * t * (t - 1.0) / 6.0;
            return a * l0 + b * l1 + d * l2 + e * l3;
        };

        for (size_t i = 1; i + 2 < n; ++i)
            for (const auto level : { (double) c, -(double) c })
            {
                const auto before = level > 0 ? v[i] > level : v[i] < level;
                const auto after = level > 0 ? v[i + 1] > level : v[i + 1] < level;
                if (before == after)
                    continue;
                auto lo = 0.0, hi = 1.0;
                const auto f0 = cubic (i, 0.0) - level;
                for (int it = 0; it < 40; ++it)
                {
                    const auto mid = 0.5 * (lo + hi);
                    if ((cubic (i, mid) - level > 0.0) == (f0 > 0.0))
                        lo = mid;
                    else
                        hi = mid;
                }
                const auto t0 = 0.5 * (lo + hi);
                const auto slope = std::abs ((cubic (i, t0 + 1.0e-4) - cubic (i, t0 - 1.0e-4)) / 2.0e-4);
                const auto sign = level > 0 ? -1.0 : 1.0;
                const auto crossing = (double) i + t0;
                for (auto k = (long) i + 1 - r.half; k <= (long) i + r.half; ++k)
                    if (k >= 0 && k < (long) n)
                        acc[(size_t) k] += sign * slope * r ((double) k - crossing);
            }

        y.resize (n);
        for (size_t i = 0; i < n; ++i)
            y[i] = (float) acc[i];
        return clipAll (y, c);
    }

    /**
        The look-ahead limiter of NOTES (What the safety clip does to aliasing): the gain each sample
        needs, its minimum over H samples, two box filters of spans B1 + B2 − 1 = H, applied to the
        input delayed by H − 1; here aligned (the delay removed). `needs` is the gain per sample. With a
        release, the minimum recovers through a one-pole of that time constant; it never rises above
        the minimum, so the guarantee is the same.
    */
    int lookAhead (const std::vector<float>& v, const std::vector<double>& needs, float c, int span, double releaseSeconds, double rate,
                   std::vector<float>& y)
    {
        const auto n = (long) v.size();
        const auto total = n + span - 1;
        const auto b1 = std::max (1, span / 2), b2 = span - b1 + 1;
        std::vector<double> minimum ((size_t) total), first ((size_t) total), smooth ((size_t) total);

        std::deque<long> window;
        const auto need = [&] (long k) { return k < n ? needs[(size_t) k] : 1.0; };
        for (long k = 0; k < total; ++k)
        {
            while (! window.empty() && need (window.back()) >= need (k))
                window.pop_back();
            window.push_back (k);
            if (window.front() <= k - span)
                window.pop_front();
            minimum[(size_t) k] = need (window.front());
        }
        if (releaseSeconds > 0.0)
        {
            const auto a = std::exp (-1.0 / (releaseSeconds * rate));
            auto held = 1.0;
            for (auto& m : minimum)
                m = held = std::min (m, m + (held - m) * a);
        }
        const auto box = [total] (const std::vector<double>& in, std::vector<double>& out, int b)
        {
            auto sum = 0.0;
            for (long k = 0; k < total; ++k)
            {
                sum += in[(size_t) k] - (k >= b ? in[(size_t) (k - b)] : 1.0);
                out[(size_t) k] = 1.0 + sum / b;     // the history before the start reads 1
            }
        };
        box (minimum, first, b1);
        box (first, smooth, b2);

        y.resize ((size_t) n);
        for (long j = 0; j < n; ++j)
            y[(size_t) j] = (float) (smooth[(size_t) (j + span - 1)] * (double) v[(size_t) j]);
        return clipAll (y, c);
    }

    std::vector<double> sampleNeeds (const std::vector<float>& v, float c)
    {
        std::vector<double> a (v.size());
        for (size_t i = 0; i < v.size(); ++i)
            a[i] = std::abs (v[i]) > c ? (double) c / std::abs ((double) v[i]) : 1.0;
        return a;
    }

    /** The gain each sample needs from its own value and from the BS.1770 points near it: a point sets 4 of the 12
        samples it is made from, so the true-peak hold is measured, not guaranteed. */
    std::vector<double> truePeakNeeds (const std::vector<float>& v, float c)
    {
        auto a = sampleNeeds (v, c);
        const auto n = (long) v.size();
        truePeakStream (v, 0, v.size(), [&] (size_t m, int p, double value)
        {
            const auto magnitude = std::abs (value);
            if (magnitude <= c)
                return;
            const auto t = (double) m + p / 4.0 - tpDelay;
            const auto k = (long) std::floor (t);
            for (auto j = k - 1; j <= k + 2; ++j)
                if (j >= 0 && j < n)
                    a[(size_t) j] = std::min (a[(size_t) j], (double) c / magnitude);
        });
        return a;
    }

    struct Candidate
    {
        std::string name;
        int latency = 0;            // host samples added
        double margin = 0.0;        // dB under the Ceiling for the oversampled stage (its own render)
        std::function<int (const std::vector<float>& v, float c, double rate, std::vector<float>& y)> run;
    };

    std::vector<Candidate> candidates()
    {
        using V = const std::vector<float>&;
        using Y = std::vector<float>&;
        std::vector<Candidate> list;
        list.push_back ({ "pre-clip", 0, 0.0, [] (V v, float, double, Y y) { y = v; return 0; } });
        list.push_back ({ "safety clip", 0, 0.0, [] (V v, float c, double, Y y) { y = v; return clipAll (y, c); } });
        list.push_back ({ "polyBLAMP 2", 2, 0.0, [] (V v, float c, double, Y y) { return blampClip (v, c, y, 2); } });
        list.push_back ({ "polyBLAMP 4", 3, 0.0, [] (V v, float c, double, Y y) { return blampClip (v, c, y, 4); } });
        for (const auto truePeak : { false, true })
            for (const auto release : { 0.0, limiterRelease })
                for (const auto h : limiterSpans)
                {
                    // The latest BS.1770 point that sets sample j's gain is produced 7 samples after it.
                    const auto name = kit::format ("%slimiter %d%s", truePeak ? "true-peak " : "", h, release > 0.0 ? " release" : "");
                    list.push_back ({ name, h - 1 + (truePeak ? 7 : 0), 0.0, [=] (V v, float c, double rate, Y y)
                                      { return lookAhead (v, truePeak ? truePeakNeeds (v, c) : sampleNeeds (v, c), c, h, release, rate, y); } });
                }
        for (const auto m : margins)
            list.push_back ({ kit::format ("margin %.1f dB", m), 0, m, [] (V v, float c, double, Y y) { y = v; return clipAll (y, c); } });
        return list;
    }

    Samples pinkNoise (int n, double peak, unsigned seed)
    {
        // Kellet's filter on uniform noise (NOTES, Overshoot after down-sampling).
        auto x = whiteNoise (n, 1.0, seed);
        double b[7] {};
        for (auto& v : x)
        {
            const double w = v;
            b[0] = 0.99886 * b[0] + w * 0.0555179;
            b[1] = 0.99332 * b[1] + w * 0.0750759;
            b[2] = 0.96900 * b[2] + w * 0.1538520;
            b[3] = 0.86650 * b[3] + w * 0.3104856;
            b[4] = 0.55000 * b[4] + w * 0.5329522;
            b[5] = -0.7616 * b[5] - w * 0.0168980;
            v = (float) (b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362);
            b[6] = w * 0.115926;
        }
        return normalised (std::move (x), peak);
    }

    /** Non-harmonic energy re the fundamental (the gate's), but without the bins within ±`guardHz` of the fundamental and
        its harmonics: the gain changes of a limiter (sidebands) apart from what lands far from them (aliasing). */
    double farAliasingOf (const float* x, int bin, double rate, double guardHz)
    {
        std::vector<std::complex<double>> a ((size_t) fftSize);
        for (int i = 0; i < fftSize; ++i)
            a[(size_t) i] = x[i];
        fft (a, -1);
        const auto guard = (int) std::ceil (guardHz * fftSize / rate);
        const auto first = std::max (1, (int) std::ceil (20.0 * fftSize / rate)), last = std::min (fftSize / 2, (int) std::floor (20000.0 * fftSize / rate));
        auto sum = 0.0;
        for (int b = first; b <= last; ++b)
        {
            const auto nearest = std::max (1, (int) std::lround ((double) b / bin)) * bin;
            if (std::abs (b - nearest) > guard)
                sum += std::norm (a[(size_t) b]);
        }
        return 10.0 * std::log10 (std::max (sum, 1.0e-300) / std::max (std::norm (a[(size_t) bin]), 1.0e-300));
    }

    /** A sine on bin k of N, its phase reduced exactly, so the run is periodic in N to the bit. */
    Samples binSine (int k, int length, double amplitude)
    {
        Samples x ((size_t) length);
        for (int i = 0; i < length; ++i)
            x[(size_t) i] = (float) (amplitude * std::sin (2.0 * std::numbers::pi * (double) (((std::int64_t) k * i) % fftSize) / fftSize));
        return x;
    }

    struct Programme
    {
        std::string name;
        Channels in;
    };

    std::vector<Programme> programme (const Options& o, double rate, double c, const std::vector<Excerpt>& corpus)
    {
        const auto over = c * gainOf (12.0);
        std::vector<Programme> list;
        for (const auto& e : corpus)
        {
            auto l = e.audio[0], r = e.audio[1];
            if (o.quick)
            {
                l.resize (std::min (l.size(), (size_t) samplesFor (1.0, rate)));
                r.resize (l.size());
            }
            const auto peak = std::max (peakOf (l), peakOf (r));
            list.push_back ({ e.name, { scaled (l, over / peak), scaled (r, over / peak) } });
        }
        const auto n = samplesFor (o.quick ? 1.0 : 3.0, rate);
        list.push_back ({ "pink noise", { pinkNoise (n, over, 51u), pinkNoise (n, over, 52u) } });
        return list;
    }

    /** One configuration's figures for one candidate. */
    struct Figures
    {
        double aliasing = -400.0, aliasingHz = 0.0;     // worst over the sines, dBc
        double farAliasing = -400.0;                    // the same without ±100 Hz around the fundamental and harmonics
        double sinePeak = 0.0, sineTruePeak = 0.0;      // re c, linear
        double programmePeak = 0.0, programmeTruePeak = 0.0;
        double outEnergy = 0.0, todayEnergy = 0.0, removedEnergy = 0.0, differenceEnergy = 0.0, samples = 0.0;
        double removedPeak = 0.0;                       // re c: the largest step the final stage took on the programme
        long finalClips = 0;
        std::vector<std::array<double, 3>> perSine;    // Hz, non-harmonic dBc, far from the harmonics dBc
    };

    struct Config
    {
        double rate = 0.0;
        OversamplingFilter filter = OversamplingFilter::linear;
        Mode mode = Mode::hard;
        int factor = 0;
    };

    struct Result
    {
        Config config;
        std::vector<Figures> figures;   // per candidate
    };

    /** The sines and the programme through the chain at a Ceiling, what the safety clip saw. */
    struct Renders
    {
        std::vector<std::pair<int, Samples>> sines;     // bin, the last N samples before the safety clip
        std::vector<Samples> programme;                 // per material and channel, before the safety clip
    };

    std::vector<double> fundamentals (const Options& o)
    {
        if (o.quick)
            return { 1000.0, 5000.0, 9000.0, 12500.0, 14500.0, 15000.0 };
        std::vector<double> f;
        for (auto hz = 1000.0; hz <= 15000.0 + 1.0; hz += 500.0)
            f.push_back (hz);
        return f;
    }

    Renders render (Rig& rig, const Options& o, const Config& k, double ceiling, double c, const std::vector<Excerpt>& corpus)
    {
        Renders out;
        const auto settings = at (k.mode, k.factor, k.filter, ceiling);
        const auto periods = k.mode == Mode::warm ? 4 : 2;
        const auto length = periods * fftSize;
        const auto freqs = fundamentals (o);
        RenderOptions ro;
        ro.capture = true;
        for (size_t i = 0; i < freqs.size(); i += 2)
        {
            const int bins[2] { aliasingBin (freqs[i], fftSize, k.rate), aliasingBin (freqs[std::min (i + 1, freqs.size() - 1)], fftSize, k.rate) };
            const Channels in { binSine (bins[0], length, 4.0 * c), binSine (bins[1], length, 4.0 * c) };
            const auto r = rig.render (settings, in, ro);
            for (size_t ch = 0; ch < (i + 1 < freqs.size() ? 2u : 1u); ++ch)
                out.sines.emplace_back (bins[ch], Samples (r.capture.before[ch].end() - fftSize, r.capture.before[ch].end()));
        }
        for (const auto& p : programme (o, k.rate, c, corpus))
        {
            const auto r = rig.render (settings, p.in, ro);
            for (size_t ch = 0; ch < 2; ++ch)
                out.programme.push_back (r.capture.before[ch]);
        }
        return out;
    }

    void evaluate (const Candidate& cand, const Renders& renders, const Renders& today, float c, double rate, Figures& f)
    {
        std::vector<float> y, todayOut;
        for (size_t s = 0; s < renders.sines.size(); ++s)
        {
            // Three periods in a row; the middle one is the steady, periodic output.
            const auto& [bin, w] = renders.sines[s];
            std::vector<float> tiled;
            for (int t = 0; t < 3; ++t)
                tiled.insert (tiled.end(), w.begin(), w.end());
            f.finalClips += cand.run (tiled, c, rate, y);
            const auto a = aliasingOf (y.data() + fftSize, fftSize, bin, rate);
            const auto far = farAliasingOf (y.data() + fftSize, bin, rate, 100.0);
            f.farAliasing = std::max (f.farAliasing, far);
            f.perSine.push_back ({ bin * rate / fftSize, a.nonHarmonicDb, far });
            if (a.nonHarmonicDb > f.aliasing)
            {
                f.aliasing = a.nonHarmonicDb;
                f.aliasingHz = bin * rate / fftSize;
            }
            for (int i = fftSize; i < 2 * fftSize; ++i)
                f.sinePeak = std::max (f.sinePeak, (double) std::abs (y[(size_t) i]) / c);
            f.sineTruePeak = std::max (f.sineTruePeak, truePeak (y, fftSize, 2 * fftSize) / c);
        }

        const auto skip = (size_t) samplesFor (0.05, rate);
        for (size_t p = 0; p < renders.programme.size(); ++p)
        {
            const auto& v = renders.programme[p];
            f.finalClips += cand.run (v, c, rate, y);
            todayOut = today.programme[p];
            clipAll (todayOut, c);
            for (size_t i = skip; i < y.size(); ++i)
            {
                f.programmePeak = std::max (f.programmePeak, (double) std::abs (y[i]) / c);
                f.outEnergy += (double) y[i] * y[i];
                f.todayEnergy += (double) todayOut[i] * todayOut[i];
                const auto removed = ((double) v[i] - y[i]) / c, difference = ((double) y[i] - todayOut[i]) / c;
                f.removedEnergy += removed * removed;
                f.removedPeak = std::max (f.removedPeak, std::abs (removed));
                f.differenceEnergy += difference * difference;
            }
            f.samples += (double) (y.size() - skip);
            f.programmeTruePeak = std::max (f.programmeTruePeak, truePeak (y, skip, y.size()) / c);
        }
    }

    Result study (const Options& o, const Config& k, const std::vector<Candidate>& cands, const std::vector<Excerpt>& corpus)
    {
        Rig rig (k.rate, 2, 512);
        rig.set (at (k.mode, 0, k.filter, ceilingDb));
        const auto c = rig.ceilingNow();

        Result result { k, std::vector<Figures> (cands.size()) };
        const auto today = render (rig, o, k, ceilingDb, (double) c, corpus);
        std::map<double, Renders> lowered;
        for (const auto m : margins)
            lowered[m] = render (rig, o, k, ceilingDb - m, (double) c, corpus);

        for (size_t i = 0; i < cands.size(); ++i)
        {
            const auto& renders = cands[i].margin > 0.0 ? lowered.at (cands[i].margin) : today;
            evaluate (cands[i], renders, today, c, k.rate, result.figures[i]);
        }
        return result;
    }

    double dbOf (double ratio) { return kit::db (ratio); }

    double rmsDb (double energy, double samples) { return samples > 0.0 ? 10.0 * std::log10 (std::max (energy / samples, 1.0e-40)) : -400.0; }

    /** Relative cost on a loaded machine: each candidate against the chain's render of the same programme. */
    std::vector<std::string> cpuLines (const Options& o, const std::vector<Candidate>& cands, const std::vector<Excerpt>& corpus)
    {
        std::vector<std::string> lines;
        const auto rate = 48000.0;
        for (const auto factor : { 2, 4 })
        {
            Rig rig (rate, 2, 512);
            const Config k { rate, OversamplingFilter::linear, Mode::hard, factor };
            rig.set (at (k.mode, 0, k.filter, ceilingDb));
            const auto c = rig.ceilingNow();
            const auto material = programme (o, rate, (double) c, corpus);

            auto chain = 1.0e30;
            std::vector<Samples> before;
            for (int run = 0; run < 3; ++run)
            {
                before.clear();
                RenderOptions ro;
                ro.capture = true;
                const auto t0 = std::chrono::steady_clock::now();
                for (const auto& p : material)
                {
                    const auto r = rig.render (at (k.mode, factor, k.filter, ceilingDb), p.in, ro);
                    before.push_back (r.capture.before[0]);
                    before.push_back (r.capture.before[1]);
                }
                chain = std::min (chain, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
            }
            for (const auto& cand : cands)
            {
                if (cand.margin > 0.0 || cand.name == "pre-clip")
                    continue;
                auto best = 1.0e30;
                std::vector<float> y;
                for (int run = 0; run < 3; ++run)
                {
                    const auto t0 = std::chrono::steady_clock::now();
                    for (const auto& v : before)
                        cand.run (v, c, rate, y);
                    best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
                }
                lines.push_back (kit::format ("%d,%s,%.4f,%.4f,%.2f", oversamplingFactor (factor), cand.name.c_str(), chain, best, 100.0 * best / chain));
            }
        }
        return lines;
    }
}

std::vector<Row> finalStages (const Options& o)
{
    const auto cands = candidates();
    const auto corpus = loadCorpus (o.corpusDir);

    std::vector<Config> configs;
    for (const auto rate : kit::ratesFor (o, { 44100.0, 48000.0, 96000.0 }, { 48000.0 }))
        for (const auto filter : kit::filtersFor (o))
            for (const auto mode : kit::modesFor (o))
                for (const auto factor : kit::factorsFor (o, rate, { 0, 1, 2, 4 }))
                    configs.push_back ({ rate, filter, mode, factor });

    std::vector<Result> results (configs.size());
    std::vector<kit::Job> jobs;
    for (size_t i = 0; i < configs.size(); ++i)
        jobs.push_back ([&, i]
                        {
                            results[i] = study (o, configs[i], cands, corpus);
                            return std::vector<Row> {};
                        });
    kit::runJobs (jobs, o.jobs);

    const auto dir = o.outDir.empty() ? std::string (".") : o.outDir;
    std::filesystem::create_directories (dir);
    const auto path = dir + "/finalstages.csv";
    FILE* f = std::fopen (path.c_str(), "w");
    if (f == nullptr)
        throw std::runtime_error ("cannot write " + path);
    std::fprintf (f, "rate,filter,mode,factor,candidate,latency,alias_dbc,alias_hz,alias_far_dbc,peak_db,sine_tp_db,prog_tp_db,prog_level_db,"
                     "prog_removed_rms_db,prog_removed_peak_db,prog_diff_rms_db,final_clips\n");

    const char* modeNames[] { "hard", "soft", "smooth", "warm" };
    for (const auto& r : results)
    {
        if (r.figures.empty())
            continue;
        const auto& k = r.config;
        for (size_t i = 0; i < cands.size(); ++i)
        {
            const auto& g = r.figures[i];
            std::fprintf (f, "%g,%s,%s,%d,%s,%d,%.2f,%.0f,%.2f,%.3f,%.2f,%.2f,%.3f,%.2f,%.2f,%.2f,%ld\n", k.rate, filterName (k.filter), modeNames[(int) k.mode],
                          oversamplingFactor (k.factor), cands[i].name.c_str(), cands[i].latency, g.aliasing, g.aliasingHz, g.farAliasing,
                          dbOf (std::max (g.sinePeak, g.programmePeak)), dbOf (g.sineTruePeak), dbOf (g.programmeTruePeak),
                          10.0 * std::log10 (std::max (g.outEnergy, 1.0e-40) / std::max (g.todayEnergy, 1.0e-40)),
                          rmsDb (g.removedEnergy, g.samples), dbOf (g.removedPeak), rmsDb (g.differenceEnergy, g.samples), g.finalClips);
        }
    }
    std::fclose (f);

    // Aliasing against frequency, one slice: Hard at 48 kHz and 4x, a few candidates.
    const auto slicePath = dir + "/finalstages_sines.csv";
    if (FILE* s = std::fopen (slicePath.c_str(), "w"))
    {
        std::fprintf (s, "rate,filter,mode,factor,candidate,hz,alias_dbc,alias_far_dbc\n");
        const std::vector<std::string> sliced { "safety clip", "polyBLAMP 2", "limiter 32", "limiter 32 release", "true-peak limiter 32",
                                                "true-peak limiter 32 release", "margin 2.0 dB" };
        for (const auto& r : results)
            if (! r.figures.empty() && myzel::dsp::isExactly (r.config.rate, 48000.0) && r.config.factor == 2
                && r.config.mode == Mode::hard)
                for (size_t i = 0; i < cands.size(); ++i)
                    if (std::find (sliced.begin(), sliced.end(), cands[i].name) != sliced.end())
                        for (const auto& [hz, dbc, far] : r.figures[i].perSine)
                            std::fprintf (s, "%g,%s,%s,%d,%s,%.0f,%.2f,%.2f\n", r.config.rate, filterName (r.config.filter), modeNames[(int) r.config.mode],
                                          oversamplingFactor (r.config.factor), cands[i].name.c_str(), hz, dbc, far);
        std::fclose (s);
    }

    // The summary: per rate, filter and candidate, the worst over modes and factors from 4× (at 2× the curve's own aliasing sets most figures).
    std::vector<Row> rows;
    std::map<std::string, Figures> worst;
    std::vector<std::string> order;
    for (const auto& r : results)
    {
        if (r.figures.empty() || r.config.factor < 2)
            continue;
        for (size_t i = 0; i < cands.size(); ++i)
        {
            const auto key = kit::format ("%s, %s|%s", kit::rateName (r.config.rate).c_str(), filterName (r.config.filter), cands[i].name.c_str());
            if (! worst.contains (key))
            {
                order.push_back (key);
                worst[key].outEnergy = 1.0e300;
            }
            auto& w = worst[key];
            const auto& g = r.figures[i];
            w.aliasing = std::max (w.aliasing, g.aliasing);
            w.farAliasing = std::max (w.farAliasing, g.farAliasing);
            w.sinePeak = std::max (w.sinePeak, g.sinePeak);
            w.sineTruePeak = std::max (w.sineTruePeak, g.sineTruePeak);
            w.programmeTruePeak = std::max (w.programmeTruePeak, g.programmeTruePeak);
            w.programmePeak = std::max (w.programmePeak, g.programmePeak);
            // Lowest level against today's chain.
            w.outEnergy = std::min (w.outEnergy, 10.0 * std::log10 (std::max (g.outEnergy, 1.0e-40) / std::max (g.todayEnergy, 1.0e-40)));
        }
    }
    for (const auto& key : order)
    {
        const auto bar = key.find ('|');
        const auto group = key.substr (0, bar), item = key.substr (bar + 1);
        const auto& w = worst[key];
        rows.push_back (kit::reported ("finalstages", group, item + ": aliasing, worst from 4x", w.aliasing, std::numeric_limits<double>::quiet_NaN(), "dBc",
                                       kit::format ("far from the harmonics %.1f dBc, sample peak %.3f dB, true peak %.2f dB (sines) %.2f dB (programme), level %.2f dB re the safety clip",
                                                    w.farAliasing, dbOf (std::max (w.sinePeak, w.programmePeak)), dbOf (w.sineTruePeak), dbOf (w.programmeTruePeak), w.outEnergy)));
    }

    if (! o.quick)
    {
        const auto load = kit::loadAverage();
        const auto cpuPath = dir + "/finalstages_cpu.csv";
        FILE* g = std::fopen (cpuPath.c_str(), "w");
        if (g != nullptr)
        {
            std::fprintf (g, "# relative cost on one thread, load average %.2f: each candidate's offline pass against the chain's render of the same programme\n", load);
            std::fprintf (g, "factor,candidate,chain_s,candidate_s,percent_of_chain\n");
            for (const auto& line : cpuLines (o, cands, corpus))
                std::fprintf (g, "%s\n", line.c_str());
            std::fclose (g);
        }
    }
    return rows;
}

namespace
{
    /** Kaiser window's I0, by its series. */
    double besselI0 (double x)
    {
        auto sum = 1.0, term = 1.0;
        for (int k = 1; k < 64 && term > 1.0e-17 * sum; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    /**
        The corpus at another rate: a windowed sinc (Kaiser, β 10, 64 zero crossings a side), cut at 0.97 of the lower
        Nyquist, so the source brings no aliasing of its own to a listening test about aliasing. Integer rates only.
    */
    Samples resampled (const Samples& x, double from, double to)
    {
        const auto in = (long) std::lround (from), out = (long) std::lround (to);
        if (in == out)
            return x;
        const auto g = std::gcd (in, out);
        const auto up = out / g, down = in / g;
        const auto cutoff = 0.97 * std::min (1.0, (double) up / (double) down);
        const auto half = (int) std::ceil (64.0 / cutoff);
        const auto beta = 10.0, norm = besselI0 (beta);

        std::vector<double> table ((size_t) (up * 2 * half));
        for (long p = 0; p < up; ++p)
            for (int j = -half + 1; j <= half; ++j)
            {
                const auto tau = (double) j - (double) p / (double) up;
                const auto r = tau / half;
                const auto w = std::abs (r) < 1.0 ? besselI0 (beta * std::sqrt (1.0 - r * r)) / norm : 0.0;
                const auto a = std::numbers::pi * cutoff * tau;
                table[(size_t) (p * 2 * half + j + half - 1)] = cutoff * (std::abs (a) < 1.0e-12 ? 1.0 : std::sin (a) / a) * w;
            }

        const auto n = (long) ((double) x.size() * (double) up / (double) down);
        Samples y ((size_t) n);
        for (long i = 0; i < n; ++i)
        {
            const auto position = i * down;
            const auto k0 = position / up, p = position % up;
            const auto* h = table.data() + p * 2 * half;
            auto sum = 0.0;
            for (int j = -half + 1; j <= half; ++j)
            {
                const auto k = k0 + j;
                if (k >= 0 && k < (long) x.size())
                    sum += h[j + half - 1] * (double) x[(size_t) k];
            }
            y[(size_t) i] = (float) sum;
        }
        return y;
    }

    /** Raised-cosine fades over `fadeSamples` at both ends. */
    void faded (Samples& x, int fadeSamples)
    {
        const auto n = (int) x.size();
        for (int i = 0; i < std::min (fadeSamples, n / 2); ++i)
        {
            const auto w = (float) (0.5 - 0.5 * std::cos (std::numbers::pi * (i + 0.5) / fadeSamples));
            x[(size_t) i] *= w;
            x[(size_t) (n - 1 - i)] *= w;
        }
    }

    struct Material
    {
        std::string name;
        bool programme = false;     // in the level and true-peak figures of #52's programme table
        Channels in;                // peaks 12 dB over the Ceiling
    };

    std::vector<Material> listeningMaterial (double rate, double c, const std::vector<Excerpt>& corpus)
    {
        const auto over = c * gainOf (12.0);
        std::vector<Material> list;
        for (const auto& e : corpus)
        {
            auto l = resampled (e.audio[0], e.rate, rate), r = resampled (e.audio[1], e.rate, rate);
            const auto peak = std::max (peakOf (l), peakOf (r));
            list.push_back ({ e.category, true, { scaled (l, over / peak), scaled (r, over / peak) } });
        }
        const auto noise = samplesFor (3.0, rate);
        list.push_back ({ "pink-noise", true, { pinkNoise (noise, over, 51u), pinkNoise (noise, over, 52u) } });

        auto s = sweep (1000.0, 16000.0, samplesFor (8.0, rate), rate, over);
        faded (s, samplesFor (0.01, rate));
        list.push_back ({ "sweep", false, { s, s } });

        // 8 and 12 kHz sit at fs/6 and fs/4 at 48 kHz, the true-peak limiter's weakest; 11 and 15 kHz the safety clip's.
        Samples tones;
        for (const auto hz : { 8000.0, 11000.0, 12000.0, 15000.0 })
        {
            auto t = sine (hz, samplesFor (1.0, rate), rate, over);
            faded (t, samplesFor (0.01, rate));
            append (tones, t);
            append (tones, silence (samplesFor (0.25, rate)));
        }
        list.push_back ({ "tones", false, { tones, tones } });
        return list;
    }

    struct Stage
    {
        std::string file, name;
        int latency = 0;
        double margin = 0.0;
        bool limiter = false;
    };

    std::vector<Stage> stagesFor (OversamplingFilter filter)
    {
        std::vector<Stage> list { { "today", "today: the safety clip", 0, 0.0, false } };
        // The margins that leave no aliasing from the safety clip on sines from 4x (NOTES, Final stages).
        const auto chosen = filter == OversamplingFilter::linear ? std::vector<double> { 2.0, 3.0 } : std::vector<double> { 4.5 };
        for (const auto m : chosen)
            list.push_back ({ kit::format ("margin-%gdB", m), kit::format ("margin %g dB", m), 0, m, false });
        list.push_back ({ "truepeak-limiter", "true-peak limiter 32, 50 ms release", 32 - 1 + 7, 0.0, true });
        return list;
    }

    struct Heard
    {
        std::string folder, material, file, stage;
        int latency = 0;
        double peakDb = 0.0, truePeakDb = 0.0, rmsDb = 0.0, levelDb = 0.0, matchedDb = 0.0;
    };

    struct Pooled
    {
        double energy = 0.0, todayEnergy = 0.0, programmeTruePeak = 0.0, signalTruePeak = 0.0, peak = 0.0;
    };

}

std::vector<Row> finalStagesListen (const Options& o)
{
    if (o.outDir.empty())
        throw std::runtime_error ("finalstages-listen needs --out DIR");
    const std::filesystem::path root (o.outDir);
    std::filesystem::create_directories (root);
    const auto corpus = loadCorpus (o.corpusDir);

    std::vector<Config> configs;
    const auto modes = o.modes.empty() ? std::vector<Mode> { Mode::hard, Mode::warm } : o.modes;
    for (const auto rate : kit::ratesFor (o, { 44100.0, 48000.0 }, { 48000.0 }))
        for (const auto filter : kit::filtersFor (o))
            for (const auto mode : modes)
                for (const auto factor : o.factors.empty() ? std::vector<int> { 4 } : kit::factorsFor (o, rate))
                    configs.push_back ({ rate, filter, mode, factor });

    std::map<double, std::vector<Material>> material;
    for (const auto& k : configs)
        if (! material.contains (k.rate))
        {
            Rig rig (k.rate, 2, 512);
            rig.set (at (Mode::hard, 0, OversamplingFilter::linear, ceilingDb));
            material[k.rate] = listeningMaterial (k.rate, (double) rig.ceilingNow(), corpus);
            const auto dir = root / "sources" / kit::format ("%gk", k.rate / 1000.0);
            std::filesystem::create_directories (dir);
            for (const auto& m : material[k.rate])
            {
                const auto peak = std::max (peakOf (m.in[0]), peakOf (m.in[1]));
                kit::writeWav ((dir / (m.name + ".wav")).string(), { scaled (m.in[0], 1.0 / peak), scaled (m.in[1], 1.0 / peak) }, k.rate);
            }
        }

    const char* modeNames[] { "hard", "soft", "smooth", "warm" };
    std::vector<std::vector<Heard>> heard (configs.size());
    std::vector<kit::Job> jobs;
    for (size_t ci = 0; ci < configs.size(); ++ci)
        jobs.push_back ([&, ci]
        {
            const auto& k = configs[ci];
            const auto folder = kit::format ("%gk-%s-%s-%dx", k.rate / 1000.0, k.filter == OversamplingFilter::linear ? "linear" : "minimum",
                                             modeNames[(int) k.mode], oversamplingFactor (k.factor));
            const auto label = kit::format ("%s, %s, %s, %dx", kit::rateName (k.rate).c_str(), filterName (k.filter), modeNames[(int) k.mode],
                                            oversamplingFactor (k.factor));
            Rig rig (k.rate, 2, 512);
            rig.set (at (k.mode, 0, k.filter, ceilingDb));
            const auto c = rig.ceilingNow();
            const auto stages = stagesFor (k.filter);
            std::vector<Pooled> pooled (stages.size());
            std::vector<Row> rows;
            auto worstToday = 0.0;
            const auto skip = (size_t) samplesFor (0.05, k.rate);

            for (const auto& m : material.at (k.rate))
            {
                // A tail as long as the latency and the limiter's look-ahead, so the files end where the material does.
                const auto length = m.in[0].size();
                Channels in = m.in;
                for (auto& ch : in)
                    ch.resize (length + (size_t) (rig.latency() + 64), 0.0f);

                RenderOptions ro;
                ro.capture = true;
                std::map<double, Rendered> renders;
                for (const auto& st : stages)
                    if (! renders.contains (st.margin))
                        renders[st.margin] = rig.render (at (k.mode, k.factor, k.filter, ceilingDb - st.margin), in, ro);
                const auto latency = (size_t) renders.at (0.0).latency;

                std::vector<Channels> outs;
                for (const auto& st : stages)
                {
                    Channels y (2);
                    for (size_t ch = 0; ch < 2; ++ch)
                    {
                        const auto& v = renders.at (st.margin).capture.before[ch];
                        std::vector<float> full;
                        if (st.limiter)
                            lookAhead (v, truePeakNeeds (v, c), c, 32, limiterRelease, k.rate, full);
                        else
                        {
                            full = v;
                            clipAll (full, c);
                        }
                        // Auto Gain: −Ceiling dB, the gain after the safety clip at the defaults.
                        y[ch].assign (full.begin() + (long) latency, full.begin() + (long) (latency + length));
                        for (auto& s : y[ch])
                            s /= c;
                    }
                    outs.push_back (std::move (y));
                }

                // Today's offline stage against the processor's own output: the two paths must agree.
                for (size_t ch = 0; ch < 2; ++ch)
                    for (size_t i = 0; i < length; ++i)
                        worstToday = std::max (worstToday, (double) std::abs (outs[0][ch][i] - renders.at (0.0).out[ch][i + latency]));

                const auto energyOf = [skip] (const Channels& x)
                {
                    auto e = 0.0;
                    for (const auto& ch : x)
                        for (size_t i = skip; i < ch.size(); ++i)
                            e += (double) ch[i] * ch[i];
                    return e;
                };
                const auto todayEnergy = energyOf (outs[0]);
                std::vector<double> gains;
                auto loudestMatched = 0.0;
                for (const auto& y : outs)
                {
                    const auto gain = std::sqrt (todayEnergy / std::max (energyOf (y), 1.0e-30));
                    gains.push_back (gain);
                    loudestMatched = std::max (loudestMatched, gain * std::max (peakOf (y[0]), peakOf (y[1])));
                }
                // One trim for the whole matched set: equal RMS, the loudest sample at −1 dBFS.
                const auto trim = gainOf (-1.0) / loudestMatched;

                const auto dir = root / folder / m.name;
                std::filesystem::create_directories (dir / "matched");
                for (size_t si = 0; si < stages.size(); ++si)
                {
                    const auto& y = outs[si];
                    const auto name = stages[si].file + ".wav";
                    kit::writeWav ((dir / name).string(), y, k.rate);
                    kit::writeWav ((dir / "matched" / name).string(), { scaled (y[0], gains[si] * trim), scaled (y[1], gains[si] * trim) }, k.rate);

                    Heard h { folder, m.name, name, stages[si].name, stages[si].latency };
                    const auto peak = std::max (peakOf (y[0]), peakOf (y[1]));
                    const auto tp = std::max (truePeak (y[0], 0, y[0].size()), truePeak (y[1], 0, y[1].size()));
                    const auto energy = energyOf (y);
                    const auto samples = 2.0 * (double) (length - skip);
                    h.peakDb = kit::db (peak);
                    h.truePeakDb = kit::db (tp);
                    h.rmsDb = 10.0 * std::log10 (std::max (energy / samples, 1.0e-40));
                    h.levelDb = 10.0 * std::log10 (std::max (energy, 1.0e-40) / std::max (todayEnergy, 1.0e-40));
                    h.matchedDb = kit::db (gains[si] * trim);
                    heard[ci].push_back (h);

                    auto& p = pooled[si];
                    p.peak = std::max (p.peak, peak);
                    if (m.programme)
                    {
                        p.energy += energy;
                        p.todayEnergy += todayEnergy;
                        p.programmeTruePeak = std::max (p.programmeTruePeak, tp);
                    }
                    else
                        p.signalTruePeak = std::max (p.signalTruePeak, tp);
                }
            }

            rows.push_back (kit::atMost ("finalstages-listen", label, "today's offline stage against the processor's output", kit::db (worstToday), -120.0, "dBFS",
                                         "the largest difference, after Auto Gain"));
            for (size_t si = 0; si < stages.size(); ++si)
            {
                const auto& p = pooled[si];
                rows.push_back (kit::atMost ("finalstages-listen", label, stages[si].name + ": sample peak", kit::db (p.peak), 0.0, "dBFS",
                                             kit::format ("level on programme %.2f dB re today; true peak %.2f dBTP (programme), %.2f dBTP (sweep, tones)",
                                                          10.0 * std::log10 (std::max (p.energy, 1.0e-40) / std::max (p.todayEnergy, 1.0e-40)),
                                                          kit::db (p.programmeTruePeak), kit::db (p.signalTruePeak))));
            }
            return rows;
        });
    auto rows = kit::runJobs (jobs, o.jobs);

    std::string readme;
    readme += "# Galena: the final-stage candidates, for listening (#55, #48)\n\n";
    readme += "Written by `GalenaMeasure finalstages-listen`. The candidates of `src/dsp/clip/NOTES.md`, *Final stages against the\n"
              "safety clip (#52)*, run on what Galena's safety clip sees (the processor's own render up to it), each file\n"
              "aligned (the latency removed) and at Auto Gain's gain (+6 dB for the Ceiling of -6 dB): what Galena would play\n"
              "with that final stage at the defaults.\n\n"
              "- **today.wav**: today's chain, the hard safety clip at the Ceiling after the down-sampler\n"
              "- **margin-*dB.wav**: the oversampled stage at the Ceiling minus the margin, then the safety clip at the Ceiling\n"
              "  (Linear 2 and 3 dB, Minimum 4.5 dB); quieter by the margin, by design\n"
              "- **truepeak-limiter.wav**: a 32-sample look-ahead limiter on the BS.1770-5 (4x) true peak, 50 ms release, then\n"
              "  the safety clip (which it leaves nothing to do); +38 samples of latency in the product\n\n"
              "Material, at 12 dB over a Ceiling of -6 dB: the four corpus excerpts (CC BY 4.0, `plugins/galena/tests/corpus`,\n"
              "resampled by a windowed sinc where the rate is not theirs), 3 s of pink noise, a 1-16 kHz sweep and tones of\n"
              "8, 11, 12 and 15 kHz. `sources/` holds each at a 0 dBFS peak. Each folder is `rate-filter-mode-factor`; every\n"
              "file is also in `matched/`, at today's RMS, the set then lowered together until its loudest sample sits at -1\n"
              "dBFS: listen there first, so the margins' lost level does not decide.\n\n"
              "What to listen for: on the sweep and tones, inharmonic whistles (aliasing) that move against the sweep or sit\n"
              "under a tone; on the overheads and the mix, grit in the cymbals. Against it, on the limiter: dulled or\n"
              "pumping transients (gain riding); on the margins: a softer, lower clip.\n\n"
              "32-bit float WAV. Peak dBFS is the sample peak, TP the BS.1770 true peak in dBTP, RMS from 50 ms on, Level\n"
              "against today's file, Matched the gain of the `matched/` copy.\n\n"
              "| Folder | Material | File | Stage | Latency added | Peak dBFS | TP dBTP | RMS dBFS | Level dB | Matched dB |\n"
              "|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& list : heard)
        for (const auto& h : list)
            readme += kit::format ("| %s | %s | %s | %s | %d | %.2f | %.2f | %.2f | %+.2f | %+.2f |\n", h.folder.c_str(), h.material.c_str(), h.file.c_str(),
                                   h.stage.c_str(), h.latency, h.peakDb, h.truePeakDb, h.rmsDb, h.levelDb, h.matchedDb);
    const auto readmePath = root / "README.md";
    FILE* f = std::fopen (readmePath.string().c_str(), "w");
    if (f == nullptr)
        throw std::runtime_error ("cannot write " + readmePath.string());
    std::fputs (readme.c_str(), f);
    std::fclose (f);
    return rows;
}

} // namespace galena::measure
