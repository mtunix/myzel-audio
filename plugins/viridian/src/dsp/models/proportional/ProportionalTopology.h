#pragma once

#include "dsp/common/NetworkTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace viridian::dsp::proportional
{

// The frequency switches' positions in Hz (NOTES.md, "Step tables").
inline constexpr std::array<double, 7> lowHz { 30.0, 40.0, 50.0, 100.0, 200.0, 300.0, 400.0 };
inline constexpr std::array<double, 7> lowMidHz { 75.0, 150.0, 180.0, 240.0, 500.0, 700.0, 1000.0 };
inline constexpr std::array<double, 7> highMidHz { 800.0, 1500.0, 3000.0, 5000.0, 8000.0, 10000.0, 12500.0 };
inline constexpr std::array<double, 7> highHz { 2500.0, 5000.0, 7000.0, 10000.0, 12500.0, 15000.0, 20000.0 };

/** The gain switch's positions as voltage ratios: 0, +-2, 4, 6, 9, 12 dB. */
inline constexpr std::array<double, 11> gainRatios { 0.25118864315095801, 0.35481338923357547, 0.50118723362727224, 0.63095734448019325,
                                                     0.79432823472428150, 1.0,                 1.25892541179416730, 1.58489319246111360,
                                                     1.99526231496887950, 2.81838293126445520, 3.98107170553497230 };

constexpr NetworkControl trimPot (const char* name) { return { name, NetworkControl::Kind::pot, 0, 0.5 }; }

template <std::size_t N>
constexpr NetworkControl rotarySwitch (const char* name, const std::array<double, N>& values, double start)
{
    return { name, NetworkControl::Kind::stepped, (int) N, start, values.data() };
}

/**
    Our own circuit (NOTES.md, "Circuit"): four op-amp sections in series and the band-pass filter,
    as the polynomials of netlist/band.cir. One leg per band, a series L and C of reactance R at the
    switch's frequency behind the gain ladder's resistor rt, hangs on the feedback node (boost,
    H = 1 + R / (Z + rt)) or on the input node (cut, exactly 1 / H): the lower the resistor, the
    higher the boost and the Q. The shelf keys short the coil (high) or the capacitor (low).
*/
struct ProportionalTopology
{
    enum ControlIndex
    {
        filtersIn,
        lowPeak,
        highPeak,
        lowFreq,        // each band: freq, gain, freq trim, gain trim
        lowMidFreq = lowFreq + 4,
        highMidFreq = lowMidFreq + 4,
        highFreq = highMidFreq + 4,
        numControls = highFreq + 4
    };

    /** The trims' travel: what Tolerance moves the parts by at its ends. */
    static constexpr double trimRange = 0.25;

    static constexpr std::array<NetworkControl, numControls> controls { {
        { "filters_in", NetworkControl::Kind::selector, 2, 0.0 },
        { "low_peak", NetworkControl::Kind::selector, 2, 0.0 },
        { "high_peak", NetworkControl::Kind::selector, 2, 0.0 },
        rotarySwitch ("low_freq", lowHz, 3.0), rotarySwitch ("low_gain", gainRatios, 5.0), trimPot ("low_ftrim"), trimPot ("low_gtrim"),
        rotarySwitch ("lm_freq", lowMidHz, 3.0), rotarySwitch ("lm_gain", gainRatios, 5.0), trimPot ("lm_ftrim"), trimPot ("lm_gtrim"),
        rotarySwitch ("hm_freq", highMidHz, 3.0), rotarySwitch ("hm_gain", gainRatios, 5.0), trimPot ("hm_ftrim"), trimPot ("hm_gtrim"),
        rotarySwitch ("high_freq", highHz, 3.0), rotarySwitch ("high_gain", gainRatios, 5.0), trimPot ("high_ftrim"), trimPot ("high_gtrim"),
    } };

    static constexpr int maxBlocks = 6, maxDegree = 2, maxSections = 6;
    static constexpr double omegaRef = 2.0 * std::numbers::pi * 1000.0;     // the polynomials are in s / omegaRef

    /** A peak's leg: its reactance at the switch's frequency over R, the Q at every step (NOTES.md, "Circuit"). */
    static constexpr double peakReactance = 1.0;

    /** A shelf's: the ladder's second deck picks the part that puts half the step's gain at the switch's frequency. */
    static double shelfReactance (double gain) noexcept { return std::sqrt (gain) / (gain - 1.0); }

    /** The band-pass filter's corners, 12 dB/oct Butterworth. */
    static constexpr double highPassHz = 50.0, lowPassHz = 15000.0;

    using Polynomials = NetworkPolynomials<maxBlocks, maxDegree>;
    using Block = Polynomials::Block;

    static void evaluate (const double* c, Polynomials& out) noexcept
    {
        out.numBlocks = 0;
        out.gain = 1.0;
        auto next = [&out] (std::uint32_t mask) -> Block&
        {
            auto& b = out.blocks[(std::size_t) out.numBlocks++];
            b = {};
            b.controls = mask;
            return b;
        };
        auto mask = [] (int first, int selector) { return (0xFu << first) | (selector >= 0 ? 1u << selector : 0u); };

        if (c[filtersIn] > 0.5)
        {
            auto& b = next (1u << filtersIn);
            const auto w = omega (highPassHz);
            b.numDegree = b.denDegree = 2;
            b.num = { 0.0, 0.0, 1.0 };
            b.den = { w * w, std::numbers::sqrt2 * w, 1.0 };
        }
        band (next (mask (lowFreq, lowPeak)), c[lowPeak] > 0.5 ? Shape::peak : Shape::lowShelf, lowHz, c + lowFreq);
        band (next (mask (lowMidFreq, -1)), Shape::peak, lowMidHz, c + lowMidFreq);
        band (next (mask (highMidFreq, -1)), Shape::peak, highMidHz, c + highMidFreq);
        band (next (mask (highFreq, highPeak)), c[highPeak] > 0.5 ? Shape::peak : Shape::highShelf, highHz, c + highFreq);
        if (c[filtersIn] > 0.5)
        {
            auto& b = next (1u << filtersIn);
            const auto w = omega (lowPassHz);
            b.numDegree = b.denDegree = 2;
            b.num = { w * w, 0.0, 0.0 };
            b.den = { w * w, std::numbers::sqrt2 * w, 1.0 };
        }
    }

private:
    enum class Shape
    {
        peak,
        lowShelf,
        highShelf
    };

    static double omega (double hz) noexcept { return hz * 2.0 * std::numbers::pi / omegaRef; }

    /** Between the 2 dB steps the leg keeps their resistor and its share fades out: a detent change only passes here. */
    static constexpr double leastExcess = gainRatios[6] - 1.0;

    static void band (Block& b, Shape shape, const std::array<double, 7>& hz, const double* c) noexcept
    {
        const auto w = omega ((hz.front() + c[0] * (hz.back() - hz.front())) * (1.0 + trimRange * (2.0 * c[2] - 1.0)));
        const auto ratio = gainRatios.front() + c[1] * (gainRatios.back() - gainRatios.front());
        const bool boost = ratio >= 1.0;
        const auto gain = boost ? ratio : 1.0 / ratio;
        const auto excess = (gain - 1.0) * (1.0 + trimRange * (2.0 * c[3] - 1.0));

        // R / (Z + rt) with rt = R / k, times k and the leg's own polynomials.
        const auto k = std::max (excess, leastExcess);
        const auto x = k * (shape == Shape::peak ? peakReactance : shelfReactance (std::max (gain, 1.0 + leastExcess)));
        std::array<double, 3> open {}, loaded {};
        if (shape == Shape::peak)
        {
            open = { x * w * w, w, x };
            loaded = { x * w * w, (1.0 + excess) * w, x };
            b.numDegree = b.denDegree = 2;
        }
        else if (shape == Shape::lowShelf)
        {
            open = { w, x, 0.0 };
            loaded = { (1.0 + excess) * w, x, 0.0 };
            b.numDegree = b.denDegree = 1;
        }
        else
        {
            open = { x * w, 1.0, 0.0 };
            loaded = { x * w, 1.0 + excess, 0.0 };
            b.numDegree = b.denDegree = 1;
        }
        b.num = boost ? loaded : open;
        b.den = boost ? open : loaded;
    }
};

} // namespace viridian::dsp::proportional
