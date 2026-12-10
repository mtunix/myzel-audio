#pragma once

#include "dsp/Modes.h"

namespace galena::dsp::clip
{

/**
    One side of a curve on a = |u| ≥ 0, u = x / c (NOTES.md, The curves): unity to the knee start t,
    a quadratic knee to e = 2 − t, exactly 1 from e up. Hard has t = e = 1 and no knee.
*/
struct Side
{
    double t = 1.0, e = 1.0, k = 0.0;   // k = 1 / (2 (e − t)), 0 for Hard
    double ge = 0.5, g2e = 1.0 / 6.0;   // G (e) and G2 (e)
};

constexpr Side makeSide (double t) noexcept
{
    Side s;
    s.t = t;
    s.e = 2.0 - t;
    s.k = t < 1.0 ? 1.0 / (2.0 * (s.e - t)) : 0.0;
    const auto w = s.e - t;
    s.ge = s.e * s.e / 2.0 - s.k * w * w * w / 3.0;
    s.g2e = s.e * s.e * s.e / 6.0 - s.k * w * w * w * w / 12.0;
    return s;
}

inline constexpr Side hardSide = makeSide (1.0);
inline constexpr Side softSide = makeSide (0.5);
inline constexpr Side smoothSide = makeSide (0.25);

/** A mode's two sides: pos for u ≥ 0, neg for u < 0 (Warm: Soft above, Smooth below). */
struct Shape
{
    Side pos, neg;
};

constexpr Shape shapeOf (Mode m) noexcept
{
    switch (m)
    {
        case Mode::hard:   return { hardSide, hardSide };
        case Mode::soft:   return { softSide, softSide };
        case Mode::smooth: return { smoothSide, smoothSide };
        case Mode::warm:   return { softSide, smoothSide };
    }
    return { softSide, softSide };
}

//==============================================================================
/** g, G = ∫₀ g and G2 = ∫₀ G of one side, a ≥ 0. */
constexpr double sideG (const Side& s, double a) noexcept
{
    if (a <= s.t)
        return a;
    if (a >= s.e)
        return 1.0;
    const auto p = a - s.t;
    return a - s.k * p * p;
}

constexpr double sideG1 (const Side& s, double a) noexcept
{
    if (a <= s.t)
        return a * a / 2.0;
    if (a >= s.e)
        return s.ge + (a - s.e);
    const auto p = a - s.t;
    return a * a / 2.0 - s.k * p * p * p / 3.0;
}

constexpr double sideG2 (const Side& s, double a) noexcept
{
    if (a <= s.t)
        return a * a * a / 6.0;
    if (a >= s.e)
    {
        const auto q = a - s.e;
        return s.g2e + s.ge * q + q * q / 2.0;
    }
    const auto p = a - s.t;
    return a * a * a / 6.0 - s.k * p * p * p * p / 12.0;
}

/** The signed curve on u = x / c: g is odd per side, so G is even and G2 odd per side. */
constexpr double g (const Shape& s, double u) noexcept { return u >= 0.0 ? sideG (s.pos, u) : -sideG (s.neg, -u); }
constexpr double G (const Shape& s, double u) noexcept { return u >= 0.0 ? sideG1 (s.pos, u) : sideG1 (s.neg, -u); }
constexpr double G2 (const Shape& s, double u) noexcept { return u >= 0.0 ? sideG2 (s.pos, u) : -sideG2 (s.neg, -u); }

} // namespace galena::dsp::clip
