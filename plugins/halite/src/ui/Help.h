#pragma once

#include "common/ui/workbench/Help.h"

namespace halite::ui
{

using namespace myzel::workbench;

/** The help of a control by its parameter ID, or by a name for controls that are not parameters ("learn", "bypass"). */
HelpText helpFor (const juce::String& id);

/** The same sentence with how to act on it after a semicolon ("…; drag the line, double-click to type."). */
HelpText withHint (HelpText, const juce::String& hint);

/** Every id helpFor() knows (the self-test reads each text). */
juce::StringArray helpIds();

} // namespace halite::ui
