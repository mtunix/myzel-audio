#pragma once

#include "common/ui/workbench/Help.h"

#include <initializer_list>
#include <vector>

namespace agate::ui
{

using namespace myzel::workbench;

/** One control's help: its ID (a parameter's, or the control's own name), its name, one sentence. UTF-8. */
struct HelpEntry
{
    const char* id;
    const char* title;
    const char* text;
};

/**
    A part's help texts, registered from its own file by a static object (src/ui/DESIGN.md, Help texts):

        static const HelpTable mapHelp { "map", { { "mapZone", "Zone", "Drag an edge to change its keys or velocities." } } };

    The controller looks every ID up in every table; the self-test fails on an ID two tables both give.
*/
class HelpTable
{
public:
    HelpTable (const char* owner, std::initializer_list<HelpEntry>);
    ~HelpTable();

    const char* owner() const noexcept { return name; }
    const std::vector<HelpEntry>& entries() const noexcept { return list; }

private:
    const char* name;
    std::vector<HelpEntry> list;

    HelpTable (const HelpTable&) = delete;
    HelpTable& operator= (const HelpTable&) = delete;
};

/** The help of a control by its ID in any registered table; empty when no table has it. */
HelpText helpFor (const juce::String& id);

/** Every registered ID, and the IDs two tables give (the self-test). */
juce::StringArray helpIds();
juce::StringArray duplicateHelpIds();

/** Every table, in the order registered. */
const std::vector<const HelpTable*>& helpTables();

} // namespace agate::ui
