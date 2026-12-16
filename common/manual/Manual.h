#pragma once

// The plugin's own manual, built into its binary (common/DESIGN.md, Manual): sections and table rows
// by anchor, the controls' links into it, and the full manual's address online. JUCE-free.

#include "common/manual/Markdown.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace myzel::manual
{

/** Where a control's help leads in the manual: a section, or one row of a table in a section. */
struct ManualLink
{
    std::string anchor;                // the section, or the section whose table holds the row
    std::string row;                   // the row's bold name; empty for a section
    std::vector<std::string> seeAlso;  // section anchors

    bool isRow() const { return ! row.empty(); }
};

using ManualMap = std::map<std::string, ManualLink, std::less<>>;

/** A ManualMap.tsv: one control per line, tab-separated: ID, anchor, row (may be empty), See also
    anchors separated by spaces. '#' lines and blank lines are skipped, and so is a line without an
    anchor (tools/release.py check fails on it). */
ManualMap parseMap (std::string_view tsv);

/** What the build embeds (cmake/MyzelPlugin.cmake generates its definition). One per binary: a test that
    reads several plugins' manuals reads their docs/MANUAL.md files instead. */
struct Embedded
{
    std::string_view plugin;    // the folder under plugins/
    std::string_view markdown;  // docs/MANUAL.md; empty without one
    std::string_view map;       // src/ui/ManualMap.tsv
    std::string_view ref;       // the branch or tag the online manual is read at: MYZEL_MANUAL_REF
    std::string_view repository;
};

const Embedded& embedded();

class PluginManual
{
public:
    /** This binary's manual, split on first use. Not for the audio thread: the first call allocates. */
    static const PluginManual& get();

    explicit PluginManual (const Embedded&);

    /** False for a plugin without docs/MANUAL.md (Basalt, Viridian and Agate until M5): every lookup is empty. */
    bool available() const { return ! document.empty(); }

    const Document& doc() const { return document; }
    const ManualMap& links() const { return map; }

    std::optional<Section> section (std::string_view anchor) const;
    std::optional<TableRow> row (std::string_view anchor, std::string_view rowName) const;
    std::optional<ManualLink> link (std::string_view controlId) const;

    /** The full manual online, at the anchor if one is given, at the version this build is:
        <repository>/blob/<ref>/plugins/<plugin>/docs/MANUAL.md#<anchor>. Empty without a manual. */
    std::string url (std::string_view anchor = {}) const;

private:
    std::string plugin, ref, repository;
    Document document;
    ManualMap map;
};

} // namespace myzel::manual
