/*
    The performance budget (PLAN.md): at 48 kHz, stereo, one core. Hidden ([.perf]), since CI
    machines vary: InkcapMeasure cpu's rows, and the cost per module reported.
*/

#include "support/GateRows.h"

#include "common/testing/GateChecks.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace inkcap;
using namespace inkcap::dsp;
using namespace inkcap::gates;

TEST_CASE ("Chain: CPU at 48 kHz stereo against the budget", "[.perf]")
{
    myzel::testing::gates::checkRows (cpuRows ({}));
}

TEST_CASE ("Chain: CPU per module at full Damage, its heaviest type", "[.perf]")
{
    // Each module alone at its costliest setting (heaviest()), then all of them.
    double sum = 0.0;
    for (int m = 0; m < numModules; ++m)
    {
        const auto load = cpuPercent (heaviest (m), 48000.0);
        sum += load;
        WARN (moduleInfo ((Module) m).name << ": " << load << " %");
    }
    WARN ("all six: " << cpuPercent (heaviest(), 48000.0) << " % (the modules alone add up to " << sum << " %)");
}
