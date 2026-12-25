#pragma once

#include "dsp/common/NetworkTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace viridian::dsp::passive
{

// The frequency switches' parts, one per position (NOTES.md, "Circuit").
inline constexpr std::array<double, 4> boostFarads { 2.2e-6, 1.0e-6, 470.0e-9, 330.0e-9 };
inline constexpr std::array<double, 4> attenFarads { 100.0e-9, 47.0e-9, 22.0e-9, 15.0e-9 };
inline constexpr std::array<double, 7> highFarads { 15.0e-9, 15.0e-9, 10.0e-9, 10.0e-9, 6.8e-9, 6.8e-9, 3.3e-9 };
inline constexpr std::array<double, 7> highHenries { 175.0e-3, 100.0e-3, 90.0e-3, 40.0e-3, 35.0e-3, 23.0e-3, 30.0e-3 };
inline constexpr std::array<double, 3> cutFarads { 197.0e-9, 94.0e-9, 47.0e-9 };
inline constexpr std::array<double, 11> dipHenries { 420.0e-3, 277.0e-3, 145.0e-3, 145.0e-3, 108.0e-3, 61.0e-3,
                                                     34.0e-3, 34.0e-3, 61.0e-3, 34.0e-3, 34.0e-3 };
inline constexpr std::array<double, 11> dipHz { 200.0, 300.0, 500.0, 700.0, 1000.0, 1500.0, 2000.0, 3000.0, 4000.0, 5000.0, 7000.0 };

constexpr std::array<double, 11> dipCapacitors() noexcept
{
    std::array<double, 11> c {};
    for (std::size_t i = 0; i < c.size(); ++i)
    {
        const auto w = 2.0 * std::numbers::pi * dipHz[i];
        c[i] = 1.0 / (w * w * dipHenries[i]);
    }
    return c;
}

/** The capacitor that puts each tap on its legend (the drawing gives the parts, not their pairs). */
inline constexpr std::array<double, 11> dipFarads = dipCapacitors();

constexpr NetworkControl pot (const char* name, double start) { return { name, NetworkControl::Kind::pot, 0, start }; }

template <std::size_t N>
constexpr NetworkControl partSwitch (const char* name, const std::array<double, N>& values, double start)
{
    return { name, NetworkControl::Kind::stepped, (int) N, start, values.data() };
}

/** Sums of products of a network's branches: its spanning trees by which of the reactive branches they hold. */
struct TreeTable
{
    static constexpr int numScalars = 5, numReactive = 4, numEdges = numScalars + numReactive;
    static constexpr int maxTrees = 126;                // 9 over 4

    std::array<std::uint16_t, (std::size_t) maxTrees> trees {};
    int size = 0;
};

// The program network's nodes: the source, ground, the high boost's wiper, its cold end (A), the output, the high atten's foot (F).
enum ProgramNode
{
    src,
    gnd,
    wiper,
    a,
    o,
    f
};

// The resistive branches first, then the reactive ones: high boost leg, low atten, high atten, low boost.
inline constexpr std::array<std::array<int, 2>, (std::size_t) TreeTable::numEdges> branches { {
    { src, wiper }, { wiper, a }, { a, o }, { o, f }, { o, gnd },
    { wiper, o }, { a, o }, { a, f }, { f, gnd },
} };

/** Every four branches without a loop over the nodes; with `split` those that join src and o and leave ground apart. */
constexpr TreeTable spanningTrees (bool split) noexcept
{
    TreeTable t;
    for (unsigned set = 0; set < 1u << TreeTable::numEdges; ++set)
    {
        std::array<int, 6> part { 0, 1, 2, 3, 4, 5 };
        if (! split)
            part[(std::size_t) gnd] = part[(std::size_t) src];
        int count = 0;
        bool loop = false;
        for (std::size_t e = 0; e < branches.size() && ! loop; ++e)
            if ((set >> e & 1u) != 0)
            {
                ++count;
                const auto p = part[(std::size_t) branches[e][0]], q = part[(std::size_t) branches[e][1]];
                loop = p == q;
                for (auto& n : part)
                    n = n == q ? p : n;
            }
        if (count == 4 && ! loop && (! split || (part[(std::size_t) src] == part[(std::size_t) o] && part[(std::size_t) src] != part[(std::size_t) gnd])))
            t.trees[(std::size_t) t.size++] = (std::uint16_t) set;
    }
    return t;
}

/**
    The program equaliser and the dip (netlist/program.cir, netlist/dip.cir) as polynomials. The
    program network is one interacting LCR network of degree 5: its transfer function is written as
    Kirchhoff's sum over spanning trees, every term positive, so nothing cancels however far apart
    the pots' segments are. The dip is a unit of its own, driven from its own 300 ohm source.
*/
struct PassiveTopology
{
    enum ControlIndex
    {
        lowBoost,       // pots, as the fraction of their resistance in circuit
        lowAtten,
        highBoost,
        bandwidth,
        highAtten,
        dip,
        boostC,         // the switches' parts
        attenC,
        highC,
        highL,
        cutC,
        dipL,
        dipC,
        lowTrim,        // the parts' tolerance
        highTrim,
        dipTrim,
        numControls
    };

    static constexpr double trimRange = 0.25;

    static constexpr std::array<NetworkControl, numControls> controls { {
        pot ("lo_boost", 0.0), pot ("lo_atten", 0.0), pot ("hi_boost", 0.0), pot ("bandwidth", 0.5), pot ("hi_atten", 0.0), pot ("dip", 0.0),
        partSwitch ("c_boost", boostFarads, 2.0), partSwitch ("c_atten", attenFarads, 2.0),
        partSwitch ("c_high", highFarads, 3.0), partSwitch ("l_high", highHenries, 3.0), partSwitch ("c_cut", cutFarads, 1.0),
        partSwitch ("l_dip", dipHenries, 4.0), partSwitch ("c_dip", dipFarads, 4.0),
        pot ("low_trim", 0.5), pot ("high_trim", 0.5), pot ("dip_trim", 0.5),
    } };

    static constexpr int maxBlocks = 2, maxDegree = 5, maxSections = 4;
    static constexpr double omegaRef = 2.0 * std::numbers::pi * 1000.0;     // the polynomials are in s / omegaRef

    using Polynomials = NetworkPolynomials<maxBlocks, maxDegree>;
    using Block = Polynomials::Block;

    // Ohms (NOTES.md, "Circuit").
    static constexpr double source = 300.0, wiperEnd = 2.0;
    static constexpr double highBoostPot = 10.0e3, bandwidthPot = 2.5e3, coilOhms = 100.0;
    static constexpr double lowAttenPot = 100.0e3, lowAttenSeries = 1.0e3, bleed = 1.0e6;
    static constexpr double highAttenPot = 1.0e3, highAttenSeries = 75.0;
    static constexpr double lowBoostPot = 10.0e3, divider = 10.0e3, load = 10.75e3;
    static constexpr double dipSeries = 510.0, dipPot = 2.5e3, dipLeg = 300.0;

    static void evaluate (const double* c, Polynomials& out) noexcept
    {
        out.numBlocks = 2;
        out.gain = makeUp;
        program (out.blocks[0], c);
        dipSection (out.blocks[1], c);
    }

    /** What the flat networks lose at DC, which the amplifier makes up: about 27 dB. */
    static double flatLoss() noexcept
    {
        Controls flat {};
        for (std::size_t i = 0; i < flat.size(); ++i)
            flat[i] = controls[i].kind == NetworkControl::Kind::pot ? controls[i].defaultValue : 0.5;
        Block a, b;
        program (a, flat.data());
        dipSection (b, flat.data());
        return a.num[0] / a.den[0] * b.num[0] / b.den[0];
    }

private:
    using Controls = std::array<double, (std::size_t) numControls>;
    using Linear = std::array<double, 3>;       // a branch's numerator or denominator, ascending

    static constexpr TreeTable denominator = spanningTrees (false), numerator = spanningTrees (true);

    static double trim (double position) noexcept { return 1.0 + trimRange * (2.0 * position - 1.0); }

    template <std::size_t N>
    static double part (const std::array<double, N>& values, double coordinate) noexcept
    {
        const auto [low, high] = std::minmax_element (values.begin(), values.end());
        return *low + coordinate * (*high - *low);
    }

    /** The trees' sum over the common denominator: per set of reactive branches, its resistive factor times n or d of each. */
    static void sum (const TreeTable& table, const std::array<double, (std::size_t) TreeTable::numScalars>& g,
                     const std::array<Linear, 4>& n, const std::array<Linear, 4>& d, std::array<double, 6>& out) noexcept
    {
        std::array<double, 16> factor {};
        for (int t = 0; t < table.size; ++t)
        {
            const auto set = table.trees[(std::size_t) t];
            auto x = 1.0;
            for (int e = 0; e < TreeTable::numScalars; ++e)
                if ((set >> e & 1u) != 0)
                    x *= g[(std::size_t) e];
            factor[(std::size_t) (set >> TreeTable::numScalars)] += x;
        }
        out = {};
        for (std::size_t held = 0; held < factor.size(); ++held)
        {
            if (factor[held] <= 0.0)
                continue;
            std::array<double, 6> p { factor[held] };
            int degree = 0;
            for (std::size_t r = 0; r < 4; ++r)
            {
                const auto& q = (held >> r & 1u) != 0 ? n[r] : d[r];
                const int more = r == 0 ? 2 : 1;        // the high boost leg is the one with a coil
                std::array<double, 6> product {};
                for (int i = 0; i <= degree; ++i)
                    for (int j = 0; j <= more; ++j)
                        product[(std::size_t) (i + j)] += p[(std::size_t) i] * q[(std::size_t) j];
                p = product;
                degree += more;
            }
            for (std::size_t i = 0; i < out.size(); ++i)
                out[i] += p[i];
        }
    }

    static void program (Block& b, const double* c) noexcept
    {
        const auto w = omegaRef;
        const auto low = trim (c[lowTrim]), high = trim (c[highTrim]);
        const auto above = highBoostPot * (1.0 - c[highBoost]) + wiperEnd, below = highBoostPot * c[highBoost] + wiperEnd;
        const std::array<double, 5> g { 1.0 / (source + above), 1.0 / below, 1.0 / bleed, 1.0 / divider, 1.0 / load };

        const auto c1 = part (highFarads, c[highC]) * high * w, l1 = part (highHenries, c[highL]) * high * w;
        const auto r1 = bandwidthPot * c[bandwidth] + coilOhms;
        const auto ra = lowAttenPot * c[lowAtten] + wiperEnd, ta = part (attenFarads, c[attenC]) * low * w * ra;
        const auto x1 = highAttenPot * (1.0 - c[highAtten]) + wiperEnd, x2 = highAttenPot * c[highAtten] + wiperEnd;
        const auto c3 = part (cutFarads, c[cutC]) * high * w;
        const auto rb = lowBoostPot * c[lowBoost] + wiperEnd, tb = part (boostFarads, c[boostC]) * low * w * rb;

        // Admittances n / d.
        const std::array<Linear, 4> n { { { 0.0, c1, 0.0 }, { 1.0, ta }, { 1.0, c3 * (highAttenSeries + x2) }, { 1.0, tb } } };
        const std::array<Linear, 4> d { { { 1.0, c1 * r1, l1 * c1 },
                                          { lowAttenSeries + ra, lowAttenSeries * ta },
                                          { x1 + x2, c3 * (x1 * (highAttenSeries + x2) + highAttenSeries * x2) },
                                          { rb, 0.0 } } };

        b.controls = 1u << lowBoost | 1u << lowAtten | 1u << highBoost | 1u << bandwidth | 1u << highAtten | 1u << boostC | 1u << attenC
                     | 1u << highC | 1u << highL | 1u << cutC | 1u << lowTrim | 1u << highTrim;
        b.numDegree = b.denDegree = 5;
        sum (numerator, g, n, d, b.num);
        sum (denominator, g, n, d, b.den);
    }

    /** The pot's wiper into a series L-C leg to ground: H = (R1 (R2 y + z) + R2 z) / ((Rs + R1) (R2 y + z) + R2 z), the leg z / y. */
    static void dipSection (Block& b, const double* c) noexcept
    {
        const auto t = trim (c[dipTrim]);
        const auto cd = part (dipFarads, c[dipC]) * t * omegaRef, ld = part (dipHenries, c[dipL]) * t * omegaRef;
        const auto r2 = dipPot * c[dip] + wiperEnd, r1 = dipPot * (1.0 - c[dip]) + wiperEnd;
        const std::array<double, 3> z { 1.0, cd * dipLeg, ld * cd }, joined { 1.0, cd * (dipLeg + r2), ld * cd };

        b.controls = 1u << dip | 1u << dipL | 1u << dipC | 1u << dipTrim;
        b.numDegree = b.denDegree = 2;
        for (std::size_t i = 0; i < 3; ++i)
        {
            b.num[i] = r1 * joined[i] + r2 * z[i];
            b.den[i] = (source + dipSeries + r1) * joined[i] + r2 * z[i];
        }
    }

    static const double makeUp;
};

inline const double PassiveTopology::makeUp = 1.0 / PassiveTopology::flatLoss();

} // namespace viridian::dsp::passive
