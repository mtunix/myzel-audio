#include "common/testing/ManualChecks.h"
#include "ui/Help.h"

#include <catch2/catch_test_macros.hpp>

// Taken by the slug rule (docs/MANUALS.md) before the manual was pushed; check against GitHub's rendering once it is.
TEST_CASE ("Manual: every anchor is GitHub's", "[manual]")
{
    myzel::testing::checkManualAnchors ({
        "agate-sampler-manual",
        "quick-start",
        "one-sound",
        "a-folder-of-samples",
        "an-instrument-you-already-have",
        "the-window",
        "header",
        "display-toolbar",
        "the-sidebar",
        "keyboard-strip",
        "control-bar",
        "advanced-row",
        "status-line-and-help",
        "controls",
        "edit-at",
        "mouse-and-keyboard",
        "quick",
        "classic",
        "one-shot",
        "slice",
        "record",
        "the-lfos-in-quick",
        "drag-midi-and-open-as-instrument",
        "the-map",
        "dropping-files",
        "analysis",
        "the-wave-view",
        "markers",
        "loop-seam-and-auto-loop",
        "the-inspector",
        "groups-and-zones",
        "group-rules",
        "round-robin",
        "key-switches",
        "choke",
        "outputs",
        "zones",
        "the-mod-view",
        "the-matrix",
        "sources",
        "targets",
        "envelopes",
        "lfos",
        "flex",
        "mpe-and-clap-expression",
        "the-browser",
        "preview",
        "formats",
        "import",
        "export",
        "packs",
        "missing-samples-and-relink",
        "samples-in-the-session",
        "instruments-as-presets",
        "the-factory-library",
        "host-parameters",
        "quality-and-cpu",
        "settings-themes-and-window-size",
        "tips",
        "technical-details",
        "signal-flow",
        "measured",
        "limits-and-known-issues",
    });
}

TEST_CASE ("Manual: a section by anchor, with its subsections", "[manual]")
{
    const auto section = myzel::manual::PluginManual::get().section ("quick");
    REQUIRE (section);
    CHECK (section->heading == "Quick");
    CHECK (section->level == 2);
    CHECK (section->markdown.front() != '\n');
    CHECK (section->markdown.rfind ("#", 0) == std::string::npos);
    CHECK (section->markdown.find ("\n### Slice\n") != std::string::npos);
    CHECK (section->markdown.find ("\n### Record\n") != std::string::npos);
    CHECK (section->markdown.find ("## The Map") == std::string::npos);

    const auto sub = myzel::manual::PluginManual::get().section ("edit-at");
    REQUIRE (sub);
    CHECK (sub->heading == "Edit at");
    CHECK (sub->level == 3);
    CHECK (sub->markdown.find ("### Mouse and keyboard") == std::string::npos);
}

TEST_CASE ("Manual: a table row by its bold name", "[manual]")
{
    const auto& manual = myzel::manual::PluginManual::get();
    const auto row = manual.row ("controls", "Cutoff");
    REQUIRE (row);
    CHECK (row->heading == "Controls");
    CHECK (row->anchor == "controls");
    REQUIRE (row->cells.size() == 4);
    CHECK (row->cells[0].first == "Control");
    CHECK (row->cells[0].second == "**Cutoff**");
    CHECK (row->cells[1].first == "Range");
    CHECK (row->cells[2].second == "20 kHz; 0 st");

    // A row with two bold names is found by either, and a subsection's table under its own anchor.
    CHECK (manual.row ("controls", "Level").has_value());
    CHECK (manual.row ("controls", "Volume").has_value());
    const auto envelope = manual.row ("envelopes", "Release curve");
    REQUIRE (envelope);
    CHECK (envelope->heading == "Envelopes");
}

TEST_CASE ("Manual: unknown anchors and rows are empty, the link names the manual", "[manual]")
{
    myzel::testing::checkManualLookups ("agate");
}

TEST_CASE ("Manual: every control the editor's help names is in the map", "[manual]")
{
    const auto& manual = myzel::manual::PluginManual::get();
    const auto ids = agate::ui::helpIds();
    REQUIRE (ids.size() > 200);
    for (const auto& id : ids)
    {
        INFO (id.toStdString());
        CHECK (manual.link (id.toStdString()).has_value());
    }
    CHECK (manual.links().size() == (size_t) ids.size());
}
