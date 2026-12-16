#pragma once

// The manual checks each plugin's ManualTests.cpp runs on the manual built into it (common/DESIGN.md,
// Manual). Catch2.

#include "common/manual/Manual.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

namespace myzel::testing
{

/** Every heading's anchor, in order, against the list GitHub gives the manual (the test's fixed list). */
inline void checkManualAnchors (const std::vector<std::string>& github)
{
    const auto& manual = manual::PluginManual::get();
    REQUIRE (manual.available());
    std::vector<std::string> anchors;
    for (const auto& h : manual.doc().headings())
        anchors.push_back (h.anchor);
    CHECK (anchors == github);
}

/** Unknown anchors and rows come back empty, the online link names the plugin's manual, and every
    entry of the plugin's ManualMap.tsv resolves (as tools/release.py check also checks). */
inline void checkManualLookups (const std::string& plugin)
{
    const auto& manual = manual::PluginManual::get();
    REQUIRE (manual.available());

    CHECK_FALSE (manual.section ("no-such-section").has_value());
    CHECK_FALSE (manual.section ("").has_value());
    CHECK_FALSE (manual.row ("no-such-section", "Bypass").has_value());
    REQUIRE_FALSE (manual.doc().headings().empty());
    CHECK_FALSE (manual.row (manual.doc().headings().front().anchor, "No Such Control").has_value());
    CHECK_FALSE (manual.link ("noSuchControl").has_value());

    const auto url = manual.url ("quick-start");
    CHECK (url.rfind ("https://github.com/", 0) == 0);
    CHECK (url.find ("/blob/") != std::string::npos);
    CHECK (url.ends_with ("/plugins/" + plugin + "/docs/MANUAL.md#quick-start"));
    CHECK (manual.url().ends_with ("/plugins/" + plugin + "/docs/MANUAL.md"));

    for (const auto& [id, link] : manual.links())
    {
        INFO (id);
        CHECK (manual.section (link.anchor).has_value());
        if (link.isRow())
            CHECK (manual.row (link.anchor, link.row).has_value());
        for (const auto& anchor : link.seeAlso)
            CHECK (manual.section (anchor).has_value());
    }
}

/** A plugin without docs/MANUAL.md: the accessor says so and every lookup is empty. */
inline void checkNoManual()
{
    const auto& manual = manual::PluginManual::get();
    CHECK_FALSE (manual.available());
    CHECK (manual.doc().headings().empty());
    CHECK (manual.links().empty());
    CHECK_FALSE (manual.section ("quick-start").has_value());
    CHECK_FALSE (manual.row ("controls", "Bypass").has_value());
    CHECK_FALSE (manual.link ("bypass").has_value());
    CHECK (manual.url ("quick-start").empty());
}

} // namespace myzel::testing
