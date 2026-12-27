#pragma once

#include <cmath>
#include <complex>
#include <cstddef>
#include <utility>
#include <vector>

namespace spinel::analysis
{

/** A radix-2 complex FFT of one power-of-two size, in double, the same code on every platform. */
class Fft
{
public:
    explicit Fft (std::size_t size)
        : n (size), twiddles (size / 2), reversed (size)
    {
        const auto pi = std::acos (-1.0);
        for (std::size_t k = 0; k < n / 2; ++k)
            twiddles[k] = std::polar (1.0, -2.0 * pi * static_cast<double> (k) / static_cast<double> (n));
        for (std::size_t i = 1, j = 0; i < n; ++i)
        {
            auto bit = n >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            reversed[i] = j;
        }
    }

    std::size_t size() const noexcept { return n; }

    void forward (std::complex<double>* data) const noexcept
    {
        for (std::size_t i = 0; i < n; ++i)
            if (i < reversed[i])
                std::swap (data[i], data[reversed[i]]);

        for (std::size_t length = 2; length <= n; length <<= 1)
        {
            const auto stride = n / length;
            for (std::size_t start = 0; start < n; start += length)
                for (std::size_t k = 0; k < length / 2; ++k)
                {
                    const auto a = data[start + k];
                    const auto w = twiddles[k * stride];
                    const auto c = data[start + k + length / 2];
                    const std::complex<double> b (c.real() * w.real() - c.imag() * w.imag(), c.real() * w.imag() + c.imag() * w.real());
                    data[start + k] = a + b;
                    data[start + k + length / 2] = a - b;
                }
        }
    }

private:
    std::size_t n;
    std::vector<std::complex<double>> twiddles;
    std::vector<std::size_t> reversed;
};

} // namespace spinel::analysis
