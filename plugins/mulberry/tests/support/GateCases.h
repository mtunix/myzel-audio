#pragma once

#include "support/GateRows.h"

#include "common/testing/GateChecks.h"

#include <catch2/catch_test_macros.hpp>

namespace mulberry::gates
{

/** Aliasing on the machine's own circuit; Reel's at Drive 5 misses, held while it is open (Deviations 31). */
inline void checkAliasRows (Machine m)
{
    const auto rows = aliasRows (m, gateOptions (m), true);
    if (m == Machine::reel)
        myzel::testing::gates::checkRows (rows, { "Aliasing at Drive 5 | Desk (own)" });
    else
        myzel::testing::gates::checkRows (rows);
}

} // namespace mulberry::gates

/**
    The quality gates every machine passes (PLAN.md), as Catch2 test cases over the rows of
    GateRows.h with the machine's settings (gateOptions()). A machine's test file instantiates them:

        MULBERRY_MACHINE_GATES (Machine::reel, "Reel", "[reel]")

    Drive's loudness on every circuit, aliasing on the machine's own, the square stress for 20 s in
    each mode (MulberryMeasure: 60 s).
*/
#define MULBERRY_MACHINE_GATES(machineValue, name, tag)                                                                                                          \
    TEST_CASE (name ": echo time follows Time at every rate", tag)                                                                                               \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::timeRows (machineValue, mulberry::gates::gateOptions (machineValue)));                              \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": per-repeat loss matches the predicted loop loss", tag)                                                                                    \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::lossRows (machineValue, mulberry::gates::gateOptions (machineValue)));                              \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": Drive keeps the echo's loudness for pink noise and a hit, on every circuit", tag)                                                         \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::driveLoudnessRows (machineValue, mulberry::gates::gateOptions (machineValue), false));              \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": Drive 0 to 10 in a jump and Circuit changed mid-echo do not click", tag)                                                                  \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::driveClickRows (machineValue, mulberry::gates::gateOptions (machineValue)));                        \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": the loop does not depend on Drive", tag)                                                                                                  \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::loopDriveRows (machineValue, mulberry::gates::gateOptions (machineValue)));                         \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": Wobble 0 is steady, nominal Wobble hits its flutter target", tag)                                                                         \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::flutterRows (machineValue, mulberry::gates::gateOptions (machineValue)));                           \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": a Time jump changes time the machine's way, without a click", tag)                                                                        \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::glideRows (machineValue, mulberry::gates::gateOptions (machineValue)));                             \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": 7 kHz at Drive 0 and 5 aliases below the gate", tag)                                                                                      \
    {                                                                                                                                                            \
        mulberry::gates::checkAliasRows (machineValue);                                                                                                         \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": 120 % at Drive 10 with a 0 dBFS square stays bounded", tag)                                                                              \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::stressRows (machineValue, mulberry::gates::gateOptions (machineValue), 20.0));                     \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": above 100 % it runs away to a steady level, and comes back", tag)                                                                         \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::runawayRows (machineValue, mulberry::gates::gateOptions (machineValue)));                           \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": up to 100 % every trail decays, in every mode", tag)                                                                                      \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::trailRows (machineValue, mulberry::gates::gateOptions (machineValue)));                             \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": Hold keeps the loop for a minute without loss or pitch drift", tag)                                                                       \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::holdRows (machineValue, mulberry::gates::gateOptions (machineValue)));                              \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": silence in gives exact silence out at Noise 0", tag)                                                                                      \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::silenceRows (machineValue, mulberry::gates::gateOptions (machineValue)));                           \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": per-repeat loss is the same from 44.1 to 192 kHz", tag)                                                                                   \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::rateRows (machineValue, mulberry::gates::gateOptions (machineValue)));                              \
    }                                                                                                                                                            \
                                                                                                                                                                 \
    TEST_CASE (name ": CPU within budget", tag "[.perf]")                                                                                                       \
    {                                                                                                                                                            \
        myzel::testing::gates::checkRows (mulberry::gates::cpuRows (machineValue, mulberry::gates::gateOptions (machineValue)));                               \
    }
