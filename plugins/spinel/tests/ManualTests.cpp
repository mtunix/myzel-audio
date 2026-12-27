#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// Worked out by GitHub's rules (docs/MANUALS.md): the manual has not been rendered there yet.
TEST_CASE ("Manual: every anchor is what the map links to", "[manual]")
{
    myzel::testing::checkManualAnchors ({ "spinel-manual", "quick-start", "lead-and-double", "learn", "what-the-status-says", "the-leads-window", "controls",
                                          "how-close-is-close-enough", "the-timing-display", "names-and-following", "when-a-double-changes",
                                          "latency", "window-and-theme", "good-to-know" });
}

TEST_CASE ("Manual: a control's section and its table row", "[manual]")
{
    const auto manual = myzel::manual::PluginManual::get();
    const auto section = manual.section ("the-timing-display");
    REQUIRE (section.has_value());
    CHECK (section->heading == "The timing display");
    CHECK (manual.row ("controls", "Tightness").has_value());
    CHECK (manual.row ("controls", "Redo").has_value());
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("spinel");
}
