#pragma once

#include "common/ui/KitLookAndFeel.h"
#include "common/ui/ManualCard.h"

#include <memory>

namespace myzel::ui
{

/** The family's grown Tip (common/DESIGN.md, Tooltips, The grown Tip): 340 px, the Tip's palette and type. */
inline constexpr int tipCardWidth = 340;

/** The right-click entry's item ID: the item acts by itself, a menu's own callback ignores it. */
inline constexpr int tipManualItemId = 0x4d31;

/** The card in a family plugin's Tip look: the bubble's fill and edge, Inter as the Tip draws it, the section in
    ManualLook::family with JetBrains Mono for code. */
ManualCard::Look tipCardLook (const Palette&);

/**
    The grown Tip: the control's Tip, its sections as the tooltip draws them (the Manual line aside), over the
    card's "From the manual", section and footer. In a window too low for them, the Tip keeps only its title row.
    A Tip with no tag of its own shows the control's value there.
*/
class TipCard final : public ManualCard
{
public:
    TipCard();

    /** The control's tip, read as the card opens (ManualHelp::onOpening). */
    void setTip (const Tip&);
    const Tip& getTip() const noexcept { return tip; }

    /** The header's height as laid out now (0 while compact). */
    int getHeaderHeight() const;

protected:
    int headerHeight (int width, bool withSentence) const override;
    void paintHeader (juce::Graphics&, juce::Rectangle<int> area, bool withSentence) const override;

private:
    const TipSections& sectionsFor (int width, bool withSentence) const;

    Tip tip;
    mutable std::unique_ptr<TipSections> sections;
    mutable juce::String sectionsKey;
};

class TipManual;

/** An editor with the family's grown Tip: its controls find it through their parents (the right-click entry). */
struct TipManualHost
{
    virtual ~TipManualHost() = default;
    virtual TipManual& getTipManual() = 0;
};

/**
    F1 in a family editor (Cerulean, Umber, Mulberry) and Inkcap's face (#65, #75): a control whose Tip names its
    manual section grows it into a TipCard, beside the control, never over it. ManualHelp does the opening,
    placing and closing; this follows the control under the pointer and in keyboard focus by their tips, gives the
    value as the tag, keeps tips from showing over the open card, and offers the right-click entry.
*/
class TipManual final : private juce::MouseListener,
                        private juce::FocusChangeListener
{
public:
    /** layer: what the card sits and is placed in (the editor's scaled layer, in base units); tips: its window. */
    TipManual (juce::Component& layer, TipWindow* tips);
    ~TipManual() override;

    TipCard& getCard() noexcept { return card; }
    ManualHelp& getHelp() noexcept { return help; }

    /** F1 and Escape, from the editor's keyPressed: true when used. */
    bool keyPressed (const juce::KeyPress&);

    /** The editor's frame clock: while the card is open, its tag follows the control's value and its header the
        control's tip. */
    void frame();

    /** Grows this control's tip into the card (the right-click entry); false where its tip has no manual entry. */
    bool open (juce::Component& source, bool fromKeyboard);

    /** Whether this control's tip names a section the binary's map and manual hold. */
    static bool hasEntry (juce::Component&);

    /** The card's topic for a control: the map ID, the Tip's title (else the component's), its description. */
    static ManualHelp::Topic topicOf (juce::Component&);

    /** The value a control holds, for the tag: a knob's or a row's read-out, On or Off for a toggle, a select key's
        name; empty for a display. */
    static juce::String valueOf (const juce::Component&);

    /** Adds "<Name> in the manual" (F1) where the control has an entry in an editor with a TipManual; false where not. */
    static bool addMenuItem (juce::PopupMenu&, juce::Component& source);

    /** A right-click on a control with no menu of its own: its manual entry alone. False, and nothing shown, where it
        has none. */
    static bool showMenu (juce::Component& source);

private:
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void globalFocusChanged (juce::Component*) override;
    void hover (juce::Component*);
    void refreshTopics();

    juce::Component& layer;
    TipCard card;
    ManualHelp help;
    juce::Component::SafePointer<TipWindow> tips;
    juce::Component::SafePointer<juce::Component> hovered, focused;
};

} // namespace myzel::ui
