// The measurement primitives of Measure.h: the click crest, Gate 2's spur and Gate 3's gain (the
// player's measures, src/dsp/player/NOTES.md, Gates), and the analysis seam metrics (the M0
// prototype's seam_metrics, src/dsp/analysis/NOTES.md, Auto-loop).

#include "support/MeasureKit.h"

#include <algorithm>
#include <complex>
#include <numbers>

namespace agate::measure
{

namespace
{
    /** In-place radix-2 FFT in double; the size is a power of two. */
    void fft (std::vector<std::complex<double>>& a)
    {
        const auto n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            auto bit = n >> 1;
            for (; (j & bit) != 0; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const auto w = std::polar (1.0, -2.0 * std::numbers::pi / (double) len);
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> wk (1.0, 0.0);
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto u = a[i + k];
                    const auto v = a[i + k + len / 2] * wk;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                    wk *= w;
                }
            }
        }
    }

    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 300; ++k)
        {
            term *= (x * 0.5 / k) * (x * 0.5 / k);
            sum += term;
            if (term < 1.0e-21 * sum)
                break;
        }
        return sum;
    }

    /** The Kaiser window (β 24) of n points and half its sum, cached per thread. */
    const std::vector<double>& kaiser (size_t n, double& halfSum)
    {
        thread_local std::vector<double> window;
        thread_local double norm = 0.0;
        if (window.size() != n)
        {
            window.resize (n);
            norm = 0.0;
            const auto i0 = besselI0 (24.0);
            for (size_t i = 0; i < n; ++i)
            {
                const double r = 2.0 * (double) i / (double) (n - 1) - 1.0;
                window[i] = besselI0 (24.0 * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0;
                norm += window[i];
            }
            norm *= 0.5;
        }
        halfSum = norm;
        return window;
    }
} // namespace

double clickCrestDb (const std::vector<float>& x, std::int64_t from, std::int64_t to, double rms)
{
    from = std::max<std::int64_t> (from, 3);
    to = std::min<std::int64_t> (to, (std::int64_t) x.size());
    double worst = 0.0;
    for (auto n = from; n < to; ++n)
    {
        const auto i = (size_t) n;
        const double d3 = (double) x[i] - 3.0 * (double) x[i - 1] + 3.0 * (double) x[i - 2] - (double) x[i - 3];
        worst = std::max (worst, std::abs (d3));
    }
    return kit::toDb (worst / rms);
}

double bandEdge (double hostRate)
{
    return std::min (20000.0, 0.4535 * hostRate);
}

double worstSpurOutsideDb (const std::vector<float>& y, double hostRate, double fLo, double fHi, double amplitude)
{
    const auto n = y.size();
    double norm = 0.0;
    const auto& window = kaiser (n, norm);

    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
        a[i] = { (double) y[i] * window[i], 0.0 };
    fft (a);

    const double binHz = hostRate / (double) n;
    const auto top = std::min (bandEdge (hostRate), hostRate / 2.0);
    const auto lo = fLo < hostRate / 2.0 ? (long) std::lround (fLo / binHz) - 16 : (long) n;
    const auto hi = fLo < hostRate / 2.0 ? (long) std::lround (fHi / binHz) + 16 : (long) n;
    double worst = 0.0;
    for (size_t k = 0; k <= n / 2 && (double) k * binHz <= top; ++k)
        if ((long) k < lo || (long) k > hi)
            worst = std::max (worst, std::abs (a[k]) / norm);
    return kit::toDb (worst / amplitude);
}

double worstSpurDb (const std::vector<float>& y, double hostRate, double fOut, double amplitude)
{
    return worstSpurOutsideDb (y, hostRate, fOut, fOut, amplitude);
}

double fundamentalGainDb (const std::vector<float>& y, double hostRate, double fOut, double amplitude)
{
    const double w = 2.0 * std::numbers::pi * fOut / hostRate;
    double ss = 0, sc = 0, cc = 0, ys = 0, yc = 0;
    for (size_t i = 0; i < y.size(); ++i)
    {
        const double s = std::sin (w * (double) i), c = std::cos (w * (double) i);
        ss += s * s;
        sc += s * c;
        cc += c * c;
        ys += y[i] * s;
        yc += y[i] * c;
    }
    const double det = ss * cc - sc * sc;
    const double a = (ys * cc - yc * sc) / det, b = (yc * ss - ys * sc) / det;
    return kit::toDb (std::hypot (a, b) / amplitude);
}

