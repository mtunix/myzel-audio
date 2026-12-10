// The gates of PLAN.md (Measurement and quality gates) through the processor, on the reduced grids
// CI runs, and GalenaMeasure's self-test. The measurements are tests/support's, shared with
// tools/measure: `GalenaMeasure all --jobs 2` prints the full grids and every number (perf:
// `GalenaMeasure perf`, or PerfTests.cpp's [.perf]).

#include "support/Measure.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_events/juce_events.h>


using namespace galena;
using namespace galena::measure;

namespace
{
    Options ci()
    {
        Options o;
        o.quick = true;
        o.jobs = 2;
        return o;
    }

    /** Every failing row as a failed check of its own (the first 40), then the verdict. */
    void check (const std::vector<Row>& rows)
    {
        REQUIRE_FALSE (rows.empty());
        auto shown = 0;
        for (const auto& r : rows)
            if (r.verdict == Verdict::fail && shown++ < 40)
                FAIL_CHECK (describe (r));
        CHECK (passed (rows));
    }

    void checkGate (std::vector<Row> (*gate) (const Options&))
    {
        const juce::ScopedJuceInitialiser_GUI juce;
        check (gate (ci()));
    }
}

TEST_CASE ("Gates: the Ceiling, every mode and filter at Off, 2x, 4x and 16x, 48 kHz: zero samples over c", "[gates][ceiling]") { checkGate (ceiling); }
TEST_CASE ("Gates: the safety clip's residue under the decimator's bound", "[gates][residue]") { checkGate (residue); }
TEST_CASE ("Gates: aliasing before the safety clip at NOTES's limits, 44.1 kHz", "[gates][aliasing]") { checkGate (aliasing); }
TEST_CASE ("Gates: passband and idle identity", "[gates][passband]") { checkGate (passband); }
TEST_CASE ("Gates: Auto Gain exactly -Ceiling dB, and under automation", "[gates][autogain]") { checkGate (autoGain); }
TEST_CASE ("Gates: Output + Delta is the down-sampled linear part; Delta 0 below the knee", "[gates][delta]") { checkGate (delta); }
TEST_CASE ("Gates: no clicks from sweeps, switches, Filter changes or Bypass", "[gates][clicks]") { checkGate (clicks); }
TEST_CASE ("Gates: latency reported, tabled and measured alike", "[gates][latency]") { checkGate (latency); }

TEST_CASE ("GalenaMeasure: every measurement reads its known answer", "[measure]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    check (selfTest (ci()));
}
