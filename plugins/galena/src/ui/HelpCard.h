#pragma once

#include "ui/Theme.h"
#include "common/ui/workbench/Help.h"

namespace galena::ui
{

/**
    The help card (PLAN.md, Settled 84): a control's name and its sentence, shown after the pointer or the keyboard
    has rested on it for a moment, beside the control and off it (over a control in the bar, above it; elsewhere,
    below). It never takes the mouse; a press anywhere, or leaving the control, takes it away. Where the manual has
    the control's section, a last line says F1 grows it (the kit's grown card takes its place). The editor drives it
    from the HelpHost calls and its frame clock.
*/
class HelpCard final : public juce::Component
{
public:
    HelpCard();

    /** What the pointer or the focus rests on now; nothing hides the card. `anchor` is in the parent's coordinates. */
    void follow (const juce::Component* source, const myzel::workbench::HelpText&, juce::Rectangle<int> anchor, bool above,
                 bool manual = false);
    void clear();

    /** Advances the delay; shows the card once it has run out (and the mouse is not pressed). */
    void tick (double dt, bool mousePressed);

    bool isShowing() const noexcept { return isVisible(); }
    const juce::Component* source() const noexcept { return current; }
    const myzel::workbench::HelpText& help() const noexcept { return text; }
    bool showsManualHint() const noexcept { return manualHint; }

    void paint (juce::Graphics&) override;

    static constexpr double delaySeconds = 0.6;
    static constexpr int maxWidth = 300, margin = 8, hintHeight = 20;

private:
    void place();
    juce::TextLayout layoutFor (float width) const;

    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    const juce::Component* current = nullptr;
    myzel::workbench::HelpText text;
    juce::Rectangle<int> anchor;
    bool placeAbove = false, manualHint = false;
    double waited = 0.0;
    juce::TextLayout layout;
};

} // namespace galena::ui
