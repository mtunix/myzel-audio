#include "common/ui/TipButton.h"

#include "common/ui/TipManual.h"

namespace myzel::ui
{

void TipButton::mouseDown (const juce::MouseEvent& e)
{
    // The right button only: on macOS a Ctrl-click is a popup click too, and keeps its old meaning.
    menuPress = e.mods.isRightButtonDown() && TipManual::showMenu (*this);
    if (! menuPress)
        juce::Button::mouseDown (e);
}

void TipButton::mouseDrag (const juce::MouseEvent& e)
{
    if (! menuPress)
        juce::Button::mouseDrag (e);
}

void TipButton::mouseUp (const juce::MouseEvent& e)
{
    if (! std::exchange (menuPress, false))
        juce::Button::mouseUp (e);
}

} // namespace myzel::ui
