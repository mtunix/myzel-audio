#include "common/ui/ManualSectionView.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace myzel::ui
{

namespace
{
    constexpr float paragraphGap = 8.0f, itemGap = 3.0f, headingAbove = 12.0f, headingBelow = 4.0f, definitionGap = 2.0f;
    constexpr float indentStep = 14.0f, bulletColumn = 12.0f, numberGap = 5.0f;
    constexpr float cellPadX = 4.0f, cellPadY = 4.0f, columnGap = 12.0f, termGap = 12.0f;
    constexpr float codePad = 2.0f, italicShear = 0.18f, linkPadX = 3.0f;
    constexpr float shortColumn = 0.35f;   // of a table's width: a column this narrow is never wrapped to make room
    constexpr float minimumWidth = 24.0f;

    juce::String toJuce (const std::string& s)
    {
        return juce::String::fromUTF8 (s.data(), (int) s.size());
    }

    // The kit's mark for a link that leaves the plugin.
    juce::String withArrow (const juce::String& label)
    {
        return label + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x97"));
    }

    float advanceOf (const juce::GlyphArrangement& glyphs)
    {
        return glyphs.getNumGlyphs() == 0 ? 0.0f : glyphs.getBoundingBox (0, -1, true).getRight();
    }

    /** One line's pitch for a font, and where its baseline sits in it. */
    struct Metrics
    {
        float pitch = 16.0f, baseline = 12.0f;

        static Metrics of (const juce::Font& font, float pitch)
        {
            pitch = std::max (pitch, std::ceil (font.getHeight()));
            return { pitch, std::round ((pitch - font.getHeight()) * 0.5f + font.getAscent()) };
        }
    };

    /** The colours and faces a run of inline text takes. */
    struct Style
    {
        juce::Font base { juce::FontOptions {} }, strong { juce::FontOptions {} }, code { juce::FontOptions {} };
        juce::Colour plain, bold, codeInk;
        bool caps = false;
        bool chips = false;
    };

    juce::AffineTransform italicAround (float baseline)
    {
        return juce::AffineTransform::translation (0.0f, -baseline).sheared (-italicShear, 0.0f).translated (0.0f, baseline);
    }
}

struct ManualSectionView::Layout
{
    struct Text
    {
        juce::GlyphArrangement glyphs;
        juce::Colour colour;
        float baseline = 0.0f, top = 0.0f, bottom = 0.0f;
        bool italic = false;
    };

    struct Fill
    {
        juce::Rectangle<float> area;
        juce::Colour colour;
        float corner = 0.0f;
    };

    struct Marker
    {
        juce::Rectangle<float> area;
        bool dot = true;
    };

    int width = -1;
    float textWidth = 0.0f, height = 0.0f;
    bool scrollable = false;

    std::vector<Fill> fills;
    std::vector<Marker> markers;
    std::vector<Text> texts;
    std::vector<juce::Rectangle<float>> linkAreas;
    std::optional<juce::Rectangle<float>> highlight;
};

namespace
{
    using Layout = ManualSectionView::Layout;

    struct Fragment
    {
        juce::GlyphArrangement glyphs;   // at x = 0 on a baseline at 0
        float width = 0.0f, padLeft = 0.0f, padRight = 0.0f;
        juce::Colour colour;
        bool italic = false, code = false;
        int span = 0;

        float advance() const { return padLeft + width + padRight; }
    };

    struct Atom
    {
        std::vector<Fragment> parts;
        float gapBefore = 0.0f;
        bool hardBreak = false;

        float width() const
        {
            auto w = 0.0f;
            for (const auto& p : parts)
                w += p.advance();
            return w;
        }
    };

    /** Inline text shaped once: words between the places a line may break. */
    struct Prepared
    {
        std::vector<Atom> atoms;

        float natural() const
        {
            auto w = 0.0f, line = 0.0f;
            for (const auto& a : atoms)
            {
                line = a.hardBreak ? a.width() : line + a.gapBefore + a.width();
                w = std::max (w, line);
            }
            return w;
        }

        float longest() const
        {
            auto w = 0.0f;
            for (const auto& a : atoms)
                w = std::max (w, a.width());
            return w;
        }
    };

    class SpaceWidths
    {
    public:
        float of (const juce::Font& font)
        {
            const auto key = font.toString() + juce::String (font.getExtraKerningFactor());
            const auto it = widths.find (key);
            if (it != widths.end())
                return it->second;
            return widths[key] = juce::GlyphArrangement::getStringWidth (font, " ");
        }

    private:
        std::map<juce::String, float> widths;
    };

    Prepared prepare (const manual::Inline& spans, const Style& style, SpaceWidths& spaces)
    {
        Prepared p;

        auto spaceWidth = 0.0f;
        auto spacePending = false, hardBreak = false;
        auto newAtom = true;

        for (int s = 0; s < (int) spans.size(); ++s)
        {
            const auto& span = spans[(size_t) s];
            const auto font = span.code ? style.code : span.bold ? style.strong : style.base;
            const auto colour = span.code ? style.codeInk : span.bold ? style.bold : style.plain;
            auto text = toJuce (span.text);
            if (style.caps)
                text = text.toUpperCase();

            std::vector<std::pair<size_t, size_t>> fragmentsOfSpan;   // (atom, part)
            auto start = text.getCharPointer();
            for (auto c = start;; )
            {
                const auto ch = *c;
                if (ch == 0 || ch == ' ' || ch == '\n')
                {
                    if (c != start)
                    {
                        if (newAtom || p.atoms.empty())
                        {
                            p.atoms.push_back ({ {}, spaceWidth, hardBreak });
                            spaceWidth = 0.0f;
                            spacePending = false;
                            hardBreak = false;
                            newAtom = false;
                        }
                        Fragment f;
                        f.glyphs.addLineOfText (font, juce::String (start, c), 0.0f, 0.0f);
                        f.width = advanceOf (f.glyphs);
                        f.colour = colour;
                        f.italic = span.italic && ! span.code;
                        f.code = span.code;
                        f.span = s;
                        p.atoms.back().parts.push_back (std::move (f));
                        fragmentsOfSpan.emplace_back (p.atoms.size() - 1, p.atoms.back().parts.size() - 1);
                    }
                    if (ch == 0)
                        break;
                    if (ch == ' ')
                    {
                        // A run of spaces is one, as GitHub shows it, except in code.
                        if (span.code || ! spacePending)
                            spaceWidth += spaces.of (font);
                        spacePending = true;
                    }
                    else
                    {
                        hardBreak = true;
                        spaceWidth = 0.0f;
                    }
                    newAtom = true;
                    ++c;
                    start = c;
                    continue;
                }
                ++c;
            }

            if (! fragmentsOfSpan.empty())
            {
                auto& first = p.atoms[fragmentsOfSpan.front().first].parts[fragmentsOfSpan.front().second];
                auto& last = p.atoms[fragmentsOfSpan.back().first].parts[fragmentsOfSpan.back().second];
                if (span.code && style.chips)
                {
                    first.padLeft += codePad;
                    last.padRight += codePad;
                }
                // A slanted word leans over its right edge.
                if (span.italic && ! span.code)
                    last.padRight += 1.0f;
            }
        }
        return p;
    }

    /** Places prepared text in lines from `top`, wrapping at the width; returns the bottom. */
    class Flow
    {
    public:
        Flow (Layout& l, float x0In, float widthIn, float topIn, Metrics m, const juce::Font& codeFont, juce::Colour chipColour)
            : out (l), x0 (x0In), width (std::max (widthIn, 1.0f)), top (topIn), metrics (m), code (codeFont), chip (chipColour)
        {
        }

        float place (const Prepared& p)
        {
            for (size_t a = 0; a < p.atoms.size(); ++a)
            {
                const auto& atom = p.atoms[a];
                if (atom.hardBreak && a > 0)
                    newLine (false);

                auto gap = (x > 0.0f || ! softWrapped) ? atom.gapBefore : 0.0f;
                if (x > 0.0f && x + gap + atom.width() > width)
                {
                    newLine (true);
                    gap = 0.0f;
                }
                x += gap;

                for (const auto& part : atom.parts)
                    placeFragment (part);
            }
            return top + (float) (line + 1) * metrics.pitch;
        }

        float firstBaseline() const { return top + metrics.baseline; }

    private:
        Layout& out;
        const float x0, width, top;
        const Metrics metrics;
        const juce::Font code;
        const juce::Colour chip;

        float x = 0.0f;
        int line = 0;
        bool softWrapped = false;
        int lastLine = -1, lastSpan = -1;
        bool lastWasCode = false;

        float baseline() const { return top + (float) line * metrics.pitch + metrics.baseline; }

        void newLine (bool soft)
        {
            ++line;
            x = 0.0f;
            softWrapped = soft;
        }

        // place() already moved a word that fits on a line of its own: one that still does not fit is longer than a
        // line, and breaks between glyphs.
        void placeFragment (const Fragment& f)
        {
            if (x + f.advance() <= width || f.glyphs.getNumGlyphs() <= 1)
            {
                emit (f);
                return;
            }

            Fragment rest = f;
            while (rest.glyphs.getNumGlyphs() > 0)
            {
                const auto room = width - x - rest.padLeft;
                int k = 0;
                while (k < rest.glyphs.getNumGlyphs() && rest.glyphs.getGlyph (k).getRight() <= room)
                    ++k;
                if (k == rest.glyphs.getNumGlyphs())
                {
                    emit (rest);
                    return;
                }
                if (k == 0 && x > 0.0f)
                {
                    newLine (true);
                    continue;
                }
                k = std::max (k, 1);

                Fragment head = rest, tail = rest;
                head.glyphs.removeRangeOfGlyphs (k, -1);
                head.width = advanceOf (head.glyphs);
                head.padRight = 0.0f;
                tail.glyphs.removeRangeOfGlyphs (0, k);
                const auto shift = tail.glyphs.getGlyph (0).getLeft();
                tail.glyphs.moveRangeOfGlyphs (0, -1, -shift, 0.0f);
                tail.width = advanceOf (tail.glyphs);
                tail.padLeft = 0.0f;
                emit (head);
                newLine (true);
                rest = std::move (tail);
            }
        }

        void emit (const Fragment& f)
        {
            const auto b = baseline();
            const auto left = x0 + x;

            if (f.code && ! chip.isTransparent())
            {
                const auto chipTop = b - code.getAscent() - 1.0f, chipBottom = b + code.getDescent() + 1.0f;
                const auto chipRight = left + f.advance();
                if (lastWasCode && lastLine == line && lastSpan == f.span && ! out.fills.empty())
                    out.fills.back().area.setRight (chipRight);
                else
                    out.fills.push_back ({ { left, chipTop, f.advance(), chipBottom - chipTop }, chip, 3.0f });
            }

            auto glyphs = f.glyphs;
            glyphs.moveRangeOfGlyphs (0, -1, left + f.padLeft, b);

            auto& texts = out.texts;
            if (! texts.empty() && lastLine == line && texts.back().colour == f.colour && texts.back().italic == f.italic)
            {
                texts.back().glyphs.addGlyphArrangement (glyphs);
            }
            else
            {
                Layout::Text t;
                t.glyphs = std::move (glyphs);
                t.colour = f.colour;
                t.baseline = b;
                t.top = b - metrics.pitch;
                t.bottom = b + metrics.pitch;
                t.italic = f.italic;
                texts.push_back (std::move (t));
            }

            x += f.advance();
            lastLine = line;
            lastSpan = f.span;
            lastWasCode = f.code;
        }
    };
}

class ManualSectionView::LinkLine final : public juce::Button
{
public:
    LinkLine (ManualSectionView& ownerIn, const juce::String& label)
        : juce::Button (withArrow (label)), owner (ownerIn)
    {
        setTitle (label);
        setWantsKeyboardFocus (true);
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& look = owner.look;
        const auto area = getLocalBounds().toFloat();
        const auto m = Metrics::of (look.link, look.lineHeight);
        const auto baseline = std::round ((area.getHeight() - m.pitch) * 0.5f) + m.baseline;

        if (hasKeyboardFocus (false))
        {
            g.setColour (look.focus);
            g.drawRoundedRectangle (area.reduced (0.75f), 3.0f, 1.5f);
        }

        g.setColour (down ? look.accentInk.withMultipliedAlpha (0.8f) : look.accentInk);
        g.setFont (look.link);
        g.drawSingleLineText (getButtonText(), juce::roundToInt (linkPadX), juce::roundToInt (baseline));

        if (over)
            g.fillRect (linkPadX, baseline + 2.0f, area.getWidth() - 2.0f * linkPadX, 1.0f);
    }

    using juce::Button::clicked;

    void clicked() override
    {
        if (owner.onOpenFullManual != nullptr)
            owner.onOpenFullManual();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.isKeyCode (juce::KeyPress::returnKey) || key.isKeyCode (juce::KeyPress::spaceKey))
        {
            clicked();
            return true;
        }
        return juce::Button::keyPressed (key);
    }

    void focusGained (FocusChangeType) override
    {
        owner.scrollToShow (contentArea);
        repaint();
    }

    void focusLost (FocusChangeType) override { repaint(); }

    juce::Rectangle<int> contentArea;

private:
    ManualSectionView& owner;
};