SeamMetrics seamMetrics (const std::vector<double>& m, std::int64_t first, std::int64_t second, double rate)
{
    SeamMetrics out;
    const auto total = (std::int64_t) m.size();
    const auto w = std::max<std::int64_t> (2, (std::int64_t) (0.001 * rate));
    const auto n = (std::int64_t) std::exp2 (std::round (std::log2 (0.023 * rate)));
    if (first < w + 2 || second <= first || second + n > total || first - n < 0)
        return out;

    // e[j] = Σ d2[j … j + w), d2[i] = m[i + 2] − 2·m[i + 1] + m[i]; a seam at k reads e[k − 1 − w/2].
    std::vector<double> d2 ((size_t) (total - 2));
    for (std::int64_t i = 0; i + 2 < total; ++i)
    {
        const auto d = m[(size_t) (i + 2)] - 2.0 * m[(size_t) (i + 1)] + m[(size_t) i];
        d2[(size_t) i] = d * d;
    }
    std::vector<double> e ((size_t) std::max<std::int64_t> (0, (std::int64_t) d2.size() - w + 1));
    double acc = 0.0;
    for (std::int64_t i = 0; i < (std::int64_t) d2.size(); ++i)
    {
        acc += d2[(size_t) i];
        if (i >= w)
            acc -= d2[(size_t) (i - w)];
        if (i >= w - 1)
            e[(size_t) (i - w + 1)] = acc;
    }
    const auto energyAt = [&] (std::int64_t k) { return e[(size_t) std::clamp<std::int64_t> (k - 1 - w / 2, 0, (std::int64_t) e.size() - 1)]; };

    const auto seamEnergy = std::max (energyAt (first), energyAt (second));
    const auto guard = (std::int64_t) (0.005 * rate);
    std::vector<double> body;
    for (auto k = first + guard; k < second - guard; ++k)
        body.push_back (energyAt (k));
    out.step = seamEnergy / std::max (kit::percentile (body, 99.0), 1.0e-30);

    std::vector<double> hann ((size_t) n);
    for (std::int64_t i = 0; i < n; ++i)
        hann[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * (double) i / (double) (n - 1));

    std::vector<std::complex<double>> fa ((size_t) n), fb ((size_t) n);
    const auto lsd = [&] (std::int64_t t)
    {
        for (std::int64_t i = 0; i < n; ++i)
        {
            fa[(size_t) i] = { m[(size_t) (t - n + i)] * hann[(size_t) i], 0.0 };
            fb[(size_t) i] = { m[(size_t) (t + i)] * hann[(size_t) i], 0.0 };
        }
        fft (fa);
        fft (fb);
        const auto bins = (size_t) (n / 2 + 1);
        double ref = 0.0;
        for (size_t k = 0; k < bins; ++k)
            ref = std::max ({ ref, std::abs (fa[k]) + 1.0e-9, std::abs (fb[k]) + 1.0e-9 });
        double sum = 0.0;
        for (size_t k = 0; k < bins; ++k)
        {
            const auto la = 20.0 * std::log10 (std::max ((std::abs (fa[k]) + 1.0e-9) / ref, 1.0e-4));
            const auto lb = 20.0 * std::log10 (std::max ((std::abs (fb[k]) + 1.0e-9) / ref, 1.0e-4));
            sum += (la - lb) * (la - lb);
        }
        return std::sqrt (sum / (double) bins);
    };

    const auto seamJump = std::max (lsd (first), lsd (second));
    std::vector<double> bodyJumps;
    for (auto t = first + n; t < second - n; t += std::max<std::int64_t> (1, n / 4))
        bodyJumps.push_back (lsd (t));
    out.jumpValid = bodyJumps.size() >= 4;
    out.jump = seamJump / std::max (bodyJumps.empty() ? seamJump : kit::percentile (bodyJumps, 95.0), 1.0e-9);
    return out;
}

} // namespace agate::measure
