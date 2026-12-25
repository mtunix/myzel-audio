#pragma once

#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace viridian::test
{

/** H(j 2 pi hz) of a network's polynomials at the control positions. */
template <typename Topology>
std::complex<double> topologyResponse (const std::array<double, Topology::numControls>& controls, double hz)
{
    typename Topology::Polynomials p {};
    Topology::evaluate (controls.data(), p);
    const std::complex<double> s { 0.0, 2.0 * std::numbers::pi * hz / Topology::omegaRef };
    std::complex<double> h = p.gain;
    for (int i = 0; i < p.numBlocks; ++i)
    {
        const auto& b = p.blocks[(std::size_t) i];
        std::complex<double> num, den;
        for (int k = b.numDegree; k >= 0; --k)
            num = num * s + b.num[(std::size_t) k];
        for (int k = b.denDegree; k >= 0; --k)
            den = den * s + b.den[(std::size_t) k];
        h *= num / den;
    }
    return h;
}

template <typename Topology>
double topologyDb (const std::array<double, Topology::numControls>& controls, double hz)
{
    return 20.0 * std::log10 (std::abs (topologyResponse<Topology> (controls, hz)));
}

} // namespace viridian::test
