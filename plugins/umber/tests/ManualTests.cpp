#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order, read from GitHub's rendering of it.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "umber-saturator-manual",
        "quick-start",
        "the-circuits",
        "controls",
        "drive-section-centre",
        "into-the-circuit-top-left",
        "eq-bottom-left",
        "output-right",
        "header",
        "studio-view",
        "what-bias-does-on-each-circuit",
        "quality-and-cpu",
        "presets",
        "mouse-and-keyboard",
        "tips"
    });
}

TEST_CASE ("Manual: a section by anchor, with its subsections", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("controls");
    REQUIRE (section.has_value());
    CHECK (section->heading == "Controls");
    CHECK (section->level == 2);
    CHECK (section->markdown.front() != '\n');
    CHECK (section->markdown.rfind ("#", 0) == std::string::npos);
    CHECK (section->markdown.find ("\n### Drive section (centre)\n") != std::string::npos);
    CHECK (section->markdown.find ("\n### Header\n") != std::string::npos);
    CHECK (section->markdown.find ("## Studio view") == std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto row = myzel::manual::PluginManual::get().row ("the-circuits", "Valve");
    REQUIRE (row.has_value());
    CHECK (row->heading == "The circuits");
    CHECK (row->anchor == "the-circuits");
    REQUIRE (row->cells.size() == 3);
    CHECK (row->cells[0].first == "Circuit");
    CHECK (row->cells[0].second == "**Valve**");
    CHECK (row->cells[1].first == "Character");
    CHECK (row->cells[1].second == "A 12AX7 triode preamp. Warm and dense, rich in 2nd harmonic, squashes on hits.");
    CHECK (row->cells[2].first == "Good on");
    CHECK (row->cells[2].second == "Vocals, bass, guitars");
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("umber");
}
