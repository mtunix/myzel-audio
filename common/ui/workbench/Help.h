#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace myzel::workbench
{

/** The name and one sentence the status line shows for a control (common/DESIGN.md, Workbench). */
struct HelpText
{
    juce::String title, text;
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
};

} // namespace myzel::workbench
