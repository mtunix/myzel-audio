#pragma once

#include <cmath>

// What a float file may hold and no voice may meet (NOTES.md, Load): one NaN or infinity stays in every
// filter and stretcher it passes for the rest of the note. Cleaned once, where samples are decoded.

namespace agate::stream
{

/** +300 dBFS: no recording comes near, and its square still fits a float. A run of larger values overflows in the interpolation. */
inline constexpr float largestSample = 1.0e15f;

/** NaN, infinity and values past largestSample become 0; every other value keeps its bits. */
inline void cleanSamples (float* samples, int n) noexcept
{
    for (int i = 0; i < n; ++i)
        samples[i] = std::abs (samples[i]) <= largestSample ? samples[i] : 0.0f;
}

} // namespace agate::stream
