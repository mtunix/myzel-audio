// The Proportional's network against its netlist's closed form and the manufacturer's description.

#include "dsp/models/proportional/ProportionalTopology.h"
#include "support/TopologyResponse.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

using namespace viridian::dsp;
using namespace viridian::dsp::proportional;

namespace
{
    using T = ProportionalTopology;
    using Controls = std::array<double, T::numControls>;

    struct Band
    {
        const char* name;
        int control, peakKey;      // peakKey -1: always a peak
        const std::array<double, 7>* hz;
    };

    constexpr Band bands[] { { "low", T::lowFreq, T::lowPeak, &lowHz }, { "low-mid", T::lowMidFreq, -1, &lowMidHz },
                             { "high-mid", T::highMidFreq, -1, &highMidHz }, { "high", T::highFreq, T::highPeak, &highHz } };
    constexpr double stepDb[] { -12.0, -9.0, -6.0, -4.0, -2.0, 0.0, 2.0, 4.0, 6.0, 9.0, 12.0 };

    template <size_t N>
    double coordinate (const std::array<double, N>& values, int position)
    {
        return (values[(size_t) position] - values.front()) / (values.back() - values.front());
    }

    Controls flat()
    {
        Controls c {};
        for (const auto& b : bands)
        {
            c[(size_t) b.control + 1] = coordinate (gainRatios, 5);
            c[(size_t) b.control + 2] = c[(size_t) b.control + 3] = 0.5;
        }
        return c;
    }

    Controls with (const Band& b, int freq, int gain, bool peak)
    {
        auto c = flat();
        c[(size_t) b.control] = coordinate (*b.hz, freq);
        c[(size_t) b.control + 1] = coordinate (gainRatios, gain);
        if (b.peakKey >= 0)
            c[(size_t) b.peakKey] = peak ? 1.0 : 0.0;
        return c;
    }

    double db (const Controls& c, double hz) { return viridian::test::topologyDb<T> (c, hz); }

    /** netlist/band.cir solved by hand: the leg Z + rt against R on the feedback node, inverted for a cut. */
    double netlistDb (int shape, double f0, double gainDb, double hz)
    {
        const auto k = std::pow (10.0, std::abs (gainDb) / 20.0) - 1.0;
        const std::complex<double> s { 0.0, hz / f0 * (shape == 0 ? 1.0 : std::sqrt (1.0 + k) / k) };
        std::complex<double> z = 1.0 / k;
        if (shape != 2)
            z += s;
        if (shape != 1)
            z += shape == 0 ? 1.0 / s : (1.0 + k) / (k * k) / s;
        // The netlist's shape 1 shorts the capacitor (low shelf), 2 the coil (high shelf).
        const auto h = 20.0 * std::log10 (std::abs (1.0 + 1.0 / z));
        return gainDb >= 0.0 ? h : -h;
    }
}

TEST_CASE ("Proportional: every band equals its circuit at every switch position", "[proportional][network]")
{
    double worst = 0.0;
    for (const auto& b : bands)
        for (const bool peak : { true, false })
        {
            if (b.peakKey < 0 && ! peak)
                continue;
            const auto shape = peak ? 0 : b.control == T::lowFreq ? 1 : 2;
            for (int f = 0; f < 7; ++f)
                for (int g = 0; g < 11; ++g)
                {
                    if (g == 5)
                        continue;
                    const auto c = with (b, f, g, peak);
                    for (double hz = 20.0; hz < 20000.0; hz *= 1.37)
                        worst = std::max (worst, std::abs (db (c, hz) - netlistDb (shape, (*b.hz)[(size_t) f], stepDb[g], hz)));
                }
        }
    INFO ("worst " << worst << " dB");
    CHECK (worst < 1.0e-6);
}

TEST_CASE ("Proportional: the steps are the panel's, cut undoes boost, flat is flat", "[proportional][network]")
{
    for (const auto& b : bands)
        for (int f = 0; f < 7; ++f)
        {
            INFO (b.name << ' ' << (*b.hz)[(size_t) f] << " Hz");
            for (int g = 0; g < 11; ++g)
            {
                const auto peak = with (b, f, g, true);
                CHECK (std::abs (db (peak, (*b.hz)[(size_t) f]) - stepDb[g]) < 1.0e-6);
                for (double hz = 20.0; hz < 20000.0; hz *= 2.1)
                {
                    CHECK (std::abs (db (peak, hz) + db (with (b, f, 10 - g, true), hz)) < 1.0e-6);
                    if (g == 5)
                        CHECK (std::abs (db (peak, hz)) < 1.0e-9);
                }
                if (b.peakKey >= 0)
                    CHECK (std::abs (db (with (b, f, g, false), b.control == T::lowFreq ? 0.01 : 5.0e6) - stepDb[g]) < 0.01);
            }
        }
}

TEST_CASE ("Proportional: a shelf stands at half its gain on the legend and grows everywhere with the step", "[proportional][network]")
{
    for (const auto& b : bands)
        for (int f = 0; b.peakKey >= 0 && f < 7; ++f)
            for (int g = 0; g < 11; ++g)
            {
                INFO (b.name << ' ' << (*b.hz)[(size_t) f] << " Hz, " << stepDb[g] << " dB");
                CHECK (std::abs (db (with (b, f, g, false), (*b.hz)[(size_t) f]) - stepDb[g] / 2.0) < 1.0e-6);
                for (double hz = 20.0; g > 0 && hz < 20000.0; hz *= 1.9)
                    CHECK (db (with (b, f, g, false), hz) > db (with (b, f, g - 1, false), hz));
            }
}

TEST_CASE ("Proportional: a band narrows as its gain rises", "[proportional][network]")
{
    const auto& b = bands[1];
    double last = 100.0;
    for (int g = 6; g < 11; ++g)
    {
        const auto c = with (b, 6, g, true);
        double low = 0.0, high = 0.0;
        for (double hz = 5.0; hz < 200000.0; hz *= 1.002)
            if (db (c, hz) >= stepDb[g] / 2.0)
            {
                low = low > 0.0 ? low : hz;
                high = hz;
            }
        const auto octaves = std::log2 (high / low);
        INFO (stepDb[g] << " dB: " << octaves << " octaves");
        CHECK (octaves < last);
        last = octaves;
    }
}

TEST_CASE ("Proportional: the band-pass switches in at 50 Hz and 15 kHz", "[proportional][network]")
{
    auto c = flat();
    c[T::filtersIn] = 1.0;
    CHECK (std::abs (db (c, 50.0) + 3.0103) < 0.01);
    CHECK (std::abs (db (c, 15000.0) + 3.0103) < 0.01);
    CHECK (std::abs (db (c, 1000.0)) < 0.01);
    CHECK (std::abs (db (c, 5.0) - db (c, 2.5) - 12.04) < 0.05);
}
