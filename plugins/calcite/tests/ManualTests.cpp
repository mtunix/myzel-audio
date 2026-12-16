#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order, read from GitHub's rendering of it.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "calcite-manual",
        "quick-start",
        "how-the-pair-works",
        "calcite-tap",
        "calcite-switch",
        "controls",
        "status-messages",
        "loudness-match",
        "rendering-and-bouncing",
        "switch-on-another-track",
        "latency",
        "several-taps-several-switches",
        "tips",
        "measured-not-claimed",
        "limits-and-known-issues",
        "cpu"
    });
}

TEST_CASE ("Manual: a section by anchor, with its subsections", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("calcite-switch");
    REQUIRE (section.has_value());
    CHECK (section->heading == "Calcite Switch");
    CHECK (section->level == 2);
    CHECK (section->markdown.front() != '\n');
    CHECK (section->markdown.rfind ("#", 0) == std::string::npos);
    CHECK (section->markdown.find ("## Controls") == std::string::npos);

    // Calcite's sections have no subsections of their own: the whole manual has them all.
    const auto whole = myzel::manual::PluginManual::get().section ("calcite-manual");
    REQUIRE (whole.has_value());
    CHECK (whole->level == 1);
    CHECK (whole->markdown.find ("\n## Calcite Switch\n") != std::string::npos);
    CHECK (whole->markdown.find ("\n## CPU\n") != std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto row = myzel::manual::PluginManual::get().row ("controls", "Match");
    REQUIRE (row.has_value());
    CHECK (row->heading == "Controls");
    CHECK (row->anchor == "controls");
    REQUIRE (row->cells.size() == 4);
    CHECK (row->cells[0].first == "Parameter");
    CHECK (row->cells[0].second == "**Match**");
    CHECK (row->cells[1].first == "Range");
    CHECK (row->cells[1].second == "Off, On");
    CHECK (row->cells[2].first == "Default");
    CHECK (row->cells[2].second == "Off");
    CHECK (row->cells[3].first == "");
    CHECK (row->cells[3].second == "Loudness match of every reference (*Loudness match*)");
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("calcite");
}
