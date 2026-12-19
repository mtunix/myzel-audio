#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace myzel::workbench
{

/** The name and one sentence the status line shows for a control (common/DESIGN.md, Workbench), and the ID it was
    asked for: a parameter's, or the control's own name, which the plugin's ManualMap.tsv links to the manual. */
struct HelpText
{
    // A constructor, not an aggregate: most help has no id of its own, and two-part braces stay warning-free.
    HelpText (juce::String t = {}, juce::String x = {}, juce::String i = {})
        : title (std::move (t)), text (std::move (x)), id (std::move (i)) {}

    juce::String title, text, id;
};

/**
    Where a control reports that it is under the pointer or has keyboard focus: the editor, which
    the control finds among its parents. A control outside an editor (a test) reports nowhere.
*/
class HelpHost
{
public:
    virtual ~HelpHost() = default;

    virtual void showHelp (const juce::Component* source, const HelpText&, bool fromFocus) = 0;
    virtual void hideHelp (const juce::Component* source, bool fromFocus) = 0;

    /** Whether the help's ID has a section of the manual to grow into (F1, the right-click entry). */
    virtual bool hasManual (const HelpText&) const { return false; }

    /** Grows the help of this control into its manual section (common/DESIGN.md, Workbench, Manual card). */
    virtual void openManual (const juce::Component* /*source*/, const HelpText&, bool /*fromKeyboard*/) {}

    /** The editor's own items for a control's right-click menu, after the kit's (Agate's Add modulation); each item
        acts through its own action. None by default. */
    virtual void addMenuItems (juce::PopupMenu&, juce::Component& /*source*/, const HelpText&) {}

    /** The pointer left a part that kept the help of a control it had left (a status line): let it go now. */
    virtual void releaseHelp() {}
};

} // namespace myzel::workbench
