#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <utility>

namespace myzel::ui
{

/**
    Keeps the keyboard focus for an overlay (a dialog) or a view that goes. JUCE hands the focus of a hidden or deleted
    component to the first control beside it, which then shows a ring nobody asked for.
*/
class FocusReturn
{
public:
    /** Before the overlay takes the focus. */
    void remember (const juce::Component& overlay)
    {
        if (! overlay.hasKeyboardFocus (true))
            before = juce::Component::getCurrentlyFocusedComponent();
    }

    /** Before the overlay hides: the focus goes back to where it was, else to the editor, which draws no ring. */
    void giveBack (const juce::Component& overlay)
    {
        auto* target = std::exchange (before, nullptr).getComponent();
        if (! overlay.hasKeyboardFocus (true))
            return;

        if (target == nullptr || ! target->isShowing() || ! target->getWantsKeyboardFocus())
            for (target = overlay.getParentComponent(); target != nullptr && ! target->getWantsKeyboardFocus();)
                target = target->getParentComponent();

        if (target != nullptr)
            target->grabKeyboardFocus();
        else
            juce::Component::unfocusAllComponents();
    }

private:
    juce::Component::SafePointer<juce::Component> before;
};

/** Tab with the focus on the editor itself: on to its first control, Shift+Tab to its last. JUCE looks only beside it. */
inline bool tabIntoEditor (juce::Component& editor, const juce::KeyPress& key)
{
    if (! key.isKeyCode (juce::KeyPress::tabKey) || ! editor.hasKeyboardFocus (false))
        return false;

    const auto traverser = editor.createKeyboardFocusTraverser();
    const auto controls = traverser != nullptr ? traverser->getAllComponents (&editor) : std::vector<juce::Component*>();
    if (controls.empty())
        return false;

    (key.getModifiers().isShiftDown() ? controls.back() : controls.front())->grabKeyboardFocus();
    return true;
}

} // namespace myzel::ui