class ManualSectionView::Accessibility final : public juce::AccessibilityHandler
{
public:
    explicit Accessibility (ManualSectionView& v)
        : juce::AccessibilityHandler (v, juce::AccessibilityRole::staticText, {},
                                      Interfaces { std::unique_ptr<juce::AccessibilityTextInterface> (std::make_unique<Text> (v)) })
    {
    }

private:
    class Text final : public juce::AccessibilityTextInterface
    {
    public:
        explicit Text (ManualSectionView& v) : view (v) {}

        bool isDisplayingProtectedText() const override { return false; }
        bool isReadOnly() const override { return true; }
        int getTotalNumCharacters() const override { return view.plain.length(); }
        juce::Range<int> getSelection() const override { return {}; }
        void setSelection (juce::Range<int>) override {}
        int getTextInsertionOffset() const override { return 0; }
        juce::String getText (juce::Range<int> r) const override { return view.plain.substring (r.getStart(), r.getEnd()); }
        void setText (const juce::String&) override {}
        juce::RectangleList<int> getTextBounds (juce::Range<int>) const override { return { view.getScreenBounds() }; }
        int getOffsetAtPoint (juce::Point<int>) const override { return 0; }

    private:
        ManualSectionView& view;
    };
};

ManualLook ManualLook::family (const Palette& pal, std::optional<juce::Font> codeFont)
{
    juce::SharedResourcePointer<Fonts> fonts;
    ManualLook l;
    l.ground = pal.bubbleFill;
    l.text = pal.headerLegend;
    l.ink = pal.headerLegend;
    // The dim ink where it reads as small text on the bubble; else lifted toward the legend until it does.
    l.dim = pal.headerLegendDim;
    for (int step = 1; step <= 20 && contrast (l.dim, l.ground.withAlpha (1.0f)) < 4.5; ++step)
        l.dim = pal.headerLegendDim.interpolatedWith (pal.headerLegend, (float) step / 20.0f);
    l.accentInk = pal.accent;
    l.selectedTint = pal.accent.withAlpha (0.16f);
    l.hairline = juce::Colours::white.withAlpha (0.11f);
    l.codeFill = juce::Colours::white.withAlpha (0.07f);
    l.scrollThumb = pal.headerLegendDim.withAlpha (0.55f);
    l.focus = pal.focusOnDark;

    l.body = fonts->label (11.5f);
    l.bold = fonts->legend (11.5f);
    l.code = codeFont.value_or (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::plain)));
    l.heading = fonts->legend (12.0f);
    l.label = fonts->legend (9.5f).withExtraKerningFactor (0.08f);
    l.link = fonts->label (11.5f);
    l.lineHeight = 15.0f;
    return l;
}

