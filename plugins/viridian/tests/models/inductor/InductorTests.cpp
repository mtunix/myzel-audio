// The Inductor's presence band and filters against ngspice, its published behaviour, and its coils at low level.

#include "dsp/common/SaturatingCoil.h"
#include "dsp/models/inductor/InductorModel.h"
#include "dsp/models/inductor/InductorTopology.h"
#include "dsp/models/inductor/generated/InductorShelves.h"
#include "models/inductor/NgspiceReference.h"
#include "models/inductor/generated/InductorShelvesVectors.h"
#include "support/TopologyResponse.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

using namespace viridian::dsp;
using namespace viridian::dsp::inductor;

namespace
{
    template <typename Topology>
    double decibels (const std::array<double, Topology::numControls>& controls, double hz)
    {
        return viridian::test::topologyDb<Topology> (controls, hz);
    }

    double pointHz (size_t i) { return 20.0 * std::pow (10.0, (double) i / 10.0); }

    double presence (int position, bool hiQ, double gain, double hz)
    {
        return decibels<PresenceTopology> ({ (double) position, hiQ ? 1.0 : 0.0, gain, 0.5 }, hz);
    }

    struct Peak
    {
        double hz, db, octaves;     // octaves between the half-gain (dB) points
    };

    Peak findPeak (int position, bool hiQ, double gain)
    {
        Peak p { 0.0, 0.0, 0.0 };
        double low = 0.0, high = 0.0;
        const auto at = [&] (int i) { return 20.0 * std::pow (2.0, i / 200.0); };
        for (int i = 0; i < 2400; ++i)
            if (const auto db = presence (position, hiQ, gain, at (i)); std::abs (db) > std::abs (p.db))
                p = { at (i), db, 0.0 };
        for (int i = 0; i < 2400; ++i)
            if (std::abs (presence (position, hiQ, gain, at (i))) >= std::abs (p.db) / 2.0)
            {
                low = low > 0.0 ? low : at (i);
                high = at (i);
            }
        p.octaves = std::log2 (high / low);
        return p;
    }
}

TEST_CASE ("Inductor: the networks written out equal their netlists in ngspice", "[inductor][network]")
{
    double worst = 0.0;
    for (const auto& c : viridian::test::inductor::presenceCases)
        for (size_t i = 0; i < c.db.size(); ++i)
            worst = std::max (worst, std::abs (presence (c.position, c.hiQ != 0, c.gain, pointHz (i)) - c.db[i]));
    INFO ("presence " << worst << " dB");
    CHECK (worst < 1.0e-3);

    worst = 0.0;
    for (const auto& c : viridian::test::inductor::highPassCases)
    {
        // The model's high-pass has 0 dB in the pass band; the netlist keeps the source's divider.
        const auto divider = 20.0 * std::log10 (highPassLoad / (highPassLoad + highPassSource));
        for (size_t i = 0; i < c.db.size(); ++i)
            worst = std::max (worst, std::abs (decibels<HighPassTopology> ({ (double) c.position }, pointHz (i)) + divider - c.db[i]));
    }
    INFO ("high-pass " << worst << " dB");
    CHECK (worst < 1.0e-3);

    worst = 0.0;
    for (const auto& c : viridian::test::inductor::lowPassCases)
        for (size_t i = 0; i < c.db.size(); ++i)
            worst = std::max (worst, std::abs (decibels<LowPassTopology> ({ (double) c.position }, pointHz (i)) - c.db[i]));
    INFO ("low-pass " << worst << " dB");
    CHECK (worst < 1.0e-3);
}

TEST_CASE ("Inductor: the generated shelves reproduce their netlist's exact H(s)", "[inductor][network]")
{
    using Shelves = generated::InductorShelves;
    double worst = 0.0;
    for (const auto& point : generated::InductorShelvesVectors::points)
    {
        const std::complex<double> exact { point.re, point.im };
        worst = std::max (worst, std::abs (viridian::test::topologyResponse<Shelves> (point.controls, point.frequency) - exact) / std::abs (exact));
    }
    INFO ("worst " << worst);
    CHECK (worst < 1.0e-9);
}

