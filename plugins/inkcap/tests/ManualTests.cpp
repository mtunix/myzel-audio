#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order, read from GitHub's rendering of it.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "inkcap-degrader-manual",
        "quick-start",
        "the-face",
        "damage-and-chaos",
        "the-modules",
        "glitch-the-medium-fails",
        "warble-wow-and-flutter",
        "crush-saturation",
        "bits-digital-decay",
        "hiss-the-noise-floor",
        "room-a-small-space",
        "mix-output-bypass-match-and-tempo",
        "seeds",
        "module-pages",
        "presets",
        "the--menu",
        "keyboard-and-mouse",
        "latency-tail-and-cpu",
        "limits-and-known-issues"
    });
}

TEST_CASE ("Manual: a section by anchor, with its subsections", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("the-modules");
    REQUIRE (section.has_value());
    CHECK (section->heading == "The modules");
    CHECK (section->level == 2);
    CHECK (section->markdown.front() != '\n');
    CHECK (section->markdown.rfind ("#", 0) == std::string::npos);
    CHECK (section->markdown.find ("\n### Glitch: the medium fails\n") != std::string::npos);
    CHECK (section->markdown.find ("\n### Room: a small space\n") != std::string::npos);
    CHECK (section->markdown.find ("## Mix, Output, Bypass, Match and tempo") == std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto row = myzel::manual::PluginManual::get().row ("the-modules", "Groove");
    REQUIRE (row.has_value());
    CHECK (row->heading == "Glitch: the medium fails");
    CHECK (row->anchor == "glitch-the-medium-fails");
    REQUIRE (row->cells.size() == 2);
    CHECK (row->cells[0].first == "Control");
    CHECK (row->cells[0].second == "**Groove**");
    CHECK (row->cells[1].first == "What it does");
    CHECK (row->cells[1].second == "Swing for the grid: *Straight* (50 %) to 75 %");
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("inkcap");
}
