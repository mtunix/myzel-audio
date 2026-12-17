#include "common/ui/KitLookAndFeel.h"

#include "common/ui/Drawing.h"
#include "common/ui/Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

namespace myzel::ui
{

namespace
{
    constexpr float maxTextWidth = 280.0f, padX = TipSections::padX, padY = TipSections::padY;
    constexpr float titleGap = 4.5f, tagGap = 16.0f, sectionGap = 6.0f;
    constexpr float iconSize = 12.0f, iconGap = 4.0f, itemGap = 12.0f, rowGap = 4.0f;
    constexpr float keycapHeight = 13.0f, keycapPad = 3.0f, columnGap = 8.0f, choiceGap = 4.0f;
    constexpr float iconStroke = 1.3f;

    juce::TextLayout layoutTooltip (const juce::String& text, const Fonts& fonts, float width = maxTextWidth)
    {
        const auto& pal = Theme::palette();
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, fonts.label (12.5f), pal.headerLegend);

        juce::TextLayout tl;
        tl.createLayoutWithBalancedLineLengths (s, width);
        return tl;
    }

    juce::AttributedString attributed (const juce::String& text, const juce::Font& font, juce::Colour colour)
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::topLeft);
        s.append (text, font, colour);
        return s;
    }

    juce::TextLayout wrapped (const juce::String& text, const juce::Font& font, juce::Colour colour, float width)
    {
        juce::TextLayout tl;
        tl.createLayout (attributed (text, font, colour), width);
        return tl;
    }

    /** Wrapped at the widest width up to maxWidth whose last line is not a word left alone (at
        least 40 % of the longest); JUCE's balancing accepts one. */
    juce::TextLayout withoutOrphan (const juce::String& text, const juce::Font& font, juce::Colour colour, float maxWidth)
    {
        for (auto w = maxWidth; w > maxWidth * 0.5f; w -= 4.0f)
        {
            auto tl = wrapped (text, font, colour, w);
            const auto lines = tl.getNumLines();

            if (lines < 2)
                return tl;

            auto longest = 0.0f;
            for (int i = 0; i < lines; ++i)
                longest = std::max (longest, tl.getLine (i).getLineBoundsX().getLength());

            if (tl.getLine (lines - 1).getLineBoundsX().getLength() >= 0.4f * longest)
                return tl;
        }

        return wrapped (text, font, colour, maxWidth);
    }

    juce::TextLayout oneLine (const juce::String& text, const juce::Font& font, juce::Colour colour)
    {
        return wrapped (text, font, colour, 1.0e5f);
    }

    float firstAscent (const juce::TextLayout& tl)
    {
        return tl.getNumLines() > 0 ? tl.getLine (0).ascent : 0.0f;
    }

    enum class Glyph { chip, reel, drag, reset, catches, advanced, type, shift, book };

    /** The kit's 12-unit stroke icons (the mocks' SVGs), drawn into a box of iconSize. */
    juce::Path glyphPath (Glyph glyph)
    {
        juce::Path p;
        auto line = [&p] (float x0, float y0, float x1, float y1)
        {
            p.startNewSubPath (x0, y0);
            p.lineTo (x1, y1);
        };

        switch (glyph)
        {
            case Glyph::chip:
                p.addRoundedRectangle (3.0f, 3.0f, 6.0f, 6.0f, 1.0f);
                for (const auto a : { 5.0f, 7.0f })
                {
                    line (a, 1.0f, a, 3.0f);
                    line (a, 9.0f, a, 11.0f);
                    line (1.0f, a, 3.0f, a);
                    line (9.0f, a, 11.0f, a);
                }
                break;
            case Glyph::reel:
                p.addEllipse (1.4f, 1.4f, 9.2f, 9.2f);
                p.addEllipse (4.6f, 4.6f, 2.8f, 2.8f);
                line (6.0f, 10.6f, 11.0f, 10.6f);
                break;
            case Glyph::drag:
                line (6.0f, 1.5f, 6.0f, 10.5f);
                p.startNewSubPath (3.5f, 4.0f);
                p.lineTo (6.0f, 1.5f);
                p.lineTo (8.5f, 4.0f);
                p.startNewSubPath (3.5f, 8.0f);
                p.lineTo (6.0f, 10.5f);
                p.lineTo (8.5f, 8.0f);
                break;
            case Glyph::reset:
                p.addEllipse (4.2f, 4.2f, 3.6f, 3.6f);
                break;
            case Glyph::catches:
                line (1.5f, 6.0f, 10.5f, 6.0f);
                line (6.0f, 3.0f, 6.0f, 9.0f);
                break;
            case Glyph::advanced:
                line (2.0f, 3.0f, 10.0f, 3.0f);
                line (2.0f, 6.0f, 10.0f, 6.0f);
                line (2.0f, 9.0f, 7.0f, 9.0f);
                break;
            case Glyph::type:
                line (4.0f, 1.5f, 8.0f, 1.5f);
                line (4.0f, 10.5f, 8.0f, 10.5f);
                line (6.0f, 1.5f, 6.0f, 10.5f);
                break;
            case Glyph::book:
                // An open book: two pages from the spine.
                p.startNewSubPath (6.0f, 3.2f);
                p.quadraticTo (4.0f, 1.8f, 1.2f, 2.2f);
                p.lineTo (1.2f, 9.6f);
                p.quadraticTo (4.0f, 9.2f, 6.0f, 10.6f);
                p.quadraticTo (8.0f, 9.2f, 10.8f, 9.6f);
                p.lineTo (10.8f, 2.2f);
                p.quadraticTo (8.0f, 1.8f, 6.0f, 3.2f);
                p.lineTo (6.0f, 10.6f);
                break;
            case Glyph::shift:
                // The Shift key's hollow arrow, in an 8-unit box.
                p.startNewSubPath (4.0f, 0.5f);
                p.lineTo (7.5f, 4.2f);
                p.lineTo (5.6f, 4.2f);
                p.lineTo (5.6f, 7.5f);
                p.lineTo (2.4f, 7.5f);
                p.lineTo (2.4f, 4.2f);
                p.lineTo (0.5f, 4.2f);
                p.closeSubPath();
                break;
        }

        return p;
    }

    void drawGlyph (juce::Graphics& g, Glyph glyph, juce::Point<float> topLeft, juce::Colour colour)
    {
        const juce::PathStrokeType stroke (glyph == Glyph::shift ? 1.0f : iconStroke, juce::PathStrokeType::curved,
                                           juce::PathStrokeType::rounded);
        const auto at = juce::AffineTransform::translation (topLeft);
        g.setColour (colour);
        g.strokePath (glyphPath (glyph), stroke, at);

        if (glyph == Glyph::reset)
        {
            // The double-click ring: dashed, round the dot.
            juce::Path ring, dashed;
            ring.addEllipse (1.4f, 1.4f, 9.2f, 9.2f);
            const float dashes[] = { 2.0f, 1.6f };
            juce::PathStrokeType (iconStroke).createDashedStroke (dashed, ring, dashes, 2, at);
            g.fillPath (dashed);
        }
    }

    Glyph glyphFor (Tip::Gesture gesture)
    {
        switch (gesture)
        {
            case Tip::Gesture::drag:     return Glyph::drag;
            case Tip::Gesture::fine:     return Glyph::shift;
            case Tip::Gesture::reset:    return Glyph::reset;
            case Tip::Gesture::catches:  return Glyph::catches;
            case Tip::Gesture::advanced: return Glyph::advanced;
            case Tip::Gesture::type:     return Glyph::type;
        }

        return Glyph::drag;
    }

    juce::String gestureLabel (const Tip::GestureItem& item)
    {
        switch (item.gesture)
        {
            case Tip::Gesture::drag:     return "Drag";
            case Tip::Gesture::fine:     return "Fine";
            case Tip::Gesture::reset:    return "Double-click resets";
            case Tip::Gesture::catches:  return "Catches at " + item.label;
            case Tip::Gesture::advanced: return item.label + " under Advanced";
            case Tip::Gesture::type:     return "Type " + item.label;
        }

        return {};
    }
}

