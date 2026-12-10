#pragma once

#include <array>

// The pre-filters before the curve (NOTES.md, Pre-filters): symmetric FIRs at the oversampled rate,
// fitted so the ADAA's linear part times the filter is flat to 20 kHz at 44.1 kHz · M. Each sums to 1.

namespace galena::dsp::clip
{

/** C8, before first-order ADAA at 2×: 3.5 oversampled samples of delay. */
inline constexpr std::array<double, 8> c8 { -0.021214722181, 0.121289615333, -0.366438455397, 0.766363562246,
                                            0.766363562246, -0.366438455397, 0.121289615333, -0.021214722181 };

/** C5, before second-order ADAA, per factor 4×, 8×, 16×, 32×: 2 oversampled samples of delay. */
inline constexpr std::array<std::array<double, 5>, 4> c5 { {
    { 0.14143573309, -0.894271950347, 2.505672434514, -0.894271950347, 0.14143573309 },
    { 0.117890630443, -0.804629079507, 2.373476898128, -0.804629079507, 0.117890630443 },
    { 0.11276120224, -0.784361939001, 2.343201473521, -0.784361939001, 0.11276120224 },
    { 0.111520909194, -0.779415964561, 2.335790110735, -0.779415964561, 0.111520909194 },
} };

/** The taps for a factor index (2 = 4× … 5 = 32×) of second order. */
constexpr const std::array<double, 5>& c5For (int factorIndex) noexcept { return c5[(size_t) (factorIndex - 2)]; }

} // namespace galena::dsp::clip
