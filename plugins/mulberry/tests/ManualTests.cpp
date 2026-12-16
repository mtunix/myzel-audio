#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order, read from GitHub's rendering of it.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "mulberry-delay-manual",
        "quick-start",
        "the-machines",
        "controls",
        "time-centre",
        "the-loop-left-top-row",
        "the-colour-left-bottom-row",
        "mode-and-output-right",
        "echo-map",
        "header",
        "advanced-deck",
        "studio-view",
        "presets",
        "trails-and-bypass",
        "footswitches-and-automation",
        "cpu"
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
    CHECK (section->markdown.find ("\n### Time (centre)\n") != std::string::npos);
    CHECK (section->markdown.find ("\n### Advanced deck\n") != std::string::npos);
    CHECK (section->markdown.find ("## Studio view") == std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto row = myzel::manual::PluginManual::get().row ("controls", "Feedback");
    REQUIRE (row.has_value());
    CHECK (row->heading == "The loop (left, top row)");
    CHECK (row->anchor == "the-loop-left-top-row");
    REQUIRE (row->cells.size() == 2);
    CHECK (row->cells[0].first == "Control");
    CHECK (row->cells[0].second == "**Feedback** (0 – 120 %)");
    CHECK (row->cells[1].first == "What it does");
    CHECK (row->cells[1].second.rfind ("How many repeats you hear.", 0) == 0);
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("mulberry");
}