double ManualLook::contrast (juce::Colour a, juce::Colour b)
{
    const auto luminance = [] (juce::Colour c)
    {
        const auto channel = [] (juce::uint8 v)
        {
            const auto x = (double) v / 255.0;
            return x <= 0.03928 ? x / 12.92 : std::pow ((x + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel (c.getRed()) + 0.7152 * channel (c.getGreen()) + 0.0722 * channel (c.getBlue());
    };
    const auto la = luminance (a), lb = luminance (b);
    return (std::max (la, lb) + 0.05) / (std::min (la, lb) + 0.05);
}

std::vector<ManualLook::ContrastPair> ManualLook::contrastPairs() const
{
    constexpr double small = 4.5, mark = 3.0;
    const auto card = ground.withAlpha (1.0f);
    const auto tint = card.overlaidWith (selectedTint);
    const auto chip = card.overlaidWith (codeFill);
    return {
        { "body text on the card", text, card, small },
        { "bold, code and headings on the card", ink, card, small },
        { "table headers, terms and numbers on the card", dim, card, small },
        { "the full manual's line on the card", accentInk, card, small },
        { "code on its chip", ink, chip, small },
        { "body text on the marked row", text, tint, small },
        { "bold on the marked row", ink, tint, small },
        { "the marked row's name", accentInk, tint, small },
        { "code on its chip in the marked row", ink, tint.overlaidWith (codeFill), small },
        { "the focus ring on the card", focus, card, mark },
    };
}

ManualSectionView::ManualSectionView (ManualLook lookIn)
    : look (std::move (lookIn))
{
    setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (false);
}

ManualSectionView::~ManualSectionView() = default;

void ManualSectionView::setLook (ManualLook newLook)
{
    look = std::move (newLook);
    relayOut();
}

void ManualSectionView::setSection (std::string_view markdown)
{
    setBlocks (manual::parseBlocks (markdown));
}

void ManualSectionView::setRow (const manual::TableRow& row)
{
    setBlocks (manual::rowBlocks (row));
}

void ManualSectionView::setBlocks (std::vector<manual::Block> newBlocks)
{
    blocks = std::move (newBlocks);
    contentChanged();
}

void ManualSectionView::setHighlightedRow (const juce::String& rowName)
{
    if (rowName == highlighted)
        return;
    highlighted = rowName;
    revealHighlight = true;
    relayOut();
}

void ManualSectionView::setMaximumHeight (int h)
{
    if (h == maxHeight)
        return;
    maxHeight = std::max (0, h);
    relayOut();
}

void ManualSectionView::relayOut()
{
    layout.reset();
    measured.reset();
    resized();
    repaint();
}

void ManualSectionView::contentChanged()
{
    plain = toJuce (manual::plainTextOf (blocks));
    layout.reset();
    measured.reset();
    scroll = 0;
    revealHighlight = true;

    links.clear();
    for (const auto& b : blocks)
        if (b.kind == manual::Block::Kind::fullManual)
        {
            links.push_back (std::make_unique<LinkLine> (*this, toJuce (b.linkText())));
            addAndMakeVisible (*links.back());
        }

    resized();
    repaint();
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent (juce::AccessibilityEvent::textChanged);
}

std::vector<juce::Button*> ManualSectionView::getFullManualLines()
{
    std::vector<juce::Button*> out;
    for (auto& l : links)
        out.push_back (l.get());
    return out;
}

int ManualSectionView::contentHeightForWidth (int width)
{
    return (int) std::ceil (layoutFor (width).height);
}

int ManualSectionView::heightForWidth (int width)
{
    return std::min (contentHeightForWidth (width), maxHeight);
}

bool ManualSectionView::isScrollable() const noexcept
{
    return layout != nullptr && layout->scrollable;
}

int ManualSectionView::getMaxScrollPosition() const noexcept
{
    if (layout == nullptr)
        return 0;
    return std::max (0, (int) std::ceil (layout->height) - getHeight());
}

void ManualSectionView::setScrollPosition (int position)
{
    const auto clamped = juce::jlimit (0, getMaxScrollPosition(), position);
    if (clamped == scroll)
        return;
    scroll = clamped;
    placeLinks();
    repaint();
}

bool ManualSectionView::showsFade() const noexcept
{
    return isScrollable() && scroll < getMaxScrollPosition();
}

std::optional<juce::Rectangle<float>> ManualSectionView::getHighlightedRowArea() const
{
    return layout != nullptr ? layout->highlight : std::nullopt;
}

void ManualSectionView::resized()
{
    if (getWidth() > 0 && (layout == nullptr || layout->width != getWidth()))
    {
        if (measured != nullptr && measured->width == getWidth())
            layout = std::move (measured);
        else
            layout = build (getWidth());
    }
    setWantsKeyboardFocus (isScrollable());
    scroll = juce::jlimit (0, getMaxScrollPosition(), scroll);
    revealHighlightedRow();
    placeLinks();
}

const ManualSectionView::Layout& ManualSectionView::layoutFor (int width)
{
    if (layout != nullptr && layout->width == width)
        return *layout;
    if (measured == nullptr || measured->width != width)
        measured = build (width);
    return *measured;
}

void ManualSectionView::revealHighlightedRow()
{
    if (! revealHighlight || layout == nullptr || getHeight() <= 0)
        return;
    revealHighlight = false;
    if (! layout->highlight)
        return;

    // The line before it stays in view, whole, above the row's divider and padding.
    const auto area = layout->highlight->toNearestInt();
    if (area.getY() < scroll || area.getBottom() > scroll + getHeight())
        scroll = juce::jlimit (0, getMaxScrollPosition(), area.getY() - juce::roundToInt (look.lineHeight * 1.5f));
}

std::unique_ptr<ManualSectionView::Layout> ManualSectionView::build (int width)
{
    ++layoutCount;
    SpaceWidths spaces;

    const auto layOutAt = [&] (float textWidth)
    {
        auto l = std::make_unique<Layout>();
        l->width = width;
        l->textWidth = textWidth;

        const Style body { look.body, look.bold, look.code, look.text, look.ink, look.ink, false, true };
        const auto bodyMetrics = Metrics::of (look.body, look.lineHeight);

        // One term column for every definition.
        auto termWidth = 0.0f;
        for (const auto& b : blocks)
            if (b.kind == manual::Block::Kind::definition && ! b.term.empty())
                termWidth = std::max (termWidth, juce::GlyphArrangement::getStringWidth (look.label, toJuce (b.term).toUpperCase()) + termGap);

        auto y = 0.0f;
        auto highlightFound = false;
        const manual::Block* previous = nullptr;

        for (const auto& b : blocks)
        {
            using K = manual::Block::Kind;
            if (previous != nullptr)
            {
                if (b.kind == K::heading)
                    y += headingAbove;
                else if (previous->kind == K::heading)
                    y += headingBelow;
                else if (b.kind == K::item && previous->kind == K::item)
                    y += itemGap;
                else if (b.kind == K::definition && previous->kind == K::definition)
                    y += definitionGap;
                else
                    y += paragraphGap;
            }
            previous = &b;

            switch (b.kind)
            {
                case K::paragraph:
                {
                    const auto x0 = b.depth == 0 ? 0.0f : (float) (b.depth - 1) * indentStep + bulletColumn;
                    Flow flow (*l, x0, textWidth - x0, y, bodyMetrics, look.code, look.codeFill);
                    y = flow.place (prepare (b.text, body, spaces));
                    break;
                }
                case K::heading:
                {
                    const Style style { look.heading, look.heading, look.code, look.ink, look.ink, look.ink, false, true };
                    Flow flow (*l, 0.0f, textWidth, y, Metrics::of (look.heading, std::ceil (look.heading.getHeight() * 1.3f)), look.code, look.codeFill);
                    y = flow.place (prepare (b.text, style, spaces));
                    break;
                }
                case K::item:
                {
                    const auto indent = (float) b.depth * indentStep;
                    auto column = bulletColumn;
                    juce::GlyphArrangement number;
                    if (! b.marker.empty())
                    {
                        number.addLineOfText (look.body, toJuce (b.marker), 0.0f, 0.0f);
                        column = std::max (column, advanceOf (number) + numberGap);
                    }

                    Flow flow (*l, indent + column, textWidth - indent - column, y, bodyMetrics, look.code, look.codeFill);
                    const auto baseline = flow.firstBaseline();
                    y = flow.place (prepare (b.text, body, spaces));

                    if (b.marker.empty())
                    {
                        // A dot on the first line's lower-case height; a dash one level in.
                        const auto centreY = baseline - look.body.getAscent() * 0.36f;
                        if (b.depth == 0)
                            l->markers.push_back ({ { indent + 2.0f, centreY - 1.75f, 3.5f, 3.5f }, true });
                        else
                            l->markers.push_back ({ { indent + 1.5f, std::round (centreY - 0.5f), 5.0f, 1.0f }, false });
                    }
                    else
                    {
                        number.moveRangeOfGlyphs (0, -1, indent, baseline);
                        Layout::Text t;
                        t.glyphs = std::move (number);
                        t.colour = look.dim;
                        t.baseline = baseline;
                        t.top = baseline - bodyMetrics.pitch;
                        t.bottom = baseline + bodyMetrics.pitch;
                        l->texts.push_back (std::move (t));
                    }
                    break;
                }
                case K::definition:
                {
                    Flow flow (*l, termWidth, textWidth - termWidth, y, bodyMetrics, look.code, look.codeFill);
                    const auto baseline = flow.firstBaseline();
                    y = flow.place (prepare (b.text, body, spaces));

                    if (! b.term.empty())
                    {
                        Layout::Text t;
                        t.glyphs.addLineOfText (look.label, toJuce (b.term).toUpperCase(), 0.0f, baseline);
                        t.colour = look.dim;
                        t.baseline = baseline;
                        t.top = baseline - bodyMetrics.pitch;
                        t.bottom = baseline + bodyMetrics.pitch;
                        l->texts.push_back (std::move (t));
                    }
                    break;
                }
                case K::table:
                {
                    const auto columns = b.rows.empty() ? (size_t) 0 : b.rows.front().size();
                    if (columns == 0)
                        break;

                    const Style header { look.label, look.label, look.label, look.dim, look.dim, look.dim, true, false };
                    std::vector<std::vector<Prepared>> cells;
                    std::optional<size_t> marked;
                    for (size_t r = 0; r < b.rows.size(); ++r)
                    {
                        if (r > 0 && ! marked && ! highlightFound && highlighted.isNotEmpty()
                            && manual::rowNamed (b.rows[r].front().markdown, highlighted.toStdString()))
                            marked = r;

                        std::vector<Prepared> row;
                        for (size_t c = 0; c < columns; ++c)
                        {
                            auto style = r == 0 ? header : body;
                            if (marked == r && c == 0)
                            {
                                // The name in the accent's ink; a cell with no bold name is all name.
                                style.bold = look.accentInk;
                                const auto& spans = b.rows[r][c].text;
                                if (std::none_of (spans.begin(), spans.end(), [] (const manual::Span& s) { return s.bold; }))
                                    style.plain = look.accentInk;
                            }
                            row.push_back (prepare (b.rows[r][c].text, style, spaces));
                        }
                        cells.push_back (std::move (row));
                    }
                    if (marked)
                        highlightFound = true;

                    // Columns at their natural widths where they all fit, the last taking the rest. Else a short
                    // column (a name, a range) keeps its width, and the others keep their longest word and share
                    // what is left by how much more they would like.
                    const auto inner = std::max (1.0f, textWidth - 2.0f * cellPadX - columnGap * (float) (columns - 1));
                    std::vector<float> natural (columns, 0.0f), least (columns, 0.0f), widths (columns, 0.0f);
                    for (const auto& row : cells)
                        for (size_t c = 0; c < columns; ++c)
                        {
                            natural[c] = std::max (natural[c], std::ceil (row[c].natural()));
                            least[c] = std::max (least[c], std::min (std::ceil (row[c].longest()), inner * 0.5f));
                        }

                    const auto total = [] (const std::vector<float>& v) { return std::accumulate (v.begin(), v.end(), 0.0f); };
                    if (total (natural) <= inner)
                    {
                        widths = natural;
                        widths.back() += inner - total (natural);
                    }
                    else
                    {
                        std::vector<bool> fixed (columns, false);
                        auto room = inner;
                        for (size_t c = 0; c + 1 < columns; ++c)
                            if (natural[c] <= inner * shortColumn)
                            {
                                fixed[c] = true;
                                widths[c] = natural[c];
                                room -= natural[c];
                            }

                        auto leastTotal = 0.0f, flexTotal = 0.0f;
                        for (size_t c = 0; c < columns; ++c)
                            if (! fixed[c])
                            {
                                leastTotal += least[c];
                                flexTotal += natural[c] - least[c];
                            }

                        for (size_t c = 0; c < columns; ++c)
                        {
                            if (fixed[c])
                                continue;
                            if (leastTotal >= room)
                                widths[c] = room * least[c] / std::max (leastTotal, 1.0f);
                            else
                                widths[c] = least[c] + (room - leastTotal) * (flexTotal > 0.0f ? (natural[c] - least[c]) / flexTotal : 0.0f);
                        }
                    }

                    const auto headerMetrics = Metrics::of (look.label, std::ceil (look.label.getHeight() * 1.3f));
                    for (size_t r = 0; r < cells.size(); ++r)
                    {
                        if (r > 0)
                        {
                            l->fills.push_back ({ { 0.0f, y, textWidth, 1.0f }, look.hairline, 0.0f });
                            y += 1.0f;
                        }

                        const auto rowTop = y;
                        auto bottom = rowTop;
                        auto x = cellPadX;
                        for (size_t c = 0; c < columns; ++c)
                        {
                            Flow flow (*l, x, widths[c], rowTop + cellPadY, r == 0 ? headerMetrics : bodyMetrics, look.code, look.codeFill);
                            bottom = std::max (bottom, flow.place (cells[r][c]));
                            x += widths[c] + columnGap;
                        }
                        y = bottom + cellPadY;

                        if (marked == r)
                        {
                            const juce::Rectangle<float> area (0.0f, rowTop, textWidth, y - rowTop);
                            l->highlight = area;
                            // Under the row's text, which was laid out first.
                            l->fills.insert (l->fills.begin(), { area, look.selectedTint, 3.0f });
                        }
                    }
                    break;
                }
                case K::fullManual:
                {
                    const auto text = withArrow (toJuce (b.linkText()));
                    const auto w = juce::GlyphArrangement::getStringWidth (look.link, text) + 2.0f * linkPadX;
                    const auto h = Metrics::of (look.link, look.lineHeight).pitch + 4.0f;
                    // The button's own padding holds its focus ring, inside the view, which clips its children.
                    l->linkAreas.push_back ({ 0.0f, y, std::ceil (w), h });
                    y += h;
                    break;
                }
            }
        }

        l->height = std::ceil (y);
        l->scrollable = l->height > (float) maxHeight;
        return l;
    };

    const auto full = std::max ((float) width, minimumWidth);
    auto l = layOutAt (full);
    // A scroll bar takes its room from the text: lay it out again, narrower, once.
    if (l->scrollable)
        l = layOutAt (std::max (full - scrollBarWidth - scrollBarGap, minimumWidth));
    return l;
}

void ManualSectionView::placeLinks()
{
    if (layout == nullptr)
        return;
    for (size_t i = 0; i < links.size() && i < layout->linkAreas.size(); ++i)
    {
        links[i]->contentArea = layout->linkAreas[i].toNearestInt();
        links[i]->setBounds (links[i]->contentArea.translated (0, -scroll));
    }
}

void ManualSectionView::scrollToShow (juce::Rectangle<int> area)
{
    if (area.getY() < scroll)
        setScrollPosition (area.getY());
    else if (area.getBottom() > scroll + getHeight())
        setScrollPosition (area.getBottom() - getHeight());
}

juce::Rectangle<float> ManualSectionView::thumbArea() const
{
    const auto track = getLocalBounds().toFloat().removeFromRight (scrollBarWidth).reduced (0.0f, 2.0f);
    const auto content = layout != nullptr ? std::max (layout->height, 1.0f) : 1.0f;
    const auto h = std::min (track.getHeight(), std::max (18.0f, track.getHeight() * (float) getHeight() / content));
    const auto range = std::max (1, getMaxScrollPosition());
    return track.withHeight (h).withY (track.getY() + (track.getHeight() - h) * (float) scroll / (float) range);
}

void ManualSectionView::paint (juce::Graphics& g)
{
    if (layout == nullptr)
        return;

    const auto top = (float) scroll, bottom = (float) (scroll + getHeight());
    g.setOrigin ({ 0, -scroll });

    for (const auto& f : layout->fills)
        if (f.area.getBottom() >= top && f.area.getY() <= bottom)
        {
            g.setColour (f.colour);
            if (f.corner > 0.0f)
                g.fillRoundedRectangle (f.area, f.corner);
            else
                g.fillRect (f.area);
        }

    g.setColour (look.dim);
    for (const auto& m : layout->markers)
        if (m.dot)
            g.fillEllipse (m.area);
        else
            g.fillRect (m.area);

    for (const auto& t : layout->texts)
        if (t.bottom >= top && t.top <= bottom)
        {
            g.setColour (t.colour);
            t.glyphs.draw (g, t.italic ? italicAround (t.baseline) : juce::AffineTransform());
        }
}

void ManualSectionView::paintOverChildren (juce::Graphics& g)
{
    if (! isScrollable())
        return;

    if (showsFade())
    {
        const auto area = getLocalBounds().toFloat().removeFromBottom (std::min (fadeHeight, (float) getHeight() / 3.0f));
        g.setGradientFill (juce::ColourGradient::vertical (look.ground.withAlpha (0.0f), area.getY(), look.ground, area.getBottom()));
        g.fillRect (area);
    }
    // Covers the cut-off line above the first one shown.
    if (showsTopFade())
    {
        const auto area = getLocalBounds().toFloat().removeFromTop (std::min (topFadeHeight, (float) getHeight() / 6.0f));
        g.setGradientFill (juce::ColourGradient::vertical (look.ground, area.getY(), look.ground.withAlpha (0.0f), area.getBottom()));
        g.fillRect (area);
    }

    g.setColour (hasKeyboardFocus (false) ? look.focus : look.scrollThumb);
    g.fillRoundedRectangle (thumbArea(), scrollBarWidth * 0.5f);
}

void ManualSectionView::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    if (! isScrollable())
        return;
    dragStartScroll = scroll;
    drag = e.position.x >= (float) getWidth() - scrollBarWidth - scrollBarGap ? Drag::thumb : Drag::content;
}

void ManualSectionView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::content)
        setScrollPosition (dragStartScroll - e.getDistanceFromDragStartY());
    else if (drag == Drag::thumb)
    {
        const auto travel = std::max (1.0f, (float) getHeight() - 4.0f - thumbArea().getHeight());
        setScrollPosition (dragStartScroll + juce::roundToInt ((float) e.getDistanceFromDragStartY() * (float) getMaxScrollPosition() / travel));
    }
}

