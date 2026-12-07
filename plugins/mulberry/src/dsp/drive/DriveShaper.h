#pragma once

#include "dsp/drive/DriveFit.h"

#include <array>
#include <functional>
#include <vector>

namespace mulberry::dsp::drive
{

/**
    A curve f(u), tabulated for the audio thread with its antiderivative F(u) = integral of f
    from 0 (cubic Hermite with exact slopes), so the stage evaluates the first-order
    antiderivative antialiasing quotient (F(b) - F(a)) / (b - a) without pow(). Each side of 0
    has its own table, so the curve may be anything with f(0) = 0. Built once (allocates);
    read-only afterwards, so the stage's instances share it.

    The grid is fine where the curves bend (1/1024 up to |u| = 8) and coarser on the flat (1/32
    to 64, 1/2 to 1024); past 1024 the curve continues along its last tangent.
*/
class Shaper
{
public:
    using Curve = std::function<double (double)>;

    /** The curve, its slope, and the point that maps to 0 (the operating point). */
    void build (const Curve& value, const Curve& slope, double operatingPoint)
    {
        for (int side = 0; side < 2; ++side)
        {
            const auto sign = side == 0 ? 1.0 : -1.0;
            auto& t = tables[(size_t) side];
            t.assign ((size_t) numNodes, {});
            double H = 0.0, previous = 0.0;
            size_t index = 0;
            for (const auto& s : segments)
                for (int i = 0; i < s.count; ++i, ++index)
                {
                    const auto x = s.start + (double) i * s.step;
                    H += integral (value, sign, previous, x);
                    previous = x;
                    t[index] = { H, sign * value (sign * x), slope (sign * x) };
                }
        }

        // The tabulated value, so the operating point maps to exactly 0: silence in, silence out.
        offset0 = this->value (operatingPoint);
        slope0 = slope (operatingPoint);
    }

    /** f(u), from the table. */
    double value (double u) const noexcept
    {
        const auto& t = tables[u >= 0.0 ? 0 : 1];
        const auto x = std::abs (u);
        double h;
        if (x >= tail)
        {
            const auto& e = t.back();
            h = e.h + e.dh * (x - tail);
        }
        else
        {
            const auto [i, fraction, step] = locate (x);
            const auto& a = t[i];
            const auto& b = t[i + 1];
            h = hermite (a.h, b.h, a.dh * step, b.dh * step, fraction);
        }
        return u >= 0.0 ? h : -h;
    }

    /** F(u) = the integral of f from 0 to u. */
    double antiderivative (double u) const noexcept
    {
        const auto& t = tables[u >= 0.0 ? 0 : 1];
        const auto x = std::abs (u);
        if (x >= tail)
        {
            const auto& e = t.back();
            const auto d = x - tail;
            return e.H + e.h * d + 0.5 * e.dh * d * d;
        }
        const auto [i, fraction, step] = locate (x);
        const auto& a = t[i];
        const auto& b = t[i + 1];
        return hermite (a.H, b.H, a.h * step, b.h * step, fraction);
    }

    /** The curve normalised to slope 1 and 0 at its operating point. */
    double normalise (double raw) const noexcept { return (raw - offset0) / slope0; }

private:
    // Indexed by x = |u|. On the negative side a node holds h = -f(-x) and H = F(-x), so both
    // sides read the same way: d F(-x) / dx = -f(-x) = h, and the slope of h is f'(-x).
    struct Node
    {
        double H = 0.0, h = 0.0, dh = 0.0;
    };

    struct Segment
    {
        double start, step, perStep;    // the steps are powers of two: multiplying is exact
        int count;          // nodes, the first one shared with the previous segment's last
        int first;          // index of the first node
    };

    static constexpr std::array<Segment, 3> segments { {
        { 0.0,  1.0 / 1024.0, 1024.0, 8193,     0 },
        { 8.0,  1.0 / 32.0,   32.0,   1793,  8193 },
        { 64.0, 0.5,          2.0,    1921,  9986 },
    } };
    static constexpr int numNodes = segments[2].first + segments[2].count;
    static constexpr double tail = 64.0 + 0.5 * 1920.0;

    struct Place
    {
        size_t index;
        double x, step;
    };

    static Place locate (double x) noexcept
    {
        for (const auto& s : segments)
            if (x < s.start + (double) (s.count - 1) * s.step)
            {
                const auto pos = (x - s.start) * s.perStep;
                const auto i = std::min ((int) pos, s.count - 2);
                return { (size_t) (s.first + i), pos - (double) i, s.step };
            }
        const auto& s = segments.back();
        return { (size_t) (s.first + s.count - 2), 1.0, s.step };
    }

    static double hermite (double y0, double y1, double d0, double d1, double x) noexcept
    {
        const auto x2 = x * x, x3 = x2 * x;
        return (2.0 * x3 - 3.0 * x2 + 1.0) * y0 + (x3 - 2.0 * x2 + x) * d0 + (-2.0 * x3 + 3.0 * x2) * y1 + (x3 - x2) * d1;
    }

    /** Five-point Gauss-Legendre of sign * f(sign * s) over [a, b] (each grid cell). */
    static double integral (const Curve& value, double sign, double a, double b)
    {
        if (b <= a)
            return 0.0;
        constexpr std::array<double, 5> nodesX { 0.0, -0.5384693101056831, 0.5384693101056831, -0.9061798459386640, 0.9061798459386640 };
        constexpr std::array<double, 5> weights { 0.5688888888888889, 0.4786286704993665, 0.4786286704993665, 0.2369268850561891, 0.2369268850561891 };
        const auto mid = 0.5 * (a + b), half = 0.5 * (b - a);
        double sum = 0.0;
        for (size_t k = 0; k < 5; ++k)
            sum += weights[k] * sign * value (sign * (mid + half * nodesX[k]));
        return sum * half;
    }

    static_assert (segments[1].first == segments[0].count && segments[2].first == segments[1].first + segments[1].count);

    std::array<std::vector<Node>, 2> tables;
    double offset0 = 0.0, slope0 = 1.0;
};

/** A fit and its curve, tabulated around its operating point. */
struct CircuitShapers
{
    void build (const FitParams& params)
    {
        fit = params;
        main.build ([params] (double u) { return rawShape (params, u); }, [params] (double u) { return rawSlope (params, u); }, params.bias);
    }

    FitParams fit;
    Shaper main;
};

} // namespace mulberry::dsp::drive
