#include "support/AdaaCheck.h"
#include "support/AdaaReference.h"

#include "dsp/clip/Adaa.h"

namespace galena::measure
{

using namespace adaa;
using dsp::clip::shapeOf;

AdaaErrors adaa1Errors (Mode m, int trials)
{
    const auto s = shapeOf (m);
    std::mt19937 rng (11u);
    std::uniform_real_distribution<double> wide (-3.0, 3.0);
    NearBoundary near (s, 12u);

    Real worstUniform = 0, worstNear = 0, worstEdge = 0;
    auto largest = 0.0;
    for (int k = 0; k < trials; ++k)
    {
        const auto a = wide (rng), b = wide (rng);
        worstUniform = std::max (worstUniform, std::abs (dsp::clip::adaa1 (s, a, b) - adaa1Ref (s, a, b)));

        const auto p = near.point();
        const auto q = k % 2 == 0 ? p + near.offset() : near.point();
        const auto value = dsp::clip::adaa1 (s, p, q);
        largest = std::max (largest, std::abs (value));
        worstNear = std::max (worstNear, std::abs (value - adaa1Ref (s, p, q)));

        // Spacings either side of ε1 = 10⁻⁶, where the quotient is worst conditioned.
        const auto e = near.point (-8.0, -4.0);
        const auto f = e + near.offset (-8.0, -4.0);
        const auto edge = dsp::clip::adaa1 (s, e, f);
        largest = std::max (largest, std::abs (edge));
        worstEdge = std::max (worstEdge, std::abs (edge - adaa1Ref (s, e, f)));
    }
    return { (double) worstUniform, (double) worstNear, 0.0, (double) worstEdge, largest };
}

AdaaErrors adaa2Errors (Mode m, int trials)
{
    const auto s = shapeOf (m);
    std::mt19937 rng (21u);
    std::uniform_real_distribution<double> wide (-3.0, 3.0);
    NearBoundary near (s, 22u);

    Real worstUniform = 0, worstNear = 0, worstFallback = 0, worstEdge = 0;
    auto largest = 0.0;
    for (int k = 0; k < trials; ++k)
    {
        const auto a = wide (rng), b = wide (rng), d = wide (rng);
        worstUniform = std::max (worstUniform, std::abs (dsp::clip::adaa2 (s, a, b, d) - adaa2Ref (s, a, b, d)));

        const auto p = near.point();
        const auto q = p + near.offset(), r = (k % 3 == 0 ? q : p) + near.offset();
        const auto value = dsp::clip::adaa2 (s, p, q, r);
        largest = std::max (largest, std::abs (value));
        worstNear = std::max (worstNear, std::abs (value - adaa2Ref (s, p, q, r)));

        // d ≈ a (the fallback), b anywhere near.
        const auto f = near.point();
        const auto fb = f + near.offset();
        const auto sign = near.offset() < 0.0 ? -1.0 : 1.0;
        const auto fd = f + sign * 1.0e-12 * std::uniform_real_distribution<double> (0.0, 1.0e5) (rng);
        worstFallback = std::max (worstFallback, std::abs (dsp::clip::adaa2 (s, f, fb, fd) - adaa2Ref (s, f, fb, fd)));

        // Every spacing either side of ε2 = 10⁻⁵, where the quotients and the fallback are worst conditioned.
        for (int j = 0; j < 4; ++j)
        {
            const auto ea = near.point (-7.0, -3.0);
            const auto eb = ea + near.offset (-7.0, -3.0), ed = ea + near.offset (-7.0, -3.0);
            const auto edge = dsp::clip::adaa2 (s, ea, eb, ed);
            largest = std::max (largest, std::abs (edge));
            worstEdge = std::max (worstEdge, std::abs (edge - adaa2Ref (s, ea, eb, ed)));
        }
    }
    return { (double) worstUniform, (double) worstNear, (double) worstFallback, (double) worstEdge, largest };
}

} // namespace galena::measure
