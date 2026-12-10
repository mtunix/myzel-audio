#pragma once

#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

/**
    The user's own settings, shared by every instance of the plugin and never part of a session or preset:
    the theme and the window size (common/DESIGN.md, Workbench). Kept in the family's settings file
    (userApplicationDataDirectory/Myzel Audio/<name>/<name>.settings, the name from brand(), which the
    snapshot tool's scratch session redirects) and re-read on every call, so open instances agree.
*/
namespace userSettings
{
    ThemeChoice theme();
    void setTheme (ThemeChoice);

    /** The window size last used; empty when none is stored. Two editors that share one brand() (Calcite's
        Tap and Switch) keep their sizes apart by naming the editor; one editor alone names none. */
    juce::Rectangle<int> windowSize (const juce::String& editor = {});
    void setWindowSize (juce::Rectangle<int>, const juce::String& editor = {});
}

} // namespace myzel::workbench
