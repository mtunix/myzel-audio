#pragma once

// An exact reference for the curves' ADAA (src/dsp/clip/NOTES.md, Ill-conditioning), straight from
// PLAN.md's formula, independent of src/dsp/clip. Exact to rounding in double, so the same on every
// platform (long double is double on arm64 macOS and MSVC). Used by tests/ClipTests.cpp and
// GalenaMeasure's self-test (support/AdaaCheck.cpp).

#include "common/testing/PortableRandom.h"
#include "dsp/clip/Curves.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace galena::measure::adaa
{

using Real = double;
using dsp::clip::Shape;

inline Real sideRef (Real t, Real a)
{
    const auto e = 2 - t;
    if (a <= t)
        return a;
    if (a >= e)
        return 1;
    return a - (a - t) * (a - t) / (2 * (e - t));
}

inline Real gRef (const Shape& s, Real u)
{
    return u >= 0 ? sideRef ((Real) s.pos.t, u) : -sideRef ((Real) s.neg.t, -u);
}

inline std::vector<Real> breakpoints (const Shape& s)
{
    return { -(Real) s.neg.e, -(Real) s.neg.t, 0, (Real) s.pos.t, (Real) s.pos.e };
}

/**
    ∫ g·w over [lo, hi] for a weight w linear in u, split where g has a break: Simpson per piece, exact
    for cubics. w at a midpoint is the mean of w at the ends, not w of the rounded midpoint: next to 1
    that rounding is 10⁻¹⁶, all of w's digits over a 10⁻¹² span.
*/
template <typename W>
Real integrate (const Shape& s, Real lo, Real hi, W weight)
{
    std::vector<Real> cuts { lo };
    for (const auto b : breakpoints (s))
        if (b > lo && b < hi)
            cuts.push_back (b);
    cuts.push_back (hi);

    Real sum = 0;
    for (size_t i = 0; i + 1 < cuts.size(); ++i)
    {
        const auto u0 = cuts[i], u1 = cuts[i + 1];
        const auto w0 = weight (u0), w1 = weight (u1);
        sum += (u1 - u0) / 6 * (gRef (s, u0) * w0 + 4 * gRef (s, (u0 + u1) / 2) * ((w0 + w1) / 2) + gRef (s, u1) * w1);
    }
    return sum;
}

/** The mean of g over [a, b], exactly: Σ (piece length · piece mean) / Σ length. */
inline Real adaa1Ref (const Shape& s, double a, double b)
{
    const Real lo = std::min (a, b), hi = std::max (a, b);
    if (hi <= lo)
        return gRef (s, lo);
    return integrate (s, lo, hi, [] (Real) { return Real (1); }) / (hi - lo);
}

/** The mean of g over the simplex (a, b, d): g against the hat-shaped density of λ₀d + λ₁b + λ₂a. */
inline Real adaa2Ref (const Shape& s, double a, double b, double d)
{
    Real x[] { a, b, d };
    std::sort (std::begin (x), std::end (x));
    const auto x0 = x[0], x1 = x[1], x2 = x[2];
    if (x2 <= x0)
        return gRef (s, x0);

    Real sum = 0;
    if (x1 > x0)
        sum += integrate (s, x0, x1, [&] (Real u) { return u - x0; }) * 2 / ((x2 - x0) * (x1 - x0));
    if (x2 > x1)
        sum += integrate (s, x1, x2, [&] (Real u) { return x2 - u; }) * 2 / ((x2 - x0) * (x2 - x1));
    return sum;
}

/**
    Points within 10⁻⁹ … 10⁻² of a boundary (±t, ±e, ±1, 0), and a spacing in the same range. Drawn
    through PortableRandom: the errors sit within 2× of the bound, so every platform checks the same points.
*/
struct NearBoundary
{
    NearBoundary (const Shape& s, unsigned seed) : rng (seed)
    {
        for (const auto b : { s.pos.t, s.pos.e, -s.neg.t, -s.neg.e, 1.0, -1.0, 0.0 })
            bounds.push_back (b);
    }

    /** Spacings from 10^lo to 10^hi, log-uniform. */
    double offset (double lo = -12.0, double hi = -2.0)
    {
        const auto size = std::pow (10.0, rng.uniform (lo, hi));
        return rng.uniform() < 0.5 ? size : -size;
    }

    double point (double lo = -12.0, double hi = -2.0)
    {
        return bounds[std::min ((size_t) (rng.uniform() * (double) bounds.size()), bounds.size() - 1)] + offset (lo, hi);
    }

    myzel::testing::PortableRandom rng;
    std::vector<double> bounds;
};

} // namespace galena::measure::adaa