/**
    One tooltip laid out: the bubble's size and what to draw where, in the bubble's coordinates.
    A plain string (no Tip markup) lays out exactly as the kit's single-paragraph bubble.
*/
class KitLookAndFeel::TipLayout
{
public:
    TipLayout (const juce::String& textIn, const Fonts& fonts)
        : text (textIn)
    {
        if (! Tip::isMarkup (text))
        {
            auto tl = layoutTooltip (text, fonts);
            size = { (int) std::ceil (tl.getWidth() + 22.0f), (int) std::ceil (tl.getHeight() + 14.0f) };
            texts.push_back ({ std::move (tl), {} });
            plain = true;
            return;
        }

        layOut (Tip::fromMarkup (text), fonts, true, {});
    }

    /** The tip's sections as the grown card's header: the card's width, no Manual line, the value on the tag's row. */
    TipLayout (const Tip& tip, const Fonts& fonts, const TipSections::Card& card)
    {
        layOut (tip, fonts, false, card);
    }

    const juce::String text;
    juce::Point<int> size;

    /** Draws the bubble at the size the tooltip window has (its bounds may have been constrained). */
    void draw (juce::Graphics& g, int width, int height) const
    {
        const auto& pal = Theme::palette();
        const auto area = juce::Rectangle<float> ((float) width, (float) height);

        g.setColour (pal.bubbleFill);
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (pal.bubbleEdge.withMultipliedAlpha (0.8f));
        g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);

