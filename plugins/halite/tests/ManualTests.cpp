#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order, read from GitHub's rendering of it.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "halite-de-esser-manual",
        "quick-start",
        "how-halite-hears-an-ess",
        "the-workbench",
        "header",
        "display-toolbar",
        "timeline",
        "cloud",
        "spectrum",
        "meters",
        "events-sidebar",
        "control-bar",
        "status-line",
        "settings-themes-and-window-size",
        "controls",
        "mouse-and-keyboard",
        "the-three-shapes",
        "voice-or-allround",
        "the-harsh-band",
        "speed",
        "listen",
        "stereo-and-side-chain",
        "latency",
        "presets",
        "learn",
        "blocks",
        "scan",
        "the-block-view",
        "fades-and-burst-guard",
        "the-blocks-sidebar",
        "tips",
        "measured-not-claimed",
        "limits-and-known-issues",
        "cpu"
    });
}

TEST_CASE ("Manual: a section by anchor, with its subsections", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("the-workbench");
    REQUIRE (section.has_value());
    CHECK (section->heading == "The workbench");
    CHECK (section->level == 2);
    CHECK (section->markdown.front() != '\n');
    // The heading line is left out: the section opens on its first subsection.
    CHECK (section->markdown.rfind ("### Header\n", 0) == 0);
    CHECK (section->markdown.find ("\n### Settings, themes and window size\n") != std::string::npos);
    CHECK (section->markdown.find ("## Controls") == std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto row = myzel::manual::PluginManual::get().row ("controls", "Range");
    REQUIRE (row.has_value());
    CHECK (row->heading == "Controls");
    CHECK (row->anchor == "controls");
    REQUIRE (row->cells.size() == 4);
    CHECK (row->cells[0].first == "Control");
    CHECK (row->cells[0].second == "**Range**");
    CHECK (row->cells[1].first == "Range");
    CHECK (row->cells[1].second == "0 … 24 dB");
    CHECK (row->cells[2].first == "Default");
    CHECK (row->cells[2].second == "8 dB");
    CHECK (row->cells[3].first == "What it does");
    CHECK (row->cells[3].second == "The deepest cut: an ess comes down to the threshold, never further than this");
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("halite");
}
