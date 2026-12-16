#pragma once

#include "ui/common/CalciteUi.h"

namespace calcite::ui
{

/** The caret at a reference panel's top right: opens the slot's menu of Taps. */
class SlotMenuButton final : public wb::HelpedButton
{
public:
    explicit SlotMenuButton (const juce::String& slotName);

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/**
    One choice of Listen, a large panel: MIX or REF 1 … 3, its loudness, a note under it (Mix's own, or
    a slot's Tap with its link lamp). The one being heard is lit in the accent (src/ui/DESIGN.md, Parts).
    A click listens to it; a reference panel's caret opens its menu.
*/
class ListenPanel final : public wb::HelpedButton
{
public:
    /** `name` is the panel's own (Mix, Ref 1); its title is that in capitals. A slot has a menu. */
    ListenPanel (const juce::String& name, bool isSlot);

    struct Content
    {
        bool active = false;
        juce::String loudness, note;
        bool lamp = false, lit = false;

        bool operator== (const Content&) const = default;
    };

    /** Repaints only on a change. */
    void show (const Content&);
    bool isActive() const noexcept { return content.active; }
    const Content& shown() const noexcept { return content; }

    SlotMenuButton* getMenuButton() noexcept { return menu.get(); }

    /** The loudness figure's size: grows with the panel, 20 to 48 px. */
    float numberSize() const;
    /** The inset of the panel's text from its left edge. */
    static constexpr int textInset = 10;

    void resized() override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String title;
    Content content;
    std::unique_ptr<SlotMenuButton> menu;
};

/**
    Placement, at the status line's right end: where Switch is set to sit, Master bus or Any track, and a
    click to change it (PLAN.md, Placement).
*/
class PlacementButton final : public wb::HelpedButton
{
public:
    PlacementButton();

    void show (const juce::String& text, bool anyTrack);
    const juce::String& shownText() const noexcept { return text; }
    int idealWidth() const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String text;
    bool anyTrack = false;
};

/**
    The status line: the help of the control under the pointer or in focus, or a short message; otherwise
    the link's state with its lamp (PLAN.md, Calcite Switch). The right side says what the figures are,
    left of the Placement button, which sits over its right end. A help with a manual section ends in
    "Manual ›" and the F1 keycap (the keycap alone where the sentence needs the room): a click grows it into
    its card. The pointer moving onto the line keeps the help it left, so the link can be reached.
*/
class LinkStatusLine final : public juce::Component
{
public:
    struct Content
    {
        juce::String title, text, summary;
        bool lamp = false, lit = false, manual = false;

        bool operator== (const Content&) const = default;
    };

    void show (const Content&);
    const Content& shown() const noexcept { return content; }

    /** Pixels at the right end left to the Placement button. */
    void setReservedRight (int pixels);

    /** The pointer is over the line now: the help of a control it just left stays. */
    bool holdsPointer() const;

    /** The manual link's area as drawn (empty without one), and whether it shows its words or the keycap alone. */
    juce::Rectangle<float> manualLinkArea() const;
    bool manualLinkHasWords() const;

    /** The width the link takes beside a sentence: its words and keycap, or the keycap alone. */
    static float manualLinkWidth (bool withWords);

    std::function<void()> onManual, onPointerLeft;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    struct Areas
    {
        juce::Rectangle<float> area, manual;
        bool words = false;
    };
    Areas areas() const;

    juce::SharedResourcePointer<wb::Fonts> fonts;
    Content content;
    int reservedRight = 0;
    bool overLink = false;
};

} // namespace calcite::ui