        if (plain)
        {
            texts.front().layout.draw (g, area.reduced (padX, padY));
            return;
        }
        drawSections (g);
    }

    /** The sections without the bubble, in the bubble's coordinates (the text starts at padX, padY). */
    void drawSections (juce::Graphics& g) const
    {
        const auto& pal = Theme::palette();
        g.setColour (juce::Colours::white.withAlpha (0.11f));
        for (const auto& h : hairlines)
            g.fillRect (h);

        for (const auto& k : keycaps)
        {
            g.setColour (juce::Colours::white.withAlpha (0.28f));
            g.drawRoundedRectangle (k.reduced (0.5f), 3.0f, 1.0f);
        }

        for (const auto& i : icons)
            drawGlyph (g, i.glyph, i.topLeft, pal.headerLegendDim);

        for (const auto& t : texts)
            t.layout.draw (g, t.area);
    }

private:
    struct PlacedText
    {
        juce::TextLayout layout;
        juce::Rectangle<float> area;
    };

    struct PlacedIcon
    {
        Glyph glyph;
        juce::Point<float> topLeft;
    };

    /** One item of a flowing row: an icon or keycap, then a label. */
    struct RowItem
    {
        std::optional<Glyph> icon;
        std::optional<juce::TextLayout> keycapText;   // a keycap holding text (good-for tags)
        bool shiftKeycap = false;
        std::optional<juce::TextLayout> label;

        float width() const
        {
            auto w = 0.0f;
            if (icon.has_value())
                w += shiftKeycap ? shiftKeycapWidth : iconSize;
            if (keycapText.has_value())
                w += std::ceil (keycapText->getWidth() + 2.0f * keycapPad + 2.0f);
            if (label.has_value())
                w += (w > 0.0f ? iconGap : 0.0f) + label->getWidth();
            return w;
        }

        static constexpr float shiftKeycapWidth = 15.0f;
    };

    void layOut (const Tip& tip, const Fonts& fonts, bool withManualLine, const TipSections::Card& card)
    {
        const auto& pal = Theme::palette();
        const auto ink = pal.headerLegend, dim = pal.headerLegendDim;
        const auto fixedWidth = card.width;
        const auto& value = card.value;

        // The tag's row: the tip's own tag in tracked capitals, then (on the card) the control's value in the stronger ink.
        const auto ownTag = tip.tagText().toUpperCase();
        const auto tagFont = drawing::tracked (fonts.legend (9.5f), 0.08f), valueFont = fonts.label (11.0f);
        const auto makeTag = [&] (const juce::String& own) -> std::optional<juce::TextLayout>
        {
            if (own.isEmpty() && value.isEmpty())
                return std::nullopt;
            juce::AttributedString s;
            s.setJustification (juce::Justification::topLeft);
            if (own.isNotEmpty())
                s.append (own, tagFont, dim);
            if (own.isNotEmpty() && value.isNotEmpty())
                s.append (juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")), valueFont, dim);
            if (value.isNotEmpty())
                s.append (value, valueFont, ink);
            juce::TextLayout tl;
            tl.createLayout (s, 1.0e5f);
            return tl;
        };

        std::optional<juce::TextLayout> title, tag;
        if (tip.title.isNotEmpty())
            title = oneLine (tip.title, fonts.legend (13.0f), ink);
        tag = makeTag (ownTag);

        const auto hasIcon = tip.icon != Tip::Icon::none && tag.has_value() && ownTag.isNotEmpty();
        auto tagWidth = tag.has_value() ? tag->getWidth() + (hasIcon ? iconSize + iconGap : 0.0f) : 0.0f;

        // On the card a row too narrow elides the tip's own tag first, before the title wraps.
        if (fixedWidth > 0.0f && tag.has_value() && ownTag.isNotEmpty() && value.isNotEmpty() && title.has_value())
        {
            const auto room = fixedWidth - card.tagInset - title->getWidth() - tagGap;
            const juce::String ellipsis (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
            auto own = ownTag;
            while (tagWidth > room && own.isNotEmpty())
            {
                own = own.length() > 2 ? own.dropLastCharacters (own.endsWith (ellipsis) ? 2 : 1).trimEnd() + ellipsis : juce::String();
                tag = makeTag (own);
                tagWidth = tag->getWidth() + (hasIcon && own.isNotEmpty() ? iconSize + iconGap : 0.0f);
            }
        }
        const auto headerWidth = (title.has_value() ? title->getWidth() : 0.0f)
                                 + (title.has_value() && tag.has_value() ? tagGap : 0.0f) + tagWidth;

        std::optional<juce::TextLayout> description;
        if (tip.description.isNotEmpty())
            description = layoutTooltip (tip.description, fonts, fixedWidth > 0.0f ? std::floor (fixedWidth) : maxTextWidth);

        const auto contextFont = fonts.label (11.5f), rowFont = fonts.label (11.0f);
        const auto keycapFont = fonts.label (9.5f);

        std::vector<RowItem> gestureRow, goodForRow;
        for (const auto& g : tip.gestures)
        {
            RowItem item;
            item.icon = glyphFor (g.gesture);
            item.shiftKeycap = g.gesture == Tip::Gesture::fine;
            item.label = oneLine (gestureLabel (g), rowFont, dim);
            gestureRow.push_back (std::move (item));
        }

        if (! tip.goodFor.isEmpty())
        {
            RowItem lead;
            lead.label = oneLine ("Good for", rowFont, dim);
            goodForRow.push_back (std::move (lead));

            // Written lower case for the plain text's sentence; a keycap starts with a capital.
            for (const auto& t : tip.goodFor)
            {
                RowItem item;
                item.keycapText = oneLine (t.substring (0, 1).toUpperCase() + t.substring (1), keycapFont, ink);
                goodForRow.push_back (std::move (item));
            }
        }

        auto rowWidth = [] (const std::vector<RowItem>& row)
        {
            auto w = 0.0f;
            for (const auto& item : row)
                w += (w > 0.0f ? itemGap : 0.0f) + item.width();
            return w;
        };

        const auto choiceNameFont = fonts.legend (11.5f);
        std::vector<juce::TextLayout> choiceNames;
        auto nameColumn = 0.0f, longestChoice = 0.0f;
        for (const auto& c : tip.choices)
        {
            choiceNames.push_back (oneLine (c.name, choiceNameFont, ink));
            nameColumn = std::max (nameColumn, choiceNames.back().getWidth());
        }
        for (const auto& c : tip.choices)
            longestChoice = std::max (longestChoice, nameColumn + columnGap + oneLine (c.meaning, contextFont, dim).getWidth());

        // The last section: the manual's book, "Manual:" and the section's heading, F1 as a keycap at the right.
        const auto section = withManualLine ? tip.manualSection() : juce::String();
        const auto manualLabelFont = rowFont, manualSectionFont = fonts.legend (11.0f);
        const auto manualLead = juce::String ("Manual: ");
        std::optional<juce::TextLayout> f1;
        auto manualWidth = 0.0f;
        if (section.isNotEmpty())
        {
            f1 = oneLine ("F1", keycapFont, ink);
            manualWidth = iconSize + iconGap + juce::GlyphArrangement::getStringWidth (manualLabelFont, manualLead)
                          + juce::GlyphArrangement::getStringWidth (manualSectionFont, section) + itemGap
                          + std::ceil (f1->getWidth() + 2.0f * keycapPad + 2.0f);
        }

        // As wide as the widest section, up to the kit's 280: a wrapping one at its balanced width.
        auto width = std::max ({ headerWidth, description.has_value() ? description->getWidth() : 0.0f,
                                 rowWidth (gestureRow), rowWidth (goodForRow), longestChoice, manualWidth });
        if (tip.context.isNotEmpty())
            width = std::max (width, withoutOrphan (tip.context, contextFont, dim, maxTextWidth).getWidth());
        width = std::ceil (std::min (width, maxTextWidth));
        if (fixedWidth > 0.0f)
            width = std::floor (fixedWidth);

        auto y = padY;

        // A title that would run into the tag wraps in the room left of it.
        const auto titleRoom = width - card.tagInset - (tag.has_value() ? tagGap + tagWidth : 0.0f);
        if (title.has_value() && title->getWidth() > titleRoom)
            title = wrapped (tip.title, fonts.legend (13.0f), ink, std::max (titleRoom, 40.0f));

        if (title.has_value() || tag.has_value())
        {
            const auto titleAscent = title.has_value() ? firstAscent (*title) : 0.0f;
            const auto baseline = y + std::max (titleAscent, tag.has_value() ? firstAscent (*tag) : 0.0f);

            if (title.has_value())
            {
                const auto area = juce::Rectangle<float> (padX, baseline - titleAscent, title->getWidth() + 1.0f, title->getHeight());
                texts.push_back ({ std::move (*title), area });
            }

            if (tag.has_value())
            {
                const auto tagTop = baseline - firstAscent (*tag);
                const auto x = padX + width - card.tagInset - tag->getWidth();

                // The icon centres on the caps, which sit on the baseline.
                if (hasIcon)
                    icons.push_back ({ tip.icon == Tip::Icon::chip ? Glyph::chip : Glyph::reel,
                                       { x - iconGap - iconSize, baseline - 0.36f * 9.5f - iconSize * 0.5f } });

                const auto area = juce::Rectangle<float> (x, tagTop, tag->getWidth() + 1.0f, tag->getHeight());
                texts.push_back ({ std::move (*tag), area });
            }

            for (const auto& t : texts)
                y = std::max (y, t.area.getBottom());

            if (description.has_value() || tip.context.isNotEmpty() || ! gestureRow.empty() || ! goodForRow.empty() || ! tip.choices.empty())
                y += titleGap;
        }

        if (description.has_value())
        {
            const auto h = description->getHeight();
            texts.push_back ({ std::move (*description), { padX, y, width, h } });
            y += h;
        }

        auto hairline = [&]
        {
            y += sectionGap;
            hairlines.push_back ({ padX, std::round (y), width, 1.0f });
            y = std::round (y) + 1.0f + sectionGap;
        };

        if (tip.context.isNotEmpty())
        {
            hairline();
            auto tl = withoutOrphan (tip.context, contextFont, dim, width);
            const auto h = tl.getHeight();
            texts.push_back ({ std::move (tl), { padX, y, width, h } });
            y += h;
        }

        for (auto* row : { &gestureRow, &goodForRow })
        {
            if (row->empty())
                continue;

            hairline();
            y = flow (*row, y, width);
        }

        if (! tip.choices.empty())
        {
            hairline();

            for (size_t i = 0; i < tip.choices.size(); ++i)
            {
                auto meaning = wrapped (tip.choices[i].meaning, contextFont, dim, width - nameColumn - columnGap);
                const auto h = std::max (meaning.getHeight(), choiceNames[i].getHeight());
                const auto nameHeight = choiceNames[i].getHeight();
                texts.push_back ({ std::move (choiceNames[i]), { padX, y, nameColumn + 1.0f, nameHeight } });
                const auto meaningHeight = meaning.getHeight();
                texts.push_back ({ std::move (meaning), { padX + nameColumn + columnGap, y, width - nameColumn - columnGap, meaningHeight } });
                y += h + (i + 1 < tip.choices.size() ? choiceGap : 0.0f);
            }
        }

        if (f1.has_value())
        {
            hairline();
            const auto capWidth = std::ceil (f1->getWidth() + 2.0f * keycapPad + 2.0f);
            const auto lineHeight = std::max (iconSize, std::ceil (manualLabelFont.getHeight() * 1.2f));
            const auto centreY = y + lineHeight * 0.5f;
            icons.push_back ({ Glyph::book, { padX, centreY - iconSize * 0.5f } });

            // The heading gives way (an ellipsis) before the keycap does.
            const auto left = padX + iconSize + iconGap;
            const auto room = std::max (20.0f, width - (left - padX) - itemGap - capWidth);
            const auto sectionRoom = room - juce::GlyphArrangement::getStringWidth (manualLabelFont, manualLead);
            auto shown = section;
            const juce::String ellipsis (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
            while (shown.length() > 1 && juce::GlyphArrangement::getStringWidth (manualSectionFont, shown) > sectionRoom)
                shown = shown.dropLastCharacters (2).trimEnd() + ellipsis;
            juce::AttributedString line;
            line.setJustification (juce::Justification::topLeft);
            line.append (manualLead, manualLabelFont, dim);
            line.append (shown, manualSectionFont, ink);
            juce::TextLayout tl;
            tl.createLayout (line, room + 1.0f);
            const auto th = tl.getHeight();
            texts.push_back ({ std::move (tl), { left, centreY - th * 0.5f, room, th } });

            const auto cap = juce::Rectangle<float> (capWidth, keycapHeight)
                                 .withPosition (std::round (padX + width - capWidth), std::round (centreY - keycapHeight * 0.5f));
            keycaps.push_back (cap);
            const auto fw = f1->getWidth(), fh = f1->getHeight();
            texts.push_back ({ std::move (*f1), { cap.getX() + keycapPad + 1.0f, centreY - fh * 0.5f, fw + 1.0f, fh } });
            y += lineHeight;
        }

        size = { (int) (width + 2.0f * padX), (int) std::ceil (y + padY) };
    }

    /** Lays a row out left to right, wrapping at the width; returns the bottom. */
    float flow (std::vector<RowItem>& row, float top, float width)
    {
        auto lineHeight = iconSize;
        for (const auto& item : row)
            if (item.label.has_value())
                lineHeight = std::max (lineHeight, item.label->getHeight());

        auto x = 0.0f, y = top;
        for (auto& item : row)
        {
            const auto w = item.width();
            if (x > 0.0f && x + itemGap + w > width)
            {
                x = 0.0f;
                y += lineHeight + rowGap;
            }

            if (x > 0.0f)
                x += itemGap;

            const auto centreY = y + lineHeight * 0.5f;
            auto left = padX + x;

            if (item.icon.has_value())
            {
                if (item.shiftKeycap)
                {
                    const auto cap = juce::Rectangle<float> (RowItem::shiftKeycapWidth, keycapHeight)
                                         .withPosition (std::round (left), std::round (centreY - keycapHeight * 0.5f));
                    keycaps.push_back (cap);
                    icons.push_back ({ Glyph::shift, cap.getCentre() - juce::Point<float> (4.0f, 4.0f) });
                    left = cap.getRight();
                }
                else
                {
                    icons.push_back ({ *item.icon, { left, centreY - iconSize * 0.5f } });
                    left += iconSize;
                }
            }

            if (item.keycapText.has_value())
            {
                const auto tw = item.keycapText->getWidth(), th = item.keycapText->getHeight();
                const auto cap = juce::Rectangle<float> (std::ceil (tw + 2.0f * keycapPad + 2.0f), keycapHeight)
                                     .withPosition (std::round (left), std::round (centreY - keycapHeight * 0.5f));
                keycaps.push_back (cap);
                texts.push_back ({ std::move (*item.keycapText), { cap.getX() + keycapPad + 1.0f, centreY - th * 0.5f, tw + 1.0f, th } });
                left = cap.getRight();
            }

            if (item.label.has_value())
            {
                if (left > padX + x)
                    left += iconGap;

                const auto tw = item.label->getWidth(), th = item.label->getHeight();
                texts.push_back ({ std::move (*item.label), { left, centreY - th * 0.5f, tw + 1.0f, th } });
            }

            x += w;
        }

        return y + lineHeight;
    }

    bool plain = false;
    std::vector<PlacedText> texts;
    std::vector<PlacedIcon> icons;
    std::vector<juce::Rectangle<float>> hairlines, keycaps;
};

TipSections::TipSections (const Tip& tip, const Card& card)
    : layout (std::make_unique<KitLookAndFeel::TipLayout> (tip, *fonts, card))
{
}

TipSections::~TipSections() = default;

int TipSections::getHeight() const
{
    return layout->size.y - 2 * (int) padY;
}

void TipSections::draw (juce::Graphics& g, juce::Point<float> topLeft) const
{
    juce::Graphics::ScopedSaveState saved (g);
    g.addTransform (juce::AffineTransform::translation (topLeft.x - padX, topLeft.y - padY));
    layout->drawSections (g);
}

juce::PopupMenu::Options menuOptionsFor (juce::Component& target, int minimumWidth)
{
    auto options = juce::PopupMenu::Options().withTargetComponent (&target).withMinimumWidth (minimumWidth);

    if (auto* editor = target.findParentComponentOfClass<juce::AudioProcessorEditor>())
        options = options.withParentComponent (editor);

    return options;
}

KitLookAndFeel::~KitLookAndFeel() = default;

KitLookAndFeel::KitLookAndFeel()
{
    const auto& pal = Theme::palette();

    setColour (juce::PopupMenu::backgroundColourId, pal.headerTop);
    setColour (juce::PopupMenu::textColourId, pal.keyText);
    setColour (juce::PopupMenu::headerTextColourId, pal.headerLegendDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, pal.accent.withAlpha (0.18f));
    setColour (juce::PopupMenu::highlightedTextColourId, pal.keyTextActive);

    setColour (juce::TooltipWindow::backgroundColourId, pal.bubbleFill);
    setColour (juce::TooltipWindow::textColourId, pal.headerLegend);
    setColour (juce::TooltipWindow::outlineColourId, pal.bubbleEdge);

    setColour (juce::TextEditor::backgroundColourId, pal.displayGlass);
    setColour (juce::TextEditor::textColourId, pal.displayText);
    setColour (juce::TextEditor::highlightColourId, pal.accent.withAlpha (0.35f));
    setColour (juce::TextEditor::outlineColourId, juce::Colour (0x40ffffff));
    setColour (juce::TextEditor::focusedOutlineColourId, pal.accent);
    setColour (juce::CaretComponent::caretColourId, pal.accent);
}

juce::Typeface::Ptr KitLookAndFeel::getTypefaceForFont (const juce::Font& font)
{
    if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return fonts->getMedium();

    return LookAndFeel_V4::getTypefaceForFont (font);
}

juce::Font KitLookAndFeel::getPopupMenuFont()
{
    return fonts->label (14.0f);
}

void KitLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto& pal = Theme::palette();
    const auto area = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);

    g.setGradientFill (juce::ColourGradient (pal.headerTop.brighter (0.12f), 0.0f, 0.0f, pal.headerBottom, 0.0f, (float) height, false));
    g.fillRect (area);
    g.setColour (juce::Colour (0x26ffffff));
    g.drawRect (area, 1.0f);
    g.setColour (pal.accent.withAlpha (0.5f));
    g.fillRect (area.getX() + 1.0f, 0.0f, area.getWidth() - 2.0f, 1.5f);
}

