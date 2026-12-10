// Golden-file regression tests (PLAN.md, Measurement and quality gates, Determinism): the committed
// excerpts through the processor, every mode at 4× Linear and 16× Minimum (tests/support's
// determinism gate), and the output bit-identical at any host block size. A refactor that changes
// the sound fails here. Re-record only for an intended sound change, and say so in the commit:
//
//     GALENA_UPDATE_GOLDEN=1 build-galena/plugins/galena/tests/GalenaTests "[golden]"

#include "support/Measure.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_events/juce_events.h>

#include <cstdlib>

using namespace galena::measure;

TEST_CASE ("Golden: every mode's render of the committed excerpts matches its recording", "[golden]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Options o;
    o.jobs = 2;
    o.updateGolden = std::getenv ("GALENA_UPDATE_GOLDEN") != nullptr;
    const auto rows = determinism (o);
    REQUIRE_FALSE (rows.empty());
    for (const auto& r : rows)
        if (r.verdict == Verdict::fail)
            FAIL_CHECK (describe (r));
    CHECK (passed (rows));
}
