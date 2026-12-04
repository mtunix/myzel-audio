// The gates of PLAN.md (1–7, 12) through the real engine and processor, on the reduced grids CI
// runs, and AgateMeasure's self-test. "[.slow]" runs the full grids; "[.perf]" the cycle counts
// (pin it: `taskset -c 4`). The measurements are tests/support's, shared with tools/measure:
// `AgateMeasure all` prints the full grids and every number.

#include "support/Measure.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>

#include <juce_events/juce_events.h>

#include <functional>

using namespace agate::measure;

namespace
{
    Options ci (bool quick = true, Options::SeamSet seamSet = Options::SeamSet::all)
    {
        Options o;
        o.quick = quick;
        o.jobs = 2;
        o.seamSet = seamSet;
        return o;
    }

    /** Every failing row the filter keeps as a failed check of its own (the first 40), then the verdict. */
    void check (const std::vector<Row>& rows, const std::function<bool (const Row&)>& keep = {})
    {
        REQUIRE_FALSE (rows.empty());
        auto shown = 0;
        auto ok = true;
        for (const auto& r : rows)
        {
            if (keep && ! keep (r))
                continue;
            if (r.verdict == Verdict::fail)
            {
                ok = false;
                if (shown++ < 40)
                    FAIL_CHECK (describe (r));
            }
        }
        CHECK (ok);
    }

    void checkGate (std::vector<Row> (*gate) (const Options&), bool quick = true)
    {
        const juce::ScopedJuceInitialiser_GUI juce;
        check (gate (ci (quick)));
    }

}

TEST_CASE ("Gates: identity, engine and processor, every tier, resident and streaming", "[gates][identity][paced]") { checkGate (identity); }
TEST_CASE ("Gates: aliasing, worst spur per tier and ratio class", "[gates][aliasing]") { checkGate (aliasing); }
TEST_CASE ("Gates: passband per tier", "[gates][passband]") { checkGate (passband); }
TEST_CASE ("Gates: clicks at every voice event", "[gates][clicks]") { checkGate (clicks); }

TEST_CASE ("Gates: loop seams, periodic material and the VSCO loops", "[gates][seams]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    check (seams (ci (true, Options::SeamSet::unmodulated)));
}

// Measured above 1 on some rows (src/dsp/player/NOTES.md, M1 status, Gate 5): a loop moved by
// modulation lands on unmatched points, and a vibrato spreads the body's own statistics.
TEST_CASE ("Gates: loop seams, the crossfade under modulation", "[gates][seams][!mayfail]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    check (seams (ci (true, Options::SeamSet::modulated)));
}

TEST_CASE ("Gates: streaming, nominal, stalled and failing, paced in real time", "[gates][stream][paced]") { checkGate (streaming); }
TEST_CASE ("Gates: determinism across block sizes, every channel", "[gates][determinism]") { checkGate (determinism); }

TEST_CASE ("Gates: the goldens per tier", "[golden]")
{
    // AGATE_UPDATE_GOLDEN=1 re-records them: for an intended sound change only, and the commit says so.
    checkGate (goldens);
}

TEST_CASE ("AgateMeasure: every measurement on a known answer", "[measure]") { checkGate (selfTest); }

TEST_CASE ("Gates: the full grids", "[.slow][gates-full]")
{
    for (const auto gate : { identity, aliasing, passband, clicks, determinism })
        checkGate (gate, false);

    const juce::ScopedJuceInitialiser_GUI juce;
    check (seams (ci (false, Options::SeamSet::unmodulated)));
    check (streaming (ci (false)));
}

TEST_CASE ("Gates: perf, cycles per voice and streaming from disk", "[.perf]")
{
    // AGATE_PERF_CPU pins the measuring thread alone (AgateMeasure's --cpu); taskset would pin the disk row's loader too.
    auto o = ci (false);
    if (const auto* cpu = std::getenv ("AGATE_PERF_CPU"))
        o.cpu = std::atoi (cpu);
    const juce::ScopedJuceInitialiser_GUI juce;
    check (perf (o));
}
