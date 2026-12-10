#pragma once

// Test signals for the gates (PLAN.md, Measurement and quality gates; src/dsp/clip/NOTES.md,
// Overshoot after down-sampling, Aliasing). Basalt's tests/support/Signals.h, with the clipper's
// material added: sweeps, naive squares, impulse trains, low-passed noise.

#include "common/testing/PortableRandom.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <vector>

namespace galena::measure
{

using Samples = std::vector<float>;
using Channels = std::vector<Samples>;

inline int samplesFor (double seconds, double rate) { return (int) std::lround (seconds * rate); }
inline double gainOf (double db) { return std::pow (10.0, db / 20.0); }

/** A sine from `startSample` on, so consecutive segments stay phase-continuous. */
inline Samples sine (double hz, int n, double rate, double amplitude, double phase = 0.0, int64_t startSample = 0)
{
    Samples x ((size_t) std::max (n, 0));
    for (size_t i = 0; i < x.size(); ++i)
    {
        // Whole cycles are removed exactly first, so a long run keeps its sample-exact period.
        const auto cycles = std::fmod (hz * (double) (startSample + (int64_t) i), rate) / rate;
        x[i] = (float) (amplitude * std::sin (2.0 * std::numbers::pi * cycles + phase));
    }
    return x;
}

/** An exponential sine sweep from f0 to f1 over n samples. */
inline Samples sweep (double f0, double f1, int n, double rate, double amplitude)
{
    Samples x ((size_t) std::max (n, 0));
    const auto seconds = n / rate, k = std::log (f1 / f0);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const auto t = (double) i / rate;
        const auto phase = 2.0 * std::numbers::pi * f0 * seconds / k * (std::exp (t / seconds * k) - 1.0);
        x[i] = (float) (amplitude * std::sin (phase));
    }
    return x;
}

/** A naive square at the host rate: ±amplitude, every half period rounded to whole samples. */
inline Samples square (double hz, int n, double rate, double amplitude)
{
    Samples x ((size_t) std::max (n, 0));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (float) (std::fmod ((double) i * hz / rate, 1.0) < 0.5 ? amplitude : -amplitude);
    return x;
}

/** Single-sample impulses every `period` samples, alternating in sign. */
inline Samples impulses (int period, int n, double amplitude)
{
    Samples x ((size_t) std::max (n, 0), 0.0f);
    for (int i = 0, k = 0; i < n; i += period, ++k)
        x[(size_t) i] = (float) (k % 2 == 0 ? amplitude : -amplitude);
    return x;
}

inline Samples silence (int n) { return Samples ((size_t) std::max (n, 0), 0.0f); }

inline void append (Samples& to, const Samples& from) { to.insert (to.end(), from.begin(), from.end()); }

inline Samples scaled (Samples x, double gain)
{
    for (auto& v : x)
        v = (float) (v * gain);
    return x;
}

inline double peakOf (const Samples& x, size_t from = 0)
{
    auto peak = 0.0;
    for (auto i = from; i < x.size(); ++i)
        peak = std::max (peak, (double) std::abs (x[i]));
    return peak;
}

inline double rmsOf (const Samples& x, size_t from = 0, size_t to = SIZE_MAX)
{
    to = std::min (to, x.size());
    auto sum = 0.0;
    for (auto i = from; i < to; ++i)
        sum += (double) x[i] * x[i];
    return to > from ? std::sqrt (sum / (double) (to - from)) : 0.0;
}

/** Scaled so its peak is `peak`. */
inline Samples normalised (Samples x, double peak)
{
    const auto p = peakOf (x);
    return p > 0.0 ? scaled (std::move (x), peak / p) : x;
}

/** Uniform noise in [−amplitude, amplitude]. */
inline Samples whiteNoise (int n, double amplitude, unsigned seed)
{
    myzel::testing::PortableRandom rng (seed);
    Samples x ((size_t) std::max (n, 0));
    for (auto& v : x)
        v = (float) rng.uniform (-amplitude, amplitude);
    return x;
}

/**
    NOTES.md, DC blocker: white noise through two first-order 20 Hz high-passes and two first-order
    100 Hz low-passes, normalised to `peak`: the bass that sets Warm's overshoot.
*/
inline Samples lowNoise (int n, double rate, double peak, unsigned seed)
{
    auto x = whiteNoise (n, 1.0, seed);
    const auto lp = 1.0 - std::exp (-2.0 * std::numbers::pi * 100.0 / rate);
    const auto hp = std::exp (-2.0 * std::numbers::pi * 20.0 / rate);
    double l1 = 0.0, l2 = 0.0, h1x = 0.0, h1y = 0.0, h2x = 0.0, h2y = 0.0;
    for (auto& v : x)
    {
        l1 += lp * (v - l1);
        l2 += lp * (l1 - l2);
        h1y = hp * (h1y + l2 - h1x);
        h1x = l2;
        h2y = hp * (h2y + h1y - h2x);
        h2x = h1y;
        v = (float) h2y;
    }
    return normalised (std::move (x), peak);
}

/** In-place radix-2 FFT (sign −1 forward, +1 inverse, unscaled); the size is a power of two. */
inline void fft (std::vector<std::complex<double>>& a, int sign)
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
        const auto w = std::polar (1.0, sign * 2.0 * std::numbers::pi / (double) len);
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

} // namespace galena::measure
