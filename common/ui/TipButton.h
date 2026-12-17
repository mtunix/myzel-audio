#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace myzel::ui
{

/** A kit button: a right-click opens its Tip's manual entry (TipManual) where it has one, and then presses nothing. */
class TipButton : public juce::Button
{
public:
    using juce::Button::Button;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    bool menuPress = false;
};

} // namespace myzel::ui
