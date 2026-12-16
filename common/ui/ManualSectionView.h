#pragma once

#include "common/manual/Blocks.h"
#include "common/ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>

namespace myzel::ui
{

/**
    How a section view draws (common/DESIGN.md, Manual, The section view): a plain value, built once per kit and
    theme by ManualLook::family (a family plugin's Tip palette) or workbench::manualLook (the workbench tokens).
*/
struct ManualLook
{
    juce::Colour ground;        // the card's fill, which the bottom fade ends in
    juce::Colour text;          // paragraphs, items, table cells
    juce::Colour ink;           // bold, code and headings
    juce::Colour dim;           // table headers, definition terms, list markers
    juce::Colour accentInk;     // the highlighted row's name, the full manual's line
    juce::Colour selectedTint;  // the highlighted row
    juce::Colour hairline;      // a table's row dividers
    juce::Colour codeFill;      // behind inline code
    juce::Colour scrollThumb;
    juce::Colour focus;         // keyboard focus: the full manual's line, the scroll bar while the view has it

    juce::Font body { juce::FontOptions {} }, bold { juce::FontOptions {} }, code { juce::FontOptions {} };
    juce::Font heading { juce::FontOptions {} }, label { juce::FontOptions {} }, link { juce::FontOptions {} };
    float lineHeight = 16.0f;   // a body line's pitch

    /** A text colour over what it is drawn on, as a self-test checks it. */
    struct ContrastPair
    {
        juce::String what;
        juce::Colour foreground, background;
        double minimum;
    };

    /** Every text and mark the view draws, over its ground, the marked row's tint or a code chip: 4.5:1 for text,
        3:1 for the focus ring. */
    std::vector<ContrastPair> contrastPairs() const;

    /** WCAG 2 contrast ratio of two opaque colours (1 … 21). */
    static double contrast (juce::Colour, juce::Colour);

    /** A family plugin's Tip palette on its bubble (KitLookAndFeel's tooltip): Inter, with the system's monospaced
        face for code, as the family kit carries none; a plugin with a mono face of its own passes it. */
    static ManualLook family (const Palette&, std::optional<juce::Font> codeFont = std::nullopt);
};

/**
    One manual section, or one table row, drawn as the body of a grown help card (#65): paragraphs, bold, italic,
    inline code, lists nested one level, tables of up to three columns with one row highlighted, subsection
    headings, and one line to the full manual for a wider table or a picture. Laid out once per width; past the
    maximum height the content scrolls (wheel, drag, keys while focused) under a fade and a thin bar.
*/
class ManualSectionView final : public juce::Component
{
public:
    explicit ManualSectionView (ManualLook);
    ~ManualSectionView() override;

    void setLook (ManualLook);

    /** A section's body (manual::Section::markdown). */
    void setSection (std::string_view markdown);

    /** A control's table row, as a definition list (manual::rowBlocks). */
    void setRow (const manual::TableRow&);

    void setBlocks (std::vector<manual::Block>);

    /** The table row to mark, by the bold name in its first cell (manual::rowNamed); the first match is marked. */
    void setHighlightedRow (const juce::String& rowName);

    void setMaximumHeight (int);
    int getMaximumHeight() const noexcept { return maxHeight; }

    /** Called by the full manual's line (a wider table, a picture). */
    std::function<void()> onOpenFullManual;

    /** The height the content needs at this width, up to the maximum. Measuring a width other than the view's own
        leaves what it shows alone; sizing the view to the width measured last reuses that layout. */
    int heightForWidth (int width);

    /** The whole content's height at this width. */
    int contentHeightForWidth (int width);

    bool isScrollable() const noexcept;
    int getScrollPosition() const noexcept { return scroll; }
    int getMaxScrollPosition() const noexcept;
    void setScrollPosition (int);

    /** Whether the bottom fade is drawn now: scrollable and not at the end. */
    bool showsFade() const noexcept;

    /** Whether the top fade is drawn now: scrolled down from the top. */
    bool showsTopFade() const noexcept { return isScrollable() && scroll > 0; }

    bool showsScrollBar() const noexcept { return isScrollable(); }

    /** The marked row's area in the content, if the highlighted name named one. */
    std::optional<juce::Rectangle<float>> getHighlightedRowArea() const;

    /** The content as plain text, in reading order (what the accessibility handler reads). */
    juce::String getPlainText() const { return plain; }

    /** How many times the content was laid out: a test of the cache. */
    int getLayoutCount() const noexcept { return layoutCount; }

    /** The full manual's lines, in order. */
    std::vector<juce::Button*> getFullManualLines();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    static constexpr float fadeHeight = 24.0f, topFadeHeight = 10.0f, scrollBarWidth = 3.0f, scrollBarGap = 5.0f;

    /** The content laid out at one width (ManualSectionView.cpp). */
    struct Layout;

private:
    class LinkLine;
    class Accessibility;

    ManualLook look;
    std::vector<manual::Block> blocks;
    juce::String highlighted, plain;
    int maxHeight = 1 << 20;
    int scroll = 0;
    int layoutCount = 0;

    std::unique_ptr<Layout> layout;    // at getWidth(): what is drawn
    std::unique_ptr<Layout> measured;  // at the width heightForWidth measured last, if another
    bool revealHighlight = false;
    std::vector<std::unique_ptr<LinkLine>> links;

    enum class Drag
    {
        none,
        content,
        thumb
    };
    Drag drag = Drag::none;
    int dragStartScroll = 0;

    void contentChanged();
    void relayOut();
    const Layout& layoutFor (int width);
    std::unique_ptr<Layout> build (int width);
    void revealHighlightedRow();
    void layOutLinks();
    void placeLinks();
    juce::Rectangle<float> thumbArea() const;
    void scrollToShow (juce::Rectangle<int> contentArea);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManualSectionView)
};

} // namespace myzel::ui
