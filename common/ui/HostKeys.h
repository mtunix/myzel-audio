#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace myzel::ui
{

inline bool isUndoOrRedo (const juce::KeyPress& key)
{
    const auto letter = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());
    return key.getModifiers().isCommandDown() && (letter == 'Z' || letter == 'Y');
}

/** Undo or redo in a text field with nothing left to undo: a slip there never undoes a step elsewhere. */
inline bool isSpentFieldUndo (const juce::KeyPress& key)
{
    return isUndoOrRedo (key) && dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr;
}

/** Delete and Backspace stay in the editor though nothing there uses them: a host deletes the selected track with them. */
inline bool isDeletion (const juce::KeyPress& key)
{
    return key.isKeyCode (juce::KeyPress::deleteKey) || key.isKeyCode (juce::KeyPress::backspaceKey);
}

} // namespace myzel::ui
