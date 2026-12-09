#pragma once

#include "common/dsp/ClockedDomain.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mulberry::dsp
{

/** Low-frequency group delay (s) of a clocked machine's input and output filter together (the same filter twice). */
template <int Modes>
double filterPairDelay (const myzel::dsp::ModalFilter<Modes>& filter) noexcept
{
    const auto f = 50.0;
    const auto a = std::arg (filter.response (f) * filter.response (f));
    const auto b = std::arg (filter.response (2.0 * f) * filter.response (2.0 * f));
    return -(b - a) / (2.0 * std::numbers::pi * f);
}

/**
    When the clock runs low for the filters, a pass carries images back into the band: the loop's
    gain, summed over the input's aliases and the output's images, can exceed 1 at a frequency even
    with every filter below 1. A clocked machine's output is divided by that excess, so a loop at
    100 % still decays (Bucket, Delta; PLAN.md Deviations 14).
*/
template <int Modes>
double imageExcess (const myzel::dsp::ModalFilter<Modes>& filter, double clock) noexcept
{
    // Worst over the band of: (aliases into f through the input) x (images out of f through the hold and output).
    const auto sincAt = [clock] (double hz) { const auto x = std::numbers::pi * hz / clock; return x > 1.0e-9 ? std::abs (std::sin (x) / x) : 1.0; };
    double worstIn = 0.0, worstOut = 0.0;
    for (double f = 10.0; f < 0.5 * clock; f += 0.5 * clock / 64.0)
    {
        double in = 0.0, out = 0.0;
        for (int k = -8; k <= 8; ++k)
        {
            const auto g = std::abs (f + k * clock);
            in += std::norm (filter.response (g));
            out += std::norm (filter.response (g)) * sincAt (g) * sincAt (g);
        }
        worstIn = std::max (worstIn, in);
        worstOut = std::max (worstOut, out);
    }
    return std::max (1.0, std::sqrt (worstIn * worstOut));
}

} // namespace mulberry::dsp
