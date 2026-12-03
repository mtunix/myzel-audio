#pragma once

// Plane O of the 2× source (NOTES.md, Load 5; ../player/NOTES.md, The 2× source): the linear-phase
// half-band of common/dsp/Oversampler2x.h, LinearPhaseHalfBand<47> at 135.7 dB, applied to plane E.

namespace agate::stream::halfBand
{

/** O[i] reads E[i − 47 … i + 48]: a run of plane O needs this many frames of E beyond each of its ends. */
inline constexpr int margin = 48;

/** Outputs are made in blocks of this many. */
inline constexpr int block = 8;

inline constexpr int roundUp (int n) noexcept { return (n + block - 1) / block * block; }

/**
    o[i] = the 2× source at i + ½ for i in [0, roundUp (n)), from e readable over [−47, roundUp (n) + 48).
    Each output is summed alone, in double, its taps in one fixed order, so a value never depends on
    where a chunk starts or how long it is: streamed plane O equals resident plane O to the bit.
*/
void computeOdd (const float* e, float* o, int n) noexcept;

/** The folded tap k of O[i] = Σ g[k]·(E[i − k] + E[i + 1 + k]), k = 0 … 47. */
double tap (int k) noexcept;

} // namespace agate::stream::halfBand
