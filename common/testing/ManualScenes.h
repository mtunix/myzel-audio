#pragma once

#include "common/manual/Manual.h"
#include "common/testing/UiTestKit.h"
#include "common/ui/ManualSectionView.h"

#include <optional>

namespace myzel::testing
{

/** The card a section view sits in for a snapshot: a stand-in for the help card's or the Tip's frame (#65), whose
    own header and footer are the editors' (common/DESIGN.md, Manual, The section view). */
struct ManualCard
{
    juce::Colour backdrop, fill, edge;
    float corner = 8.0f;
    int padX = 12, padY = 10;
    int width = 460;       // the card's, its padding included
    int maxHeight = 432;   // the view's: the settled card is at most 60 % of the window tall
};

/** A section of this binary's manual (or a row of one of its tables, or markdown of its own), as a scene. */
struct ManualScene
{
    const char* name;
    std::string anchor;
    std::string row;              // a row's bold name: the row as a definition list
    std::string markdown;         // instead of the anchor: a sample of the subset
    juce::String highlight;
    float scrolled = 0.0f;        // 0 at the top, 1 at the end; negative: where the view put it (the marked row in view)
    bool retina = false;
};

/** Draws the scene's section view in its card over the backdrop: <name>.png, and <name>@2x.png when asked.
    Returns the view's state for a caller that checks it: scrollable, highlight found. */
inline std::pair<bool, bool> saveManualScene (const juce::File& dir, const ManualScene& scene, const ui::ManualLook& look,
                                              const ManualCard& card)
{
    struct Holder final : juce::Component
    {
        ManualCard frame;
        juce::Rectangle<float> cardArea;

        void paint (juce::Graphics& g) override
        {
            g.fillAll (frame.backdrop);
            g.setColour (frame.fill);
            g.fillRoundedRectangle (cardArea, frame.corner);
            g.setColour (frame.edge);
            g.drawRoundedRectangle (cardArea.reduced (0.5f), frame.corner, 1.0f);
        }
    };

    const auto& manual = manual::PluginManual::get();
    ui::ManualSectionView view (look);
    view.setMaximumHeight (card.maxHeight);
    if (! scene.markdown.empty())
        view.setSection (scene.markdown);
    else if (! scene.row.empty())
    {
        if (const auto row = manual.row (scene.anchor, scene.row))
            view.setRow (*row);
    }
    else if (const auto section = manual.section (scene.anchor))
        view.setSection (section->markdown);
    view.setHighlightedRow (scene.highlight);

    constexpr int margin = 16;
    const auto viewWidth = card.width - 2 * card.padX;
    const auto viewHeight = view.heightForWidth (viewWidth);

    Holder holder;
    holder.frame = card;
    holder.cardArea = juce::Rectangle<float> ((float) margin, (float) margin, (float) card.width, (float) (viewHeight + 2 * card.padY));
    holder.setSize (card.width + 2 * margin, viewHeight + 2 * card.padY + 2 * margin);
    holder.addAndMakeVisible (view);
    view.setBounds (margin + card.padX, margin + card.padY, viewWidth, viewHeight);
    if (scene.scrolled >= 0.0f)
        view.setScrollPosition (juce::roundToInt (scene.scrolled * (float) view.getMaxScrollPosition()));

    saveSnapshot (holder, dir.getChildFile (juce::String (scene.name) + ".png"), 1.0f);
    if (scene.retina)
        saveSnapshot (holder, dir.getChildFile (juce::String (scene.name) + "@2x.png"), 2.0f);

    return { view.isScrollable(), view.getHighlightedRowArea().has_value() };
}

/** Every element of the card's subset in one section, for the scenes: what a manual's sections mix. */
inline const char* manualSubsetSample()
{
    return "A paragraph with **bold**, *italic*, ***both*** and `inline code`, and a long word: "
           "`a_very_long_identifier_that_cannot_fit_on_one_line_of_the_card_at_any_of_its_widths`.\n\n"
           "### A subsection\n\n"
           "- **Stereo**: what goes through the circuit.\n"
           "  - **L/R**: left and right, each through its own circuit.\n"
           "  - **Mid**: only the centre (L+R).\n"
           "- **Emphasis** (Lows \xe2\x86\x94 Flat \xe2\x86\x94 Highs): tilts by up to 6 dB, \xe2\x88\x92" "6 \xe2\x80\xa6 +6, 2\xc3\x97.\n\n"
           "1. Insert the plugin.\n2. Play a passage, then press **Learn**.\n\n"
           "| Mode | What it does | \xe2\x93\x82 |\n|---|---|---|\n| **Single** | One echo time | \xe2\x80\x94 |\n"
           "| **Dual** | Left and right apart | Right time |\n\n"
           "| A | B | C | D |\n|---|---|---|---|\n| 1 | 2 | 3 | 4 |\n\n"
           "![A picture](screenshots/01.png)\n\n"
           "```\nin \xe2\x94\x80\xe2\x96\xba Drive \xe2\x94\x80\xe2\x96\xba out\n```";
}

} // namespace myzel::testing
