#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order, read from GitHub's rendering of it.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "galena-clipper-manual",
        "quick-start",
        "the-window",
        "header",
        "toolbar",
        "scope",
        "meters",
        "control-bar",
        "controls",
        "mouse-and-keyboard",
        "input-and-learn",
        "the-four-modes",
        "auto-gain",
        "delta",
        "oversampling",
        "latency",
        "cpu",
        "the-ceiling-guarantee",
        "presets",
        "settings-themes-and-window-size",
        "tips",
        "technical-details",
        "limits-and-known-issues"
    });
}

TEST_CASE ("Manual: a section by anchor, with its subsections", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("oversampling");
    REQUIRE (section.has_value());
    CHECK (section->heading == "Oversampling");
    CHECK (section->level == 2);
    CHECK (section->markdown.front() != '\n');
    CHECK (section->markdown.rfind ("#", 0) == std::string::npos);
    CHECK (section->markdown.find ("\n### Latency\n") != std::string::npos);
    CHECK (section->markdown.find ("\n### CPU\n") != std::string::npos);
    CHECK (section->markdown.find ("## The Ceiling guarantee") == std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto row = myzel::manual::PluginManual::get().row ("controls", "Ceiling");
    REQUIRE (row.has_value());
    CHECK (row->heading == "Controls");
    CHECK (row->anchor == "controls");
    REQUIRE (row->cells.size() == 4);
    CHECK (row->cells[0].first == "Control");
    CHECK (row->cells[0].second == "**Ceiling**");
    CHECK (row->cells[1].first == "Range");
    CHECK (row->cells[1].second == "0 … −24 dB, 0.1 dB steps");
    CHECK (row->cells[2].first == "Default");
    CHECK (row->cells[2].second == "0.0 dB");
    CHECK (row->cells[3].first == "What it does");
    CHECK (row->cells[3].second == "The level the peaks are clipped at, on the signal after Input. Also the dashed lines in the scope");
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("galena");
}
