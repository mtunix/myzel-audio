#pragma once

#include "dsp/clip/Curves.h"

#include <algorithm>
#include <cmath>

// Antiderivative antialiasing of the curves (NOTES.md, The recommended scheme): first order over the
// path between two samples, second order over the simplex of three, each the mean of g there, so
// bounded by the Ceiling. Everything here is in normalised units (u = x / c) and double.

namespace galena::dsp::clip
{

inline constexpr double epsilon1 = 1.0e-6;     // first order: a closer pair takes g at its midpoint
inline constexpr double epsilon2 = 1.0e-5;     // second order: the divided differences' fallbacks

/** Where a sample lies on the curve; a run of samples in one region takes a shortcut. */
enum Region : int
{
    linear = 0,
    kneePos,
    clipPos,
    kneeNeg,
    clipNeg
};

/** The region bounds in the samples' own units: the curve's t and e scaled by `scale` (c, or 1 for u). */
struct Bounds
{
    double tp, ep, tn, en;    // tn = −t_neg · scale, en = −e_neg · scale
};

constexpr Bounds boundsFor (const Shape& s, double scale) noexcept
{
    return { s.pos.t * scale, s.pos.e * scale, -s.neg.t * scale, -s.neg.e * scale };
}

constexpr int regionOf (const Bounds& b, double v) noexcept
{
    if (v <= b.tp && v >= b.tn)
        return linear;
    if (v >= b.ep)
        return clipPos;
    if (v <= b.en)
        return clipNeg;
    return v > 0.0 ? kneePos : kneeNeg;
}

//==============================================================================
/** The mean of g over [a, b] when both lie in one knee: the quadratic's mean, no division. */
constexpr double kneeMean1 (const Side& s, bool positive, double a, double b) noexcept
{
    const auto mean = (a + b) / 2.0;
    if (positive)
    {
        const auto p = a - s.t, q = b - s.t;
        return mean - s.k * (p * p + p * q + q * q) / 3.0;
    }
    const auto p = a + s.t, q = b + s.t;
    return mean + s.k * (p * p + p * q + q * q) / 3.0;
}

/** The mean of g over the simplex (a, b, d) when all three lie in one knee: E[v²] = (Σp² + Σpq) / 6. */
constexpr double kneeMean2 (const Side& s, bool positive, double a, double b, double d) noexcept
{
    const auto mean = (a + b + d) / 3.0;
    const auto shift = positive ? -s.t : s.t;
    const auto p = a + shift, q = b + shift, r = d + shift;
    const auto square = (p * p + q * q + r * r + p * q + q * r + r * p) / 6.0;
    return positive ? mean - s.k * square : mean + s.k * square;
}

/** First order, by the quotient: (G (b) − G (a)) / (b − a), or g at the midpoint of a closer pair. */
inline double adaa1General (const Shape& s, double a, double b) noexcept
{
    const auto span = b - a;
    if (std::abs (span) < epsilon1)
        return g (s, (a + b) / 2.0);
    return (G (s, b) - G (s, a)) / span;
}

/** Twice the second divided difference of G2 over (d, b, a) (Bilbao et al.; Basalt's form). */
inline double adaa2General (const Shape& s, double a, double b, double d) noexcept
{
    const auto divided = [&s] (double p, double q, double g2p, double g2q)
    {
        const auto span = p - q;
        return std::abs (span) < epsilon2 ? G (s, (p + q) / 2.0) : (g2p - g2q) / span;
    };

    const auto g2b = G2 (s, b);
    const auto outer = d - a;

    if (std::abs (outer) < epsilon2)
    {
        const auto m = (d + a) / 2.0;
        const auto delta = m - b;
        if (std::abs (delta) < epsilon2)
            return g (s, (m + b) / 2.0);
        return (2.0 / delta) * (G (s, m) + (g2b - G2 (s, m)) / delta);
    }

    return 2.0 * (divided (d, b, G2 (s, d), g2b) - divided (b, a, g2b, G2 (s, a))) / outer;
}

//==============================================================================
/** First order with the shortcuts, regions given (normalised units); clamped to ±1. */
inline double adaa1 (const Shape& s, double a, double b, int ra, int rb) noexcept
{
    if (ra == rb)
    {
        switch (ra)
        {
            case linear:  return (a + b) * 0.5;
            case clipPos: return 1.0;
            case clipNeg: return -1.0;
            case kneePos: return std::clamp (kneeMean1 (s.pos, true, a, b), -1.0, 1.0);
            case kneeNeg: return std::clamp (kneeMean1 (s.neg, false, a, b), -1.0, 1.0);
            default:      break;
        }
    }
    return std::clamp (adaa1General (s, a, b), -1.0, 1.0);
}

/** Second order with the shortcuts, regions given (normalised units); clamped to ±1. */
inline double adaa2 (const Shape& s, double a, double b, double d, int ra, int rb, int rd) noexcept
{
    if (ra == rb && rb == rd)
    {
        switch (ra)
        {
            case linear:  return (a + b + d) * (1.0 / 3.0);
            case clipPos: return 1.0;
            case clipNeg: return -1.0;
            case kneePos: return std::clamp (kneeMean2 (s.pos, true, a, b, d), -1.0, 1.0);
            case kneeNeg: return std::clamp (kneeMean2 (s.neg, false, a, b, d), -1.0, 1.0);
            default:      break;
        }
    }
    return std::clamp (adaa2General (s, a, b, d), -1.0, 1.0);
}

inline double adaa1 (const Shape& s, double a, double b) noexcept
{
    const auto bounds = boundsFor (s, 1.0);
    return adaa1 (s, a, b, regionOf (bounds, a), regionOf (bounds, b));
}

inline double adaa2 (const Shape& s, double a, double b, double d) noexcept
{
    const auto bounds = boundsFor (s, 1.0);
    return adaa2 (s, a, b, d, regionOf (bounds, a), regionOf (bounds, b), regionOf (bounds, d));
}

} // namespace galena::dsp::clip
