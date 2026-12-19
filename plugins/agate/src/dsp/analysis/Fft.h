#pragma once

#include <complex>
#include <cstddef>
#include <vector>

// Analysis transforms in double, the same code on every platform (NOTES.md, Jobs, Determinism): the
// prototype's figures were in float64, and a platform FFT would round differently per system.

namespace agate::analysis
{

/** A radix-2 complex FFT of one power-of-two size; twiddles computed once. Not thread-safe per object. */
class Fft
{
public:
    explicit Fft (std::size_t size);

    std::size_t size() const noexcept { return n; }

    void forward (std::complex<double>* data) const noexcept;
    /** Unscaled: forward then inverse multiplies by size(). */
    void inverse (std::complex<double>* data) const noexcept;

    /** The spectrum of a real signal (zero-padded to size()), bins 0 … size()/2. */
    void realForward (const double* x, std::size_t length, std::vector<std::complex<double>>& out) const;

private:
    void transform (std::complex<double>* data, bool inverse) const noexcept;

    std::size_t n;
    std::vector<std::complex<double>> twiddles;     // e^(−2πik/n), k < n/2
    std::vector<std::size_t> reversed;
};

inline std::size_t nextPowerOfTwo (std::size_t v) noexcept
{
    std::size_t p = 1;
    while (p < v)
        p <<= 1;
    return p;
}

/** |DFT| of a real signal of any length, bins 0 … length/2 (numpy.fft.rfft's size), by Bluestein's chirp. */
std::vector<double> dftMagnitudes (const std::vector<double>& x);

/** numpy.hanning: 0.5 − 0.5·cos (2πk / (M − 1)). */
std::vector<double> hanning (std::size_t m);

} // namespace agate::analysis
