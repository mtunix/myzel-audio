#pragma once

#include "common/ui/Theme.h"
#include "common/ui/Tip.h"

namespace myzel::ui
{

/** Styles the stock JUCE pieces we use (popup menus, tooltips, text fields) to match the panel. */
class KitLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    KitLookAndFeel();
    ~KitLookAndFeel() override;

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    // Popup menus
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon,
                            const juce::Colour* textColour) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>& area, const juce::String& sectionName) override;
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                    int& idealWidth, int& idealHeight) override;
    int getPopupMenuBorderSize() override { return 5; }

    // Tooltips: plain text, or a Tip's markup (Tip.h), drawn in sections
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;

    // Text fields
    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;

    /** A tooltip's laid-out sections; getTooltipBounds and drawTooltip share the last one. */
    class TipLayout;

private:
    const TipLayout& tipLayout (const juce::String& text);

    juce::SharedResourcePointer<Fonts> fonts;
    std::unique_ptr<TipLayout> lastTip;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KitLookAndFeel)
};

/** A tip's sections as the tooltip draws them, without the bubble and the Manual line: the grown Tip's header. */
class TipSections
{
public:
    /** The bubble's text inset: what a card drawing the sections in its own padding lines them up with. */
    static constexpr float padX = 11.0f, padY = 7.0f;

    struct Card
    {
        float width = 0.0f;       // the sections' width (the card's less its padding); 0: the bubble's own
        float tagInset = 0.0f;    // room kept right of the tag's row (the card's ×)
        juce::String value;       // the control's value, after the tip's own tag on its row
    };

    TipSections (const Tip&, const Card&);
    ~TipSections();

    /** From the top of the first line to the bottom of the last. */
    int getHeight() const;

    void draw (juce::Graphics&, juce::Point<float> topLeft) const;

private:
    juce::SharedResourcePointer<Fonts> fonts;
    std::unique_ptr<KitLookAndFeel::TipLayout> layout;
};

/** A popup menu's options in the kit's editors: aimed at its target, inside the editor (the host's window). */
juce::PopupMenu::Options menuOptionsFor (juce::Component& target, int minimumWidth = 0);

} // namespace myzel::ui
