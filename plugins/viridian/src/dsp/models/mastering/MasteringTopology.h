#pragma once

#include "dsp/common/NetworkTypes.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace viridian::dsp::mastering
{

/** A knob's range on a logarithmic pot. */
struct LogRange
{
    double min, max;

    constexpr double ratio() const noexcept { return max / min; }
    double at (double x) const noexcept { return min * std::pow (ratio(), x); }
    double position (double v) const noexcept { return std::log (v / min) / std::log (ratio()); }
};

inline constexpr LogRange hpfHz { 10.0, 500.0 }, lowHz { 15.0, 800.0 }, lowMidHz { 120.0, 8000.0 }, highMidHz { 400.0, 26000.0 },
    highHz { 400.0, 26000.0 }, lpfHz { 2000.0, 40000.0 }, bandQ { 0.4, 4.0 };
inline constexpr double maxGainDb = 15.0;

/**
    A shelf's pole Q over the knob's: the middle of the Q travel is the steepest slope without a
    bump, above it the shelf overshoots at both ends of its slope (NOTES.md, "Shelves").
*/
inline constexpr double shelfQ = std::numbers::sqrt2 / 2.0 / 1.2649110640673518;

/**
    Our own circuit (NOTES.md, "Circuit"): six buffered second-order sections in series, written out
    as the polynomials tools/netlist would generate for them. Each band is a block of its own, so
    moving a knob re-designs one MatchedSection.
*/
struct MasteringTopology
{
    enum ControlIndex
    {
        hpfIn,
        hpfFreq,
        lpfIn,
        lpfFreq,
        lowBell,
        lowFreq,
        lowGain,
        lowQ,
        lowMidFreq,
        lowMidGain,
        lowMidQ,
        highMidFreq,
        highMidGain,
        highMidQ,
        highBell,
        highFreq,
        highGain,
        highQ,
        numControls
    };

    static constexpr std::array<NetworkControl, numControls> controls { {
        { "hpf_in", NetworkControl::Kind::selector, 2, 0.0 },
        { "hpf_freq", NetworkControl::Kind::pot, 0, 0.0 },
        { "lpf_in", NetworkControl::Kind::selector, 2, 0.0 },
        { "lpf_freq", NetworkControl::Kind::pot, 0, 1.0 },
        { "low_bell", NetworkControl::Kind::selector, 2, 0.0 },
        { "low_freq", NetworkControl::Kind::pot, 0, 0.5 },
        { "low_gain", NetworkControl::Kind::pot, 0, 0.5 },
        { "low_q", NetworkControl::Kind::pot, 0, 0.5 },
        { "lm_freq", NetworkControl::Kind::pot, 0, 0.5 },
        { "lm_gain", NetworkControl::Kind::pot, 0, 0.5 },
        { "lm_q", NetworkControl::Kind::pot, 0, 0.5 },
        { "hm_freq", NetworkControl::Kind::pot, 0, 0.5 },
        { "hm_gain", NetworkControl::Kind::pot, 0, 0.5 },
        { "hm_q", NetworkControl::Kind::pot, 0, 0.5 },
        { "high_bell", NetworkControl::Kind::selector, 2, 0.0 },
        { "high_freq", NetworkControl::Kind::pot, 0, 0.5 },
        { "high_gain", NetworkControl::Kind::pot, 0, 0.5 },
        { "high_q", NetworkControl::Kind::pot, 0, 0.5 },
    } };

    static constexpr int maxBlocks = 6, maxDegree = 2, maxSections = 6;
    static constexpr double omegaRef = 2.0 * std::numbers::pi * 1000.0;     // the polynomials are in s / omegaRef

    using Polynomials = NetworkPolynomials<maxBlocks, maxDegree>;
    using Block = Polynomials::Block;

    static void evaluate (const double* c, Polynomials& out) noexcept
    {
        out.numBlocks = 0;
        out.gain = 1.0;
        auto next = [&out] (std::uint32_t mask) -> Block&
        {
            auto& b = out.blocks[(std::size_t) out.numBlocks++];
            b.numDegree = b.denDegree = 2;
            b.controls = mask;
            return b;
        };

        if (c[hpfIn] > 0.5)
            highPass (next (bits (hpfIn, hpfFreq)), hpfHz.at (c[hpfFreq]));
        band (next (bits (lowBell, lowFreq, lowGain, lowQ)), c[lowBell] > 0.5 ? Shape::bell : Shape::lowShelf, lowHz, c + lowFreq);
        band (next (bits (lowMidFreq, lowMidGain, lowMidQ)), Shape::bell, lowMidHz, c + lowMidFreq);
        band (next (bits (highMidFreq, highMidGain, highMidQ)), Shape::bell, highMidHz, c + highMidFreq);
        band (next (bits (highBell, highFreq, highGain, highQ)), c[highBell] > 0.5 ? Shape::bell : Shape::highShelf, highHz, c + highFreq);
        if (c[lpfIn] > 0.5)
            lowPass (next (bits (lpfIn, lpfFreq)), lpfHz.at (c[lpfFreq]));
    }

private:
    enum class Shape
    {
        bell,
        lowShelf,
        highShelf
    };

    template <typename... I>
    static constexpr std::uint32_t bits (I... i) noexcept
    {
        return ((1u << i) | ...);
    }

    static double omega (double hz) noexcept { return hz * 2.0 * std::numbers::pi / omegaRef; }

    /** freq, gain and Q pots in this order. The inverse of a gain swaps num and den: cut is exactly boost undone. */
    static void band (Block& b, Shape shape, const LogRange& hz, const double* pots) noexcept
    {
        const auto w = omega (hz.at (pots[0]));
        const auto a = std::pow (10.0, maxGainDb * (2.0 * pots[1] - 1.0) / 40.0);
        const auto q = bandQ.at (pots[2]);
        if (shape == Shape::bell)
        {
            b.num = { w * w, a * w / q, 1.0 };
            b.den = { w * w, w / (a * q), 1.0 };
            return;
        }
        // The steep ends sqrt a apart around w: gain a^2 on the shelf's side, 1 on the other.
        const auto r = std::sqrt (a), k = w / (q * shelfQ);
        if (shape == Shape::lowShelf)
        {
            b.num = { a * w * w, r * k, 1.0 };
            b.den = { w * w / a, k / r, 1.0 };
        }
        else
        {
            b.num = { w * w, r * k, a };
            b.den = { w * w, k / r, 1.0 / a };
        }
    }

    static void highPass (Block& b, double hz) noexcept
    {
        const auto w = omega (hz);
        b.num = { 0.0, 0.0, 1.0 };
        b.den = { w * w, std::numbers::sqrt2 * w, 1.0 };
    }

    static void lowPass (Block& b, double hz) noexcept
    {
        const auto w = omega (hz);
        b.num = { w * w, 0.0, 0.0 };
        b.den = { w * w, std::numbers::sqrt2 * w, 1.0 };
    }
};

} // namespace viridian::dsp::mastering
