#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "viridian-eq-manual",
        "quick-start",
        "the-models",
        "controls",
        "high-pass-and-low-pass",
        "the-four-bands",
        "passives-own-knobs",
        "alt",
        "drive",
        "eq-in",
        "stereo",
        "output",
        "the-curve-window",
        "header",
        "advanced",
        "tolerance",
        "noise",
        "analyser",
        "studio-view",
        "presets",
        "automation",
        "latency",
        "mouse-and-keyboard",
        "tips",
        "limits-and-known-issues"
    });
}

TEST_CASE ("Manual: a control's section", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("the-four-bands");
    REQUIRE (section.has_value());
    CHECK (section->heading == "The four bands");
    CHECK (section->markdown.find ("**Freq**") != std::string::npos);
    CHECK (section->markdown.find ("### Passive's own knobs") == std::string::npos);
}
