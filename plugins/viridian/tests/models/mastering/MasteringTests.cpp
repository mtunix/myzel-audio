// The Mastering network: published ranges, exact symmetry, and what its shelves do.

#include "dsp/models/mastering/MasteringTopology.h"
#include "support/TopologyResponse.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>

using namespace viridian::dsp;
using namespace viridian::dsp::mastering;

namespace
{
    using T = MasteringTopology;
    using Controls = std::array<double, T::numControls>;

    struct Band
    {
        const char* name;
        int freq, bellKey;      // bellKey -1: always a bell
        LogRange hz;
    };

    constexpr Band bands[] { { "low", T::lowFreq, T::lowBell, lowHz }, { "low-mid", T::lowMidFreq, -1, lowMidHz },
                             { "high-mid", T::highMidFreq, -1, highMidHz }, { "high", T::highFreq, T::highBell, highHz } };

    Controls flat()
    {
        Controls c {};
        c[T::lpfFreq] = 1.0;
        for (const auto& b : bands)
            c[(size_t) b.freq] = c[(size_t) b.freq + 1] = c[(size_t) b.freq + 2] = 0.5;
        return c;
    }

    Controls with (const Band& b, double freq, double gain, double q, bool bell)
    {
        auto c = flat();
        c[(size_t) b.freq] = freq;
        c[(size_t) b.freq + 1] = gain;
        c[(size_t) b.freq + 2] = q;
        if (b.bellKey >= 0)
            c[(size_t) b.bellKey] = bell ? 1.0 : 0.0;
        return c;
    }

    double db (const Controls& c, double hz) { return viridian::test::topologyDb<T> (c, hz); }
}

TEST_CASE ("Mastering: flat is exactly flat, and cut undoes boost", "[mastering][network]")
{
    for (const auto& b : bands)
        for (const bool bell : { true, false })
            for (double freq = 0.0; freq <= 1.0; freq += 0.25)
                for (double q = 0.0; q <= 1.0; q += 0.5)
                    for (double hz = 10.0; hz < 30000.0; hz *= 2.3)
                    {
                        INFO (b.name << (bell ? " bell" : " shelf") << " freq " << freq << " q " << q << " at " << hz << " Hz");
                        CHECK (std::abs (db (with (b, freq, 0.5, q, bell), hz)) < 1.0e-9);
                        CHECK (std::abs (db (with (b, freq, 0.85, q, bell), hz) + db (with (b, freq, 0.15, q, bell), hz)) < 1.0e-9);
                    }
}

TEST_CASE ("Mastering: the bells have the panel's frequency, gain and Q", "[mastering][network]")
{
    for (const auto& b : bands)
        for (const double q : { 0.4, 1.0, 4.0 })
        {
            INFO (b.name << " Q " << q);
            const auto c = with (b, 0.5, 1.0, bandQ.position (q), true);
            const auto centre = b.hz.at (0.5);
            CHECK (std::abs (db (c, centre) - 15.0) < 1.0e-9);

            // Q is the centre over the bandwidth between the half-gain points: half the gain there.
            const auto half = 0.5 / q, up = centre * (half + std::sqrt (half * half + 1.0));
            CHECK (std::abs (db (c, up) - 7.5) < 1.0e-9);
            CHECK (std::abs (db (c, centre * centre / up) - 7.5) < 1.0e-9);
        }
}

TEST_CASE ("Mastering: a shelf reaches its gain, half of it at its frequency, and bumps only at a high Q", "[mastering][network]")
{
    for (const auto* b : { &bands[0], &bands[3] })
        for (const double q : { 0.4, 1.0, 1.2649110640673518, 4.0 })
        {
            INFO (b->name << " Q " << q);
            const auto c = with (*b, 0.5, 0.9, bandQ.position (q), false);
            const auto gain = 12.0, centre = b->hz.at (0.5);
            const bool low = b == &bands[0];
            CHECK (std::abs (db (c, low ? centre / 1.0e4 : centre * 1.0e4) - gain) < 0.01);
            CHECK (std::abs (db (c, low ? centre * 1.0e4 : centre / 1.0e4)) < 0.01);
            CHECK (std::abs (db (c, centre) - gain / 2.0) < 1.0e-9);

            double top = 0.0;
            for (double hz = centre / 200.0; hz < centre * 200.0; hz *= 1.02)
                top = std::max (top, db (c, hz));
            if (q < 1.3)
                CHECK (top < gain + 1.0e-6);
            else
                CHECK (top > gain + 1.0);
        }
}

TEST_CASE ("Mastering: the filters are 12 dB/oct Butterworth", "[mastering][network]")
{
    auto c = flat();
    c[T::hpfIn] = c[T::lpfIn] = 1.0;
    c[T::hpfFreq] = hpfHz.position (100.0);
    c[T::lpfFreq] = lpfHz.position (10000.0);
    CHECK (std::abs (db (c, 100.0) + 3.0103) < 0.01);
    CHECK (std::abs (db (c, 10000.0) + 3.0103) < 0.01);
    CHECK (std::abs (db (c, 5.0) - db (c, 2.5) - 12.04) < 0.05);
}