void ManualSectionView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! isScrollable() || juce::exactlyEqual (wheel.deltaY, 0.0f))
    {
        juce::Component::mouseWheelMove (e, wheel);
        return;
    }
    // As JUCE's Viewport steps: a notch moves about a line and a half, never less than a pixel.
    auto distance = -wheel.deltaY * 14.0f * look.lineHeight;
    distance = distance < 0.0f ? std::min (distance, -1.0f) : std::max (distance, 1.0f);
    setScrollPosition (scroll + juce::roundToInt (distance));
}

bool ManualSectionView::keyPressed (const juce::KeyPress& key)
{
    if (! isScrollable())
        return false;

    const auto line = juce::roundToInt (look.lineHeight), page = std::max (line, getHeight() - line);
    const auto code = key.getKeyCode();
    if (code == juce::KeyPress::upKey)
        setScrollPosition (scroll - line);
    else if (code == juce::KeyPress::downKey)
        setScrollPosition (scroll + line);
    else if (code == juce::KeyPress::pageUpKey)
        setScrollPosition (scroll - page);
    else if (code == juce::KeyPress::pageDownKey)
        setScrollPosition (scroll + page);
    else if (code == juce::KeyPress::homeKey)
        setScrollPosition (0);
    else if (code == juce::KeyPress::endKey)
        setScrollPosition (getMaxScrollPosition());
    else
        return false;
    return true;
}

void ManualSectionView::focusGained (FocusChangeType)
{
    repaint();
}

void ManualSectionView::focusLost (FocusChangeType)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> ManualSectionView::createAccessibilityHandler()
{
    return std::make_unique<Accessibility> (*this);
}

} // namespace myzel::ui
