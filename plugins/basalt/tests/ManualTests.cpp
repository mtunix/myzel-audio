#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// GitHub's anchors for every heading of docs/MANUAL.md, in order, by the rule of docs/MANUALS.md.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "basalt-compressor-manual",
        "quick-start",
        "the-window",
        "header",
        "display",
        "timeline",
        "curve",
        "levels",
        "meters",
        "control-bar",
        "status-line",
        "settings-themes-and-window-size",
        "controls",
        "mouse-and-keyboard",
        "the-models",
        "vca-peak-or-rms",
        "upward",
        "learn",
        "auto-gain",
        "character",
        "key-eq-and-side-chain",
        "stereo",
        "listen",
        "latency",
        "presets",
        "tips",
        "limits-and-known-issues",
        "cpu"
    });
}

TEST_CASE ("Manual: a section by anchor, with its subsections", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("the-models");
    REQUIRE (section.has_value());
    CHECK (section->heading == "The models");
    CHECK (section->level == 2);
    CHECK (section->markdown.front() != '\n');
    CHECK (section->markdown.find ("\n### Upward\n") != std::string::npos);
    CHECK (section->markdown.find ("## Learn") == std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto row = myzel::manual::PluginManual::get().row ("controls", "Range");
    REQUIRE (row.has_value());
    CHECK (row->heading == "Controls");
    REQUIRE (row->cells.size() == 4);
    CHECK (row->cells[0].second == "**Range**");
    CHECK (row->cells[1].first == "Range");
    CHECK (row->cells[1].second == "0 \xe2\x80\xa6 40 dB");
    CHECK (row->cells[2].second == "40 dB");

    // Bell, its gain and its Q are three rows, not one.
    const auto bell = myzel::manual::PluginManual::get().row ("controls", "Bell gain");
    REQUIRE (bell.has_value());
    CHECK (bell->cells[2].second == "0 dB");
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("basalt");
}