void KitLookAndFeel::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight,
                                                     int& idealWidth, int& idealHeight)
{
    LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight, idealWidth, idealHeight);

    if (! isSeparator)
        idealHeight = juce::jmax (idealHeight, 26);

    idealWidth += 18;
}

void KitLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                             bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                             const juce::String& text, const juce::String& shortcutKeyText,
                                             const juce::Drawable*, const juce::Colour* textColour)
{
    const auto& pal = Theme::palette();
    auto r = area.toFloat();

    if (isSeparator)
    {
        const auto y = r.getCentreY();
        g.setColour (juce::Colour (0x80000000));
        g.drawHorizontalLine ((int) y, r.getX() + 10.0f, r.getRight() - 10.0f);
        g.setColour (juce::Colour (0x14ffffff));
        g.drawHorizontalLine ((int) y + 1, r.getX() + 10.0f, r.getRight() - 10.0f);
        return;
    }

    if (isHighlighted && isActive)
    {
        g.setColour (pal.accent.withAlpha (0.16f));
        g.fillRoundedRectangle (r.reduced (3.0f, 1.0f), 3.0f);
        g.setColour (pal.accent);
        g.fillRoundedRectangle (juce::Rectangle<float> (2.0f, r.getHeight() - 10.0f).withPosition (r.getX() + 3.0f, r.getY() + 5.0f), 1.0f);
    }

    auto ink = textColour != nullptr ? *textColour : pal.keyText;

    if (! isActive)
        ink = pal.headerLegendDim.withMultipliedAlpha (0.8f);
    else if (isHighlighted)
        ink = pal.keyTextActive;
    else if (isTicked)
        ink = pal.displayText;

    // Tick: a lit accent dot.
    auto tickArea = r.removeFromLeft (26.0f);

    if (isTicked)
    {
        const auto c = tickArea.getCentre().translated (2.0f, 0.0f);
        drawing::fillGlow (g, c, 9.0f, pal.accent, 0.6f);
        g.setColour (pal.accentCore);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (c));
    }

    if (hasSubMenu)
    {
        auto arrowArea = r.removeFromRight (18.0f);
        const auto c = arrowArea.getCentre();
        juce::Path arrow;
        arrow.startNewSubPath (c.x - 2.0f, c.y - 4.0f);
        arrow.lineTo (c.x + 2.0f, c.y);
        arrow.lineTo (c.x - 2.0f, c.y + 4.0f);
        g.setColour (ink.withMultipliedAlpha (0.8f));
        g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour (ink);
    g.setFont (getPopupMenuFont());
    g.drawFittedText (text, r.withTrimmedRight (8.0f).toNearestInt(), juce::Justification::centredLeft, 1);

    if (shortcutKeyText.isNotEmpty())
    {
        g.setColour (pal.headerLegendDim);
        g.setFont (fonts->label (12.0f));
        g.drawText (shortcutKeyText, r.withTrimmedRight (10.0f), juce::Justification::centredRight, true);
    }
}

void KitLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name)
{
    const auto& pal = Theme::palette();
    g.setColour (pal.headerLegendDim);
    g.setFont (drawing::tracked (fonts->legend (10.0f), 0.22f));
    g.drawText (name.toUpperCase(), area.toFloat().withTrimmedLeft (12.0f).withTrimmedTop (4.0f),
                juce::Justification::centredLeft, true);
}

const KitLookAndFeel::TipLayout& KitLookAndFeel::tipLayout (const juce::String& text)
{
    if (lastTip == nullptr || lastTip->text != text)
        lastTip = std::make_unique<TipLayout> (text, *fonts);

    return *lastTip;
}

juce::Rectangle<int> KitLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                            juce::Rectangle<int> parentArea)
{
    const auto size = tipLayout (tipText).size;
    const auto w = size.x, h = size.y;

    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6,
                                 w, h)
        .constrainedWithin (parentArea);
}

void KitLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    tipLayout (text).draw (g, width, height);
}

void KitLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height), 4.0f);
}

void KitLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    const auto focused = editor.hasKeyboardFocus (true) && ! editor.isReadOnly();
    g.setColour (editor.findColour (focused ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId));
    g.drawRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f), 4.0f, focused ? 1.4f : 1.0f);
}

} // namespace myzel::ui
