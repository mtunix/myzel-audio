#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Character's curves with their antiderivatives (NOTES.md, Antialiasing, Tabulation plan), and
// second-order antiderivative antialiasing on them.

namespace basalt::dsp::character
{

/**
    An odd, saturating curve f as a quintic Hermite spline (f, f' and f'' exact at the knots), and
    the spline's own first and second antiderivatives F1 and F2, F(0) = 0: each cell one polynomial,
    so ADAA is exact for the curve that is drawn. Beyond the last knot f stays at its value there.
*/
class ShapeTable
{
public:
    static constexpr int cellsPerUnit = 16;

    /** One value of the curve with its first two derivatives. */
    struct Knot
    {
        double f = 0.0, d1 = 0.0, d2 = 0.0;
    };

    /** Allocates. `range` is where the curve has reached its asymptote to double precision. */
    template <typename Curve>
    ShapeTable (int range, Curve&& curve)
        : end (range)
    {
        constexpr auto h = 1.0 / cellsPerUnit;
        cells.resize ((size_t) (range * cellsPerUnit));
        auto f1 = 0.0, f2 = 0.0;
        auto left = curve (0.0);

        for (size_t i = 0; i < cells.size(); ++i)
        {
            const auto right = curve ((double) (i + 1) * h);
            const auto v0 = h * left.d1, c0 = h * h * left.d2;
            const auto step = right.f - left.f - v0 - 0.5 * c0;
            const auto slope = h * right.d1 - v0 - c0;
            const auto bend = h * h * right.d2 - c0;
            const std::array<double, 6> a { left.f, v0, 0.5 * c0,
                                            10.0 * step - 4.0 * slope + 0.5 * bend,
                                            -15.0 * step + 7.0 * slope - bend,
                                            6.0 * step - 3.0 * slope + 0.5 * bend };

            auto& c = cells[i];
            c[0] = f2;
            c[1] = h * f1;
            for (size_t k = 0; k < a.size(); ++k)
                c[k + 2] = h * h * a[k] / (double) ((k + 1) * (k + 2));

            f2 = c[0] + c[1];
            for (size_t k = 0; k < a.size(); ++k)
            {
                f1 += h * a[k] / (double) (k + 1);
                f2 += c[k + 2];
            }
            left = right;
        }

        endF = left.f;
        endF1 = f1;
        endF2 = f2;
    }

    double value (double x) const noexcept
    {
        const auto m = std::abs (x);
        auto y = endF;
        if (m < end)
        {
            const auto [c, t] = locate (m);
            y = (2.0 * c[2] + t * (6.0 * c[3] + t * (12.0 * c[4] + t * (20.0 * c[5] + t * (30.0 * c[6] + t * 42.0 * c[7])))))
                * (double) (cellsPerUnit * cellsPerUnit);
        }
        return std::copysign (y, x);
    }

    /** f', even in x. */
    double slope (double x) const noexcept
    {
        const auto m = std::abs (x);
        if (m >= end)
            return 0.0;
        const auto [c, t] = locate (m);
        return (6.0 * c[3] + t * (24.0 * c[4] + t * (60.0 * c[5] + t * (120.0 * c[6] + t * 210.0 * c[7]))))
             * (double) (cellsPerUnit * cellsPerUnit * cellsPerUnit);
    }

    /** Even in x. */
    double first (double x) const noexcept
    {
        const auto m = std::abs (x);
        if (m >= end)
            return endF1 + endF * (m - end);

        const auto [c, t] = locate (m);
        return (c[1] + t * (2.0 * c[2] + t * (3.0 * c[3] + t * (4.0 * c[4] + t * (5.0 * c[5] + t * (6.0 * c[6] + t * 7.0 * c[7]))))))
             * (double) cellsPerUnit;
    }

    /** Odd in x. */
    double second (double x) const noexcept
    {
        const auto m = std::abs (x);
        auto y = 0.0;
        if (m >= end)
        {
            const auto over = m - end;
            y = endF2 + over * (endF1 + 0.5 * endF * over);
        }
        else
        {
            const auto [c, t] = locate (m);
            y = c[0] + t * (c[1] + t * (c[2] + t * (c[3] + t * (c[4] + t * (c[5] + t * (c[6] + t * c[7]))))));
        }
        return std::copysign (y, x);
    }

private:
    using Cell = std::array<double, 8>;     // F2 over the cell, in t from 0 to 1

    struct Place
    {
        const Cell& cell;
        double t;
    };

    Place locate (double magnitude) const noexcept
    {
        const auto scaled = magnitude * cellsPerUnit;
        const auto i = std::min ((size_t) scaled, cells.size() - 1);
        return { cells[i], scaled - (double) i };
    }

    std::vector<Cell> cells;
    double end, endF = 0.0, endF1 = 0.0, endF2 = 0.0;
};

/** Warm's curve, tanh. Built on first use, never on the audio thread (Character's constructor). */
const ShapeTable& warmTable();

/** Edge's: a hard clip at ±1 with its corners rounded, knee hardness 2.5, slope 1 at rest (NOTES.md, Edge). */
const ShapeTable& edgeTable();

inline constexpr double edgeHardness = 2.5;

/**
    Second-order antiderivative antialiasing of a table's curve (NOTES.md, Antialiasing): one
    sample of delay, and at small signals the mean of the last three inputs.
*/
class Adaa2
{
public:
    // Inputs nearer than this take the expansions. They keep the three-sample mean exactly, so the
    // quietest signals have the same response as the rest and the dry path still matches.
    static constexpr double close = 1.0e-4;

    /** As if the input had been x1 now and x2 before it. */
    void start (const ShapeTable& table, double now, double before) noexcept
    {
        x1 = now;
        x2 = before;
        f2x1 = table.second (x1);
        d1 = divided (table, x1, x2, f2x1, table.second (x2));
    }

    double process (const ShapeTable& table, double x) noexcept
    {
        const auto f2x = table.second (x);
        const auto d = divided (table, x, x1, f2x, f2x1);
        const auto span = x - x2;
        double y;

        if (std::abs (span) >= close)
        {
            y = 2.0 * (d - d1) / span;
        }
        else
        {
            const auto middle = 0.5 * (x + x2), delta = middle - x1;
            y = std::abs (delta) < close ? table.value ((x + x1 + x2) * (1.0 / 3.0))
                                         : 2.0 / delta * (table.first (middle) + (f2x1 - table.second (middle)) / delta);
        }

        x2 = x1;
        x1 = x;
        f2x1 = f2x;
        d1 = d;
        return y;
    }

private:
    static double divided (const ShapeTable& table, double a, double b, double f2a, double f2b) noexcept
    {
        const auto span = a - b;
        if (std::abs (span) >= close)
            return (f2a - f2b) / span;
        const auto middle = 0.5 * (a + b);
        return table.first (middle) + table.slope (middle) * span * span * (1.0 / 24.0);
    }

    double x1 = 0.0, x2 = 0.0, f2x1 = 0.0, d1 = 0.0;
};

} // namespace basalt::dsp::character
