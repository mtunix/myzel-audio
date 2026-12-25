#pragma once

#include "dsp/common/NetworkTypes.h"

#include <array>
#include <cstdint>
#include <numbers>

namespace viridian::dsp::inductor
{

// Component values: NOTES.md, "Circuit" and "Coils". The networks below are those of
// netlist/presence.cir, netlist/highpass.cir and netlist/lowpass.cir, written out.

/** One position of a switch: a coil tap with its winding resistance and the capacitor beside it. */
struct Tank
{
    double henries, ohms, farads;
};

inline constexpr std::array<Tank, 6> presenceTanks { { { 2.0, 85.0, 100.0e-9 },
                                                       { 1.1, 59.0, 47.0e-9 },
                                                       { 0.45, 35.0, 22.0e-9 },
                                                       { 0.2, 32.0, 12.2e-9 },
                                                       { 0.2, 32.0, 4.7e-9 },
                                                       { 0.2, 32.0, 2.42e-9 } } };

inline constexpr std::array<Tank, 4> highPassTanks { { { 10.0, 1000.0, 1.0e-6 },
                                                       { 7.0, 800.0, 0.47e-6 },
                                                       { 3.0, 490.0, 0.22e-6 },
                                                       { 1.3, 310.0, 0.122e-6 } } };

inline constexpr std::array<double, 5> lowPassHz { 6000.0, 8000.0, 10000.0, 14000.0, 18000.0 };

/** The presence amplifier: input and feedback arms, their node to the virtual earth, the leg's series resistor, the pot. */
inline constexpr double armOhms = 6800.0, nodeOhms = 8200.0, legOhms = 2700.0, presencePot = 10.0e3;

/** What the leg's current is worth at the output: node + arm + node (the two arms halve it). */
inline constexpr double transferOhms = 2.0 * nodeOhms + armOhms;

/** Hi-Q: a tap of twice the inductance and half the capacitor, the same resistors (ours, NOTES.md). */
inline constexpr double hiQFactor = 2.0;

/** The high-pass's termination (R70) and what drives it (ours). */
inline constexpr double highPassLoad = 5100.0, highPassSource = 300.0;

/** The switched presence tank with Hi-Q applied. */
constexpr Tank presenceTank (int position, bool hiQ) noexcept
{
    auto t = presenceTanks[(std::size_t) position];
    if (hiQ)
    {
        t.henries *= hiQFactor;
        t.farads /= hiQFactor;
    }
    return t;
}

/** The leg's resistance and its share of the input at a wiper position (0 full cut, 1 full boost). */
constexpr double legResistance (double wiper, double winding) noexcept
{
    const auto a = 1.0 - wiper;
    return legOhms + winding + transferOhms * a + presencePot * a * (1.0 - a);
}

constexpr double legShare (double wiper) noexcept { return 2.0 * wiper - 1.0; }

inline constexpr double omegaRef = 2.0 * std::numbers::pi * 1000.0;     // the polynomials are in s / omegaRef

struct PresenceTopology
{
    enum ControlIndex
    {
        position,
        hiQ,
        gain,
        trim,           // the tank's frequency, +- trimRange (Tolerance)
        numControls
    };

    static constexpr double trimRange = 0.1;

    static constexpr std::array<NetworkControl, numControls> controls { {
        { "mid_freq", NetworkControl::Kind::selector, 6, 2.0 },
        { "hi_q", NetworkControl::Kind::selector, 2, 0.0 },
        { "mid_gain", NetworkControl::Kind::pot, 0, 0.5 },
        { "mid_trim", NetworkControl::Kind::pot, 0, 0.5 },
    } };

    static constexpr int maxBlocks = 1, maxDegree = 2, maxSections = 1;
    static constexpr double omegaRef = inductor::omegaRef;
    using Polynomials = NetworkPolynomials<maxBlocks, maxDegree>;

    /** 1 + transfer share / (R + s L + 1 / (s C)). */
    static void evaluate (const double* c, Polynomials& out) noexcept
    {
        const auto t = presenceTank ((int) c[position], c[hiQ] > 0.5);
        const auto w = omegaRef / (1.0 + trimRange * (2.0 * c[trim] - 1.0));
        const auto r = legResistance (c[gain], t.ohms), k = transferOhms * legShare (c[gain]);
        const auto lc = t.henries * t.farads * w * w, rc = t.farads * w;
        out.numBlocks = 1;
        out.gain = 1.0;
        auto& b = out.blocks[0];
        b.numDegree = b.denDegree = 2;
        b.controls = 0xFu;
        b.num = { 1.0, (r + k) * rc, lc };
        b.den = { 1.0, r * rc, lc };
    }
};

struct HighPassTopology
{
    enum ControlIndex
    {
        position,
        numControls
    };

    static constexpr std::array<NetworkControl, numControls> controls { { { "hpf", NetworkControl::Kind::selector, 4, 0.0 } } };

    static constexpr int maxBlocks = 1, maxDegree = 3, maxSections = 0;
    static constexpr double omegaRef = inductor::omegaRef;
    using Polynomials = NetworkPolynomials<maxBlocks, maxDegree>;

    /** C - L - C into the load, over the resistive divider (the pass band at 0 dB). */
    static void evaluate (const double* c, Polynomials& out) noexcept
    {
        const auto& t = highPassTanks[(std::size_t) c[position]];
        const auto w = omegaRef, cw = t.farads * w, lw = t.henries * w;
        const auto rs = highPassSource, rl = highPassLoad, r = t.ohms;
        out.numBlocks = 1;
        out.gain = rs + rl;
        auto& b = out.blocks[0];
        b.numDegree = b.denDegree = 3;
        b.controls = 1u;
        // Z1 = (1 + s C Rs) / (s C), Z2 = (1 + s C Rl) / (s C), Zl = r + s L; all times (s C)^2.
        b.num = { 0.0, 0.0, r * cw * cw, lw * cw * cw };
        b.den = { 1.0,
                  cw * (rs + rl + 2.0 * r),
                  cw * cw * (rs * rl + r * (rs + rl)) + 2.0 * lw * cw,
                  lw * cw * cw * (rs + rl) };
    }
};

struct LowPassTopology
{
    enum ControlIndex
    {
        position,
        numControls
    };

    static constexpr std::array<NetworkControl, numControls> controls { { { "lpf", NetworkControl::Kind::selector, 5, 4.0 } } };

    static constexpr int maxBlocks = 2, maxDegree = 2, maxSections = 2;
    static constexpr double omegaRef = inductor::omegaRef;
    using Polynomials = NetworkPolynomials<maxBlocks, maxDegree>;

    /** 18 dB/oct Butterworth: an RC and a second-order section of Q 1 (ours, NOTES.md). */
    static void evaluate (const double* c, Polynomials& out) noexcept
    {
        const auto w = lowPassHz[(std::size_t) c[position]] / 1000.0;
        out.numBlocks = 2;
        out.gain = 1.0;
        auto& a = out.blocks[0];
        a.numDegree = 0;
        a.denDegree = 1;
        a.controls = 1u;
        a.num = { w, 0.0, 0.0 };
        a.den = { w, 1.0, 0.0 };
        auto& b = out.blocks[1];
        b.numDegree = 0;
        b.denDegree = 2;
        b.controls = 1u;
        b.num = { w * w, 0.0, 0.0 };
        b.den = { w * w, w, 1.0 };
    }
};

} // namespace viridian::dsp::inductor
