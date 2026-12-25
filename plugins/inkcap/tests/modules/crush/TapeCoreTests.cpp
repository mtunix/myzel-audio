/*
    The shared tape core (common/dsp/TapeCore.h) against input that is not finite (issue #85): the table is never read
    outside its range, and the core keeps its state. What it does with finite input is the goldens' (Crush's here,
    Loop's and Reel's in Mulberry).
*/

#include "common/dsp/FloatCompare.h"
#include "common/dsp/TapeCore.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <initializer_list>
#include <limits>

using myzel::dsp::isExactly;
using myzel::dsp::LangevinTable;
using myzel::dsp::TapeCore;

namespace
{
    constexpr auto notANumber = std::numeric_limits<double>::quiet_NaN();
    constexpr auto infinity = std::numeric_limits<double>::infinity();
    constexpr auto largest = std::numeric_limits<double>::max();
}

TEST_CASE ("TapeCore: the Langevin table is read inside its range only", "[crush][tapecore]")
{
    const auto& table = LangevinTable::instance();
    double L = 0.0, dL = 0.0;

    // Read at run time: the compiler folds a constant NaN and never reaches the table.
    volatile double source = notANumber;
    table.evaluate (source, L, dL);
    CHECK (std::isnan (L));
    table.evaluate (-source, L, dL);
    CHECK (std::isnan (L));

    for (const auto q : { LangevinTable::range, 1.0e9, largest, infinity })
        for (const auto sign : { 1.0, -1.0 })
        {
            table.evaluate (sign * q, L, dL);
            CHECK (isExactly (L, sign * (1.0 - 1.0 / q)));
            CHECK (dL >= 0.0);
        }

    // The last interval, up to the range's edge.
    table.evaluate (std::nextafter (LangevinTable::range, 0.0), L, dL);
    CHECK (std::abs (L - (1.0 - 1.0 / LangevinTable::range)) < 1.0e-9);
}

TEST_CASE ("TapeCore: a field that is not finite leaves the magnetisation as it was", "[crush][tapecore]")
{
    for (const auto bad : { notANumber, infinity, -infinity })
    {
        TapeCore core, untouched;
        const auto field = [] (int i) { return 6.0 * std::sin (0.01 * i); };
        for (int i = 0; i < 1000; ++i)
        {
            core.process (field (i));
            untouched.process (field (i));
        }

        const auto held = core.process (field (999));
        CHECK (isExactly (core.process (bad), held));
        CHECK (isExactly (core.process (bad), held));

        auto same = true;
        for (int i = 1000; i < 3000; ++i)
            same = same && isExactly (core.process (field (i)), untouched.process (field (i)));
        CHECK (same);
    }

    // The largest finite fields saturate it and no more.
    TapeCore core;
    for (const auto h : { largest, -largest, 1.0e17, -3.0, largest, 0.0 })
        CHECK (std::abs (core.process (h)) <= 1.0);
}
