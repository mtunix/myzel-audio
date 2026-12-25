#include "dsp/models/passive/ValveCurve.h"

#include "dsp/models/passive/PassiveTopology.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace viridian::dsp::passive
{

namespace
{
    double softplus (double x) noexcept { return x > 40.0 ? x : std::log1p (std::exp (x)); }

    /** Koren's triode: plate current for the grid's and the plate's volts over the cathode. */
    struct Triode
    {
        double mu, ex, kg1, kp, kvb;

        double current (double grid, double plate) const noexcept
        {
            if (plate <= 0.0)
                return 0.0;
            const auto e = plate / kp * softplus (kp * (1.0 / mu + grid / std::sqrt (kvb + plate * plate)));
            return 2.0 * std::pow (e, ex) / kg1;
        }
    };

    constexpr Triode ax7 { 100.0, 1.4, 1060.0, 600.0, 300.0 }, au7 { 21.5, 1.3, 1180.0, 84.0, 300.0 };

    /** Grid conduction (common/dsp/KorenTriode.h, GridDiode). */
    double gridCurrent (double grid) noexcept { return softplus (11.6 * (grid - 0.2)) / (11.6 * 2000.0); }

    /** The root of f between lo and hi, f (lo) and f (hi) of different sign (Illinois' false position). */
    template <typename F>
    double root (F&& f, double lo, double hi) noexcept
    {
        auto fLo = f (lo), fHi = f (hi);
        int side = 0;
        for (int i = 0; i < 200 && std::abs (hi - lo) > 1.0e-13 * (1.0 + std::abs (hi)); ++i)
        {
            const auto x = (fLo * hi - fHi * lo) / (fLo - fHi);
            const auto y = f (x);
            if (std::abs (y) < 1.0e-15)
                return x;
            if ((y > 0.0) == (fHi > 0.0))
            {
                hi = x;
                fHi = y;
                if (side == -1)
                    fLo *= 0.5;
                side = -1;
            }
            else
            {
                lo = x;
                fLo = y;
                if (side == 1)
                    fHi *= 0.5;
                side = 1;
            }
        }
        return 0.5 * (lo + hi);
    }

    // The drawing's values (NOTES.md): volts and ohms.
    constexpr double firstSupply = 250.0, firstPlate = 200.0e3, firstCathode = 820.0;
    constexpr double secondSupply = 290.0, secondBias = 31.0, secondCathode = 4700.0, secondGridSource = 60.0e3;
    // The secondary's own 620 ohm beside the 600 ohm line it feeds.
    constexpr double load = 620.0 * 600.0 / (620.0 + 600.0);
    // Ours: the valves of each pair apart by a few per cent, the transformer's ratio.
    constexpr double firstMatch = 1.03, secondMatch = 0.96, turnsRatio = 2.0;
    constexpr double plateToPlate = load * turnsRatio * turnsRatio;
    constexpr double interstageRatio = 2.0;     // 10k : 10k + 10k, into the first pair's grids

    double firstPlateCurrent (double grid, double cathode, double match) noexcept
    {
        const auto most = (firstSupply - cathode) / firstPlate;
        return root ([=] (double i) { return i - match * ax7.current (grid - cathode, firstSupply - firstPlate * i - cathode); }, 0.0, most);
    }

    /** The first pair on its common cathode resistor: the difference of the plates for a grid-to-grid drive. */
    double firstStage (double drive) noexcept
    {
        auto left = 0.0, right = 0.0;
        root ([&] (double cathode)
              {
                  left = firstPlateCurrent (0.5 * drive, cathode, 1.0);
                  right = firstPlateCurrent (-0.5 * drive, cathode, firstMatch);
                  return cathode / firstCathode - left - right;
              },
              0.0, 60.0);
        return firstPlate * (left - right);
    }

    /** The output pair, each cathode held by its capacitor, on the transformer: the secondary's volts for a grid-to-grid drive. */
    double secondStage (double drive, double cathode) noexcept
    {
        auto grid = [=] (double volts)
        {
            const auto open = secondBias - cathode + volts;
            return root ([=] (double v) { return v - open + secondGridSource * gridCurrent (v); }, std::min (open, 0.0) - 60.0, std::max (open, 0.0) + 1.0);
        };
        const auto up = grid (0.5 * drive), down = grid (-0.5 * drive);
        const auto most = secondSupply - cathode;
        const auto swing = root ([=] (double v)
                                 {
                                     const auto i = au7.current (up, most - v) - secondMatch * au7.current (down, most + v);
                                     return v - i * plateToPlate / 4.0;
                                 },
                                 -most, most);
        return 2.0 * swing / turnsRatio;
    }
} // namespace

const ValveCurve& ValveCurve::get()
{
    static const ValveCurve curve;
    return curve;
}

ValveCurve::ValveCurve()
{
    const auto cathode = root ([] (double v) { return v / secondCathode - au7.current (secondBias - v, secondSupply - v); }, secondBias, 90.0);
    const auto rest = firstStage (0.0);
    auto open = [=] (double e) { return secondStage (firstStage (e) - rest, cathode); };
    const auto zero = open (0.0);
    constexpr double small = 1.0e-3;
    const auto openGain = (open (small) - open (-small)) / (2.0 * small);

    // The feedback leaves the gain that makes up the networks' loss behind the interstage's step-up.
    const auto closedGain = 1.0 / (interstageRatio * PassiveTopology::flatLoss());
    // The loop closed: the input that gives e at the first grids is e + beta y (e), monotonic in e.
    const auto beta = 1.0 / closedGain - 1.0 / openGain;
    loop = beta * openGain;
    std::vector<double> x, y;
    constexpr int half = 220;
    constexpr double widest = 9.0, bend = 5.0;
    for (int i = -half; i <= half; ++i)
    {
        const auto e = widest * std::sinh (bend * i / half) / std::sinh (bend);
        y.push_back (i == 0 ? 0.0 : open (e) - zero);
        x.push_back ((e + beta * y.back()) * closedGain);
    }

    // The residual at the table's knots, by the cubic through the four solved points around each.
    auto solved = [&] (double at)
    {
        const auto next = (size_t) (std::upper_bound (x.begin(), x.end(), at) - x.begin());
        const auto first = std::clamp (next, (size_t) 2, x.size() - 2) - 2;
        auto sum = 0.0;
        for (size_t i = first; i < first + 4; ++i)
        {
            auto weight = 1.0;
            for (size_t j = first; j < first + 4; ++j)
                if (j != i)
                    weight *= (at - x[j]) / (x[i] - x[j]);
            sum += weight * (y[i] - x[i]);
        }
        return sum;
    };
    std::vector<double> knots ((size_t) cells + 1);
    for (int i = 0; i <= cells; ++i)
        knots[(size_t) i] = i == cells / 2 ? 0.0 : solved (-range + i * step);
    auto slope = [&] (int i)
    {
        if (i <= 0 || i >= cells)
            return -step;       // the output stands still beyond the table
        return 0.5 * (knots[(size_t) i + 1] - knots[(size_t) i - 1]);
    };

    auto area = 0.0;
    for (int i = 0; i < cells; ++i)
    {
        const auto p = knots[(size_t) i], q = knots[(size_t) i + 1], m = slope (i), n = slope (i + 1);
        auto& cell = table[(size_t) i];
        cell.c = { p, m, 3.0 * (q - p) - 2.0 * m - n, 2.0 * (p - q) + m + n };
        cell.integral = area;
        area += step * (cell.c[0] + cell.c[1] / 2.0 + cell.c[2] / 3.0 + cell.c[3] / 4.0);
    }
    const auto middle = table[(size_t) cells / 2].integral;
    for (auto& cell : table)
        cell.integral -= middle;
    lowEnd = knots.front();
    highEnd = knots.back();
    lowIntegral = -middle;
    highIntegral = area - middle;
}

double ValveCurve::residual (double x) const noexcept
{
    if (! (x > -range))     // NaN too: it must not become an index
        return lowEnd - (x + range);
    if (! (x < range))
        return highEnd - (x - range);
    const auto u = (x + range) / step;
    const auto i = std::min ((int) u, cells - 1);
    const auto t = u - i;
    const auto& c = table[(size_t) i].c;
    return c[0] + t * (c[1] + t * (c[2] + t * c[3]));
}

double ValveCurve::integral (double x) const noexcept
{
    if (! (x > -range))     // NaN too: it must not become an index
    {
        const auto d = x + range;
        return lowIntegral + d * (lowEnd - 0.5 * d);
    }
    if (! (x < range))
    {
        const auto d = x - range;
        return highIntegral + d * (highEnd - 0.5 * d);
    }
    const auto u = (x + range) / step;
    const auto i = std::min ((int) u, cells - 1);
    const auto t = u - i;
    const auto& cell = table[(size_t) i];
    return cell.integral + step * t * (cell.c[0] + t * (cell.c[1] / 2.0 + t * (cell.c[2] / 3.0 + t * cell.c[3] / 4.0)));
}

} // namespace viridian::dsp::passive
