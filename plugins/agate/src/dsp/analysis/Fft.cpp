#include "dsp/analysis/Fft.h"

#include <cassert>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace agate::analysis
{

Fft::Fft (std::size_t size) : n (size)
{
    assert (n >= 2 && (n & (n - 1)) == 0);
    twiddles.resize (n / 2);
    for (std::size_t k = 0; k < n / 2; ++k)
    {
        const auto a = -2.0 * std::numbers::pi * (double) k / (double) n;
        twiddles[k] = { std::cos (a), std::sin (a) };
    }

    reversed.resize (n);
    std::size_t bits = 0;
    while (((std::size_t) 1 << bits) < n)
        ++bits;
    for (std::size_t i = 0; i < n; ++i)
    {
        std::size_t r = 0;
        for (std::size_t b = 0; b < bits; ++b)
            r |= ((i >> b) & 1u) << (bits - 1 - b);
        reversed[i] = r;
    }
}

void Fft::transform (std::complex<double>* a, bool inv) const noexcept
{
    for (std::size_t i = 0; i < n; ++i)
        if (i < reversed[i])
            std::swap (a[i], a[reversed[i]]);

    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const auto half = len / 2;
        const auto step = n / len;
        for (std::size_t i = 0; i < n; i += len)
        {
            for (std::size_t k = 0; k < half; ++k)
            {
                auto w = twiddles[k * step];
                if (inv)
                    w = std::conj (w);
                const auto u = a[i + k];
                const auto v = a[i + k + half] * w;
                a[i + k] = u + v;
                a[i + k + half] = u - v;
            }
        }
    }
}

void Fft::forward (std::complex<double>* data) const noexcept { transform (data, false); }
void Fft::inverse (std::complex<double>* data) const noexcept { transform (data, true); }

void Fft::realForward (const double* x, std::size_t length, std::vector<std::complex<double>>& out) const
{
    std::vector<std::complex<double>> buffer (n);
    for (std::size_t i = 0; i < length && i < n; ++i)
        buffer[i] = { x[i], 0.0 };
    forward (buffer.data());
    out.assign (buffer.begin(), buffer.begin() + (std::ptrdiff_t) (n / 2 + 1));
}

std::vector<double> dftMagnitudes (const std::vector<double>& x)
{
    const auto n = x.size();
    if (n == 0)
        return {};
    const auto m = std::max<std::size_t> (2, nextPowerOfTwo (2 * n - 1));
    std::vector<std::complex<double>> chirp (n);
    for (std::size_t k = 0; k < n; ++k)
    {
        // k² mod 2n keeps the angle exact for long signals.
        const auto k2 = (unsigned long long) k * k % (2ull * n);
        const auto a = std::numbers::pi * (double) k2 / (double) n;
        chirp[k] = { std::cos (a), -std::sin (a) };
    }
    std::vector<std::complex<double>> a (m), b (m);
    for (std::size_t k = 0; k < n; ++k)
        a[k] = x[k] * chirp[k];
    b[0] = std::conj (chirp[0]);
    for (std::size_t k = 1; k < n; ++k)
        b[k] = b[m - k] = std::conj (chirp[k]);
    const Fft fft (m);
    fft.forward (a.data());
    fft.forward (b.data());
    for (std::size_t k = 0; k < m; ++k)
        a[k] *= b[k];
    fft.inverse (a.data());
    std::vector<double> out (n / 2 + 1);
    for (std::size_t k = 0; k < out.size(); ++k)
        out[k] = std::abs (a[k] * chirp[k]) / (double) m;
    return out;
}

std::vector<double> hanning (std::size_t m)
{
    std::vector<double> w (m, 1.0);
    if (m <= 1)
        return w;
    for (std::size_t k = 0; k < m; ++k)
        w[k] = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * (double) k / (double) (m - 1));
    return w;
}

} // namespace agate::analysis