TEST_CASE ("Inductor: a coil driven far into saturation stays bounded and falls silent", "[inductor][coil]")
{
    // The shelves ahead of the leg can hand it well over 100 V.
    const auto rate = GENERATE (16000.0, 88200.0, 96000.0, 384000.0);
    for (int position = 0; position < 6; ++position)
        for (const auto wiper : { 0.0, 0.5, 0.8, 1.0 })
            for (const auto volts : { 20.0, 170.0, 1000.0 })
                for (double hz = 100.0; hz < std::min (0.45 * rate, 20000.0); hz *= 1.2)
                {
                    const auto t = presenceTank (position, false);
                    SeriesCoilLeg leg;
                    leg.prepare (rate, { t.henries, t.ohms, InductorModel::coilSaturation (t.henries) }, t.farads, transferOhms);
                    leg.setPot (legResistance (wiper, t.ohms), legShare (wiper));
                    const auto n = (int) (0.03 * rate);
                    auto peak = 0.0, tail = 0.0;
                    for (int i = 0; i < 3 * n; ++i)
                    {
                        const auto y = std::abs (leg.process (i < n ? volts * std::sin (2.0 * std::numbers::pi * hz * i / rate) : 0.0));
                        peak = std::max (peak, y);
                        if (i >= 3 * n - n / 10)
                            tail = std::max (tail, y);
                    }
                    INFO ("tank " << position << ", wiper " << wiper << ", " << volts << " V at " << hz << " Hz: " << peak << " V, then " << tail);
                    // The band's full boost is 8 times the input; its transient overshoots that.
                    CHECK (peak < 20.0 * volts);
                    CHECK (tail < 1.0e-3 * volts);
                }
}

TEST_CASE ("Inductor: the presence band is flat at the centre, mirrored, and narrows with Hi-Q", "[inductor][network]")
{
    double upper = 0.0, lower = 0.0;     // Q (1 / octaves) of the upper two positions at least, of the lower four at most
    for (int position = 0; position < 6; ++position)
    {
        INFO ("position " << position);
        for (double hz = 20.0; hz < 20000.0; hz *= 1.5)
        {
            CHECK (std::abs (presence (position, false, 0.5, hz)) < 1.0e-9);
            CHECK (std::abs (presence (position, true, 0.9, hz) + presence (position, true, 0.1, hz)) < 1.0e-6);
        }
        const auto wide = findPeak (position, false, 1.0), narrow = findPeak (position, true, 1.0), gentle = findPeak (position, false, 0.7);
        CHECK (wide.db > 16.0);
        CHECK (wide.db < 20.0);
        CHECK (std::abs (std::log2 (wide.hz / narrow.hz)) < 0.05);
        CHECK (narrow.octaves < 0.75 * wide.octaves);
        CHECK (wide.octaves < gentle.octaves);

        const auto q = 1.0 / wide.octaves;
        if (position < 4)
            lower = std::max (lower, q);
        else
            upper = position == 4 ? q : std::min (upper, q);
    }
    // Published: "at higher center frequencies, the Q goes up". One coil tap serves the top three.
    CHECK (upper > 1.2 * lower);
}

TEST_CASE ("Inductor: the high-pass is third order with a square knee", "[inductor][network]")
{
    constexpr double legends[] { 50.0, 80.0, 160.0, 300.0 };
    for (int position = 0; position < 4; ++position)
    {
        INFO (legends[position] << " Hz");
        const auto at = [position] (double hz) { return decibels<HighPassTopology> ({ (double) position }, hz); };
        const auto legend = legends[position];
        CHECK (std::abs (at (20000.0)) < 0.01);
        // 18 dB/oct less what the winding's resistance takes: below r / L the coil is a resistor.
        CHECK (at (legend / 2.0) - at (legend / 4.0) > 15.0);
        CHECK (at (legend / 2.0) - at (legend / 4.0) < 18.1);

        double bump = 0.0, corner = 0.0;
        for (double hz = 10.0; hz < 5000.0; hz *= 1.005)
        {
            bump = std::max (bump, at (hz));
            corner = at (hz) < -3.0 ? hz : corner;
        }
        CHECK (bump < 2.1);
        CHECK (std::abs (std::log2 (corner / legend)) < 0.4);
    }
}

