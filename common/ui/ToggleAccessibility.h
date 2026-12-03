#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace myzel::ui
{

/**
    What screen readers get from a button that turns something on and off: a toggle button,
    checked while on, with JUCE's stock value ("On" or "Off"), title and help. Press and toggle
    both click, so a button whose state lives elsewhere (the mix lock) or a momentary key still
    toggles.
*/
class ToggleAccessibilityHandler final : public juce::AccessibilityHandler
{
public:
    explicit ToggleAccessibilityHandler (juce::Button& b)
        : juce::AccessibilityHandler (b, juce::AccessibilityRole::toggleButton,
                                      juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [&b] { b.triggerClick(); })
                                                                  .addAction (juce::AccessibilityActionType::toggle, [&b] { b.triggerClick(); }),
                                      { std::make_unique<Value> (b) }),
          button (b)
    {
    }

    juce::AccessibleState getCurrentState() const override
    {
        const auto state = juce::AccessibilityHandler::getCurrentState().withCheckable();
        return button.getToggleState() ? state.withChecked() : state;
    }

    juce::String getTitle() const override
    {
        const auto title = juce::AccessibilityHandler::getTitle();
        return title.isNotEmpty() ? title : button.getButtonText();
    }

    juce::String getHelp() const override { return button.getTooltip(); }

private:
    class Value final : public juce::AccessibilityTextValueInterface
    {
    public:
        explicit Value (juce::Button& b) : button (b) {}

        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return button.getToggleState() ? "On" : "Off"; }
        void setValueAsString (const juce::String&) override {}

    private:
        juce::Button& button;
    };

    juce::Button& button;
};

} // namespace myzel::ui
