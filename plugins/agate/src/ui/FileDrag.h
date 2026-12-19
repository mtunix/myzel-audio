#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Files dragged inside the editor (the Browser's rows onto the Map or Quick), as from the file manager. */
namespace agate::ui::filedrag
{

/** The drag's description: the absolute paths, one var each. */
juce::var describe (const juce::StringArray& paths);

/** The absolute paths a description carries: an array of paths, or one string with a path per line; relative ones are dropped. */
juce::StringArray filesIn (const juce::var& description);

/** What follows the pointer: the drop overlay's pill, the file's name or "n files". */
juce::ScaledImage image (const juce::StringArray& paths, float scale);

} // namespace agate::ui::filedrag