TEST_CASE ("Inductor: at -40 dBFS the coils leave the linear network alone, at level they bend it", "[inductor][coil]")
{
    // 0 dBFS peaks at +18 dBu.
    const auto fullScale = 0.7745966692414834 * std::sqrt (2.0) * std::pow (10.0, 18.0 / 20.0);
    constexpr double rate = 48000.0;

    // What the coil does to the tone's level (dB): its section runs on the tone plus what process() returns.
    const auto change = [] (auto& leg, double volts, double hz)
    {
        std::complex<double> sum;
        double weight = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            const auto phase = 2.0 * std::numbers::pi * hz * i / rate;
            const auto y = leg.process (volts * std::sin (phase));
            if (i >= 24000)
            {
                const auto w = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * (i - 24000) / 24000.0);
                sum += w * y * std::polar (1.0, -phase);
                weight += w;
            }
        }
        const auto added = std::complex<double> (0.0, 2.0) * sum / (weight * volts);
        return std::abs (20.0 * std::log10 (std::abs (1.0 + added)));
    };
    const auto coilOf = [] (const Tank& t)
    {
        CoilParams p;
        p.inductance = t.henries;
        p.resistance = t.ohms;
        p.saturationFlux = InductorModel::coilSaturation (t.henries);
        return p;
    };
    constexpr double octaves[] { -1.5, -1.0, -0.5, 0.0, 0.5, 1.0 };

    for (int position = 0; position < 6; ++position)
        for (const bool hiQ : { false, true })
        {
            const auto t = presenceTank (position, hiQ);
            const auto hz = 1.0 / (2.0 * std::numbers::pi * std::sqrt (t.henries * t.farads));
            SeriesCoilLeg leg;
            leg.prepare (rate, coilOf (t), t.farads, transferOhms);
            leg.setPot (legResistance (1.0, t.ohms), legShare (1.0));
            double quiet = 0.0, loud = 0.0;
            for (const auto o : octaves)
            {
                leg.reset();
                quiet = std::max (quiet, change (leg, 0.01 * fullScale, hz * std::exp2 (o)));
                leg.reset();
                loud = std::max (loud, change (leg, fullScale, hz * std::exp2 (o)));
            }
            INFO ("presence " << position << (hiQ ? " Hi-Q" : "") << ": " << quiet << " dB quiet, " << loud << " dB loud");
            CHECK (quiet < 0.01);
            CHECK (loud > 5.0 * quiet);
        }

    for (size_t position = 0; position < highPassTanks.size(); ++position)
    {
        const auto& t = highPassTanks[position];
        ShuntCoil shunt;
        shunt.prepare (rate, coilOf (t), t.farads, highPassSource, highPassLoad);
        const auto hz = 1.0 / (2.0 * std::numbers::pi * std::sqrt (2.0 * t.henries * t.farads));
        double quiet = 0.0, loud = 0.0;
        for (const auto o : octaves)
        {
            shunt.reset();
            quiet = std::max (quiet, change (shunt, 0.01 * fullScale, hz * std::exp2 (o)));
            shunt.reset();
            loud = std::max (loud, change (shunt, fullScale, hz * std::exp2 (o)));
        }
        INFO ("high-pass " << position << ": " << quiet << " dB quiet, " << loud << " dB loud");
        CHECK (quiet < 0.01);
        CHECK (loud > 5.0 * quiet);
    }
}
