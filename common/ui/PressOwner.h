#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace myzel::ui
{

/**
    Which pointer holds a control or a handle. The first one down owns the press and any other waits until it lets
    go. A release can get lost (the window went away under it): the press then holds nothing back, neither the same
    pointer pressing again nor another one once the first is up. So a mouseDown that is not blocked ends what an
    earlier press left open before it takes its own.
*/
class PressOwner
{
public:
    /** Whether another pointer holds the press: ignore this event. */
    bool blocks (const juce::MouseEvent& e) const
    {
        return source.has_value() && *source != e.source && ! (wasDown && ! source->isDragging());
    }

    void take (const juce::MouseEvent& e)
    {
        source = e.source;
        wasDown = e.source.isDragging();
    }

    /** Whether the press is this event's pointer's own. */
    bool owns (const juce::MouseEvent& e) const { return source == e.source; }

    bool isHeld() const noexcept { return source.has_value(); }
    void release() noexcept { source.reset(); }

private:
    std::optional<juce::MouseInputSource> source;
    bool wasDown = false;       // a test's made-up event presses no button
};

} // namespace myzel::ui
