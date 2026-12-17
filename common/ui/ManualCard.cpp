#include "common/ui/ManualCard.h"

#include <cmath>

namespace myzel::ui
{

namespace
{
    constexpr int sentenceGap = 4, hairlineGap = 10, fromGap = 6, footerGap = 10, linkGap = 12, compactGap = 8;
    constexpr float minSectionLines = 1.5f;    // a line whole and the next under the fade: there is more
    constexpr float keycapGap = 6.0f, labelGap = 8.0f;

    juce::String utf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
    juce::String toJuce (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

    float widthOf (const juce::Font& f, const juce::String& s)
    {
        return juce::GlyphArrangement::getStringWidth (f, s);
    }

    juce::String fitted (const juce::String& s, const juce::Font& f, float width)
    {
        if (widthOf (f, s) <= width)
            return s;
        const auto ellipsis = utf8 ("\xe2\x80\xa6");
        auto n = s.length();
        while (n > 1 && widthOf (f, s.substring (0, n).trimEnd() + ellipsis) > width)
            --n;
        return s.substring (0, n).trimEnd() + ellipsis;
    }
}

//==============================================================================
namespace cardPlacement
{
    int widthFor (int preferred, int windowWidth)
    {
        return std::max (0, std::min (preferred, windowWidth - 2 * margin));
    }

    int maxHeightFor (int windowHeight)
    {
        return (int) std::floor (0.6 * windowHeight);
    }

    juce::Rectangle<int> place (juce::Rectangle<int> window, juce::Rectangle<int> control, int width, int height,
                                int minHeight, Axis axis)
    {
        const auto area = window.reduced (margin);
        width = std::min (width, area.getWidth());
        height = std::min (height, area.getHeight());
        minHeight = std::min (minHeight, height);
        // A pointer's spot off the window (a test, a drag outside) still places the card inside it.
        control = control.constrainedWithin (window);

        const auto clampX = [&] (int x)
        {
            return juce::jlimit (area.getX(), std::max (area.getX(), area.getRight() - width), x);
        };
        const auto clampY = [&] (int y, int h)
        {
            return juce::jlimit (area.getY(), std::max (area.getY(), area.getBottom() - h), y);
        };

        if (axis == Axis::horizontal)
        {
            const auto right = area.getRight() - (control.getRight() + gap), left = control.getX() - gap - area.getX();
            if (right >= width || left >= width)
            {
                const auto x = right >= width ? control.getRight() + gap : control.getX() - gap - width;
                return { x, clampY (control.getCentreY() - height / 2, height), width, height };
            }
            // Too narrow beside it: above or below, as the workbench's.
        }

        const auto above = control.getY() - gap - area.getY(), below = area.getBottom() - (control.getBottom() + gap);
        const auto x = clampX (control.getCentreX() - width / 2);

        if (height <= above)
            return { x, control.getY() - gap - height, width, height };
        if (height <= below)
            return { x, control.getBottom() + gap, width, height };

        // Neither side holds it whole: the roomier one, as tall as it is, if it holds minHeight; the content scrolls.
        const auto upward = above >= below;
        const auto room = std::max (above, below);
        if (room >= minHeight)
            return upward ? juce::Rectangle<int> { x, control.getY() - gap - room, width, room }
                          : juce::Rectangle<int> { x, control.getBottom() + gap, width, room };

        // No side holds even that: the roomier side at minHeight, moved into the window, over the control's edge.
        const auto y = upward ? control.getY() - gap - minHeight : control.getBottom() + gap;
        return { x, clampY (y, minHeight), width, minHeight };
    }
}

//==============================================================================
float keycapWidth (const juce::Font& font, const juce::String& key, float height)
{
    return std::max (height + 3.0f, std::ceil (widthOf (font, key)) + 8.0f);
}

void drawKeycap (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& key, const juce::Font& font,
                 juce::Colour fill, juce::Colour edge, juce::Colour ink, float height)
{
    const auto box = juce::Rectangle<float> (keycapWidth (font, key, height), height).withCentre (area.getCentre());
    const auto snapped = juce::Rectangle<float> (std::round (box.getX()) + 0.5f, std::round (box.getY()) + 0.5f,
                                                 std::round (box.getWidth()) - 1.0f,
                                                 std::round (box.getHeight()) - 1.0f);
    g.setColour (fill);
    g.fillRoundedRectangle (snapped, 3.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (snapped, 3.0f, 1.0f);
    g.setColour (ink);
    g.setFont (font);
    g.drawText (key, snapped.translated (0.0f, -0.5f), juce::Justification::centred, false);
}

//==============================================================================
std::vector<ManualLook::ContrastPair> ManualCard::Look::contrastPairs() const
{
    return {
        { "the card's title", title, fill, 4.5 },
        { "the card's sentence", text, fill, 4.5 },
        { "the card's labels and value", dim, fill, 4.5 },
        { "the card's links", link, fill, 4.5 },
        { "the F1 keycap's name", keycapText, keycapFill, 4.5 },
        { "the card's focus ring", focus, fill, 3.0 },
    };
}

//==============================================================================
/** A link of the card: a See also section, Full manual ↗ (with its keycap) or the ×. */
class ManualCard::Link final : public juce::Button
{
public:
    enum class Kind { seeAlso, fullManual, close };

    Link (ManualCard& o, Kind k, const juce::String& label, std::string target = {})
        : juce::Button (label), owner (o), kind (k), anchor (std::move (target))
    {
        setWantsKeyboardFocus (true);
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (kind == Kind::close        ? juce::String ("Close")
                  : kind == Kind::fullManual ? juce::String ("Full manual")
                                             : label);
        setTooltip (kind == Kind::fullManual ? juce::String ("Opens the manual in your browser (F1)") : juce::String());
    }

    int idealWidth() const
    {
        const auto& l = owner.look;
        if (kind == Kind::close)
            return l.closeSize;
        auto w = std::ceil (widthOf (l.linkFont, getButtonText())) + 4.0f;
        if (kind == Kind::fullManual)
            w += keycapGap + keycapWidth (l.keycapFont, "F1", l.keycapHeight);
        return (int) w;
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& l = owner.look;
        auto area = getLocalBounds().toFloat();

        if (kind == Kind::close)
        {
            if (over || down)
            {
                g.setColour (l.hover);
                g.fillRoundedRectangle (area, 4.0f);
            }
            const auto c = area.getCentre();
            constexpr float r = 3.5f;
            g.setColour (over ? l.title : l.dim);
            g.drawLine (c.x - r, c.y - r, c.x + r, c.y + r, 1.3f);
            g.drawLine (c.x - r, c.y + r, c.x + r, c.y - r, 1.3f);
        }
        else
        {
            if (kind == Kind::fullManual)
            {
                const auto cap = area.removeFromRight (keycapWidth (l.keycapFont, "F1", l.keycapHeight));
                drawKeycap (g, cap, "F1", l.keycapFont, l.keycapFill, l.keycapEdge, l.keycapText, l.keycapHeight);
                area.removeFromRight (keycapGap);
            }

            g.setColour (down ? l.link.withMultipliedAlpha (0.8f) : l.link);
            g.setFont (l.linkFont);
            const auto baseline = std::round (area.getCentreY() + l.linkFont.getAscent() * 0.5f - 1.0f);
            g.drawSingleLineText (getButtonText(), (int) area.getX() + 2, (int) baseline);
            if (over)
            {
                const auto underline = std::ceil (widthOf (l.linkFont, getButtonText()));
                g.fillRect (area.getX() + 2.0f, baseline + 2.0f, underline, 1.0f);
            }
        }

        if (hasKeyboardFocus (false))
        {
            g.setColour (l.focus);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f), 3.0f, 1.5f);
        }
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.isKeyCode (juce::KeyPress::returnKey) || key.isKeyCode (juce::KeyPress::spaceKey))
        {
            triggerClick();
            return true;
        }
        return juce::Button::keyPressed (key);
    }

    void clicked() override
    {
        switch (kind)
        {
            case Kind::seeAlso:    owner.showSection (anchor); break;
            case Kind::fullManual: owner.openFullManual(); break;
            case Kind::close:      if (owner.onClose != nullptr) owner.onClose(); break;
        }
    }

    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }

    const std::string& target() const noexcept { return anchor; }

private:
    ManualCard& owner;
    const Kind kind;
    const std::string anchor;
};

//==============================================================================
ManualCard::ManualCard (Look l)
    : look (std::move (l)), section (look.section)
{
    setVisible (false);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setAlwaysOnTop (false);

    addAndMakeVisible (section);
    section.onOpenFullManual = [this] { openFullManual(); };

    fullManual = std::make_unique<Link> (*this, Link::Kind::fullManual, utf8 ("Full manual \xe2\x86\x97"));
    close = std::make_unique<Link> (*this, Link::Kind::close, utf8 ("\xc3\x97"));
    addAndMakeVisible (*fullManual);
    addAndMakeVisible (*close);

    openUrl = [] (const juce::String& url) { juce::URL (url).launchInDefaultBrowser(); };
}

ManualCard::~ManualCard() = default;

void ManualCard::setLook (Look l)
{
    look = std::move (l);
    section.setLook (look.section);
    resized();
    repaint();
}

bool ManualCard::setContent (Content c)
{
    const auto& manual = manual::PluginManual::get();
    const auto found = c.link.isRow() ? manual.row (c.link.anchor, c.link.row).has_value()
                                      : manual.section (c.link.anchor).has_value();
    if (! found)
        return false;

    content = std::move (c);
    setTitle (content.title + " in the manual");
    setDescription (content.text);
    showSection (content.link.anchor);
    return true;
}

void ManualCard::setTag (const juce::String& tag)
{
    if (tag == content.tag)
        return;
    content.tag = tag;
    if (! rowShown)
        section.setHighlightedRow (tag);
    repaint();
}

bool ManualCard::showSection (const std::string& target)
{
    const auto& manual = manual::PluginManual::get();
    const auto own = target == content.link.anchor;

    // The control's own link is its row where it has one; a See also link is always a whole section.
    if (own && content.link.isRow())
    {
        const auto row = manual.row (content.link.anchor, content.link.row);
        if (! row)
            return false;
        section.setHighlightedRow ({});
        section.setRow (*row);
        heading = toJuce (row->heading);
        rowShown = true;
    }
    else
    {
        const auto s = manual.section (target);
        if (! s)
            return false;
        // A section with a row per choice marks the one the control holds now (Halite's The three shapes: Split).
        section.setHighlightedRow (content.tag);
        section.setSection (s->markdown);
        heading = toJuce (s->heading);
        rowShown = false;
    }

    anchor = target;
    rebuildLinks();
    resized();
    repaint();

    if (onSizeChanged != nullptr && isVisible())
        onSizeChanged();
    return true;
}

void ManualCard::rebuildLinks()
{
    const auto& manual = manual::PluginManual::get();
    for (auto& l : seeAlso)
        removeChildComponent (l.get());
    seeAlso.clear();

    // After a swap, the control's own section leads the list, so the way back is where the way out was.
    std::vector<std::string> targets;
    if (anchor != content.link.anchor)
        targets.push_back (content.link.anchor);
    for (const auto& a : content.link.seeAlso)
        if (a != anchor)
            targets.push_back (a);

    for (const auto& a : targets)
        if (const auto s = manual.section (a))
        {
            const auto ownRow = a == content.link.anchor && content.link.isRow();
            const auto label = ownRow ? toJuce (manual.row (a, content.link.row)->heading) : toJuce (s->heading);
            seeAlso.push_back (std::make_unique<Link> (*this, Link::Kind::seeAlso, label, a));
            addAndMakeVisible (*seeAlso.back());
        }
}

std::vector<juce::Button*> ManualCard::getSeeAlsoLinks()
{
    std::vector<juce::Button*> out;
    for (auto& l : seeAlso)
        out.push_back (l.get());
    return out;
}

juce::Button& ManualCard::getFullManualLink() { return *fullManual; }
juce::Button& ManualCard::getCloseButton() { return *close; }

juce::String ManualCard::fullManualUrl() const
{
    return toJuce (manual::PluginManual::get().url (anchor));
}

void ManualCard::openFullManual()
{
    if (openUrl != nullptr && anchor.size() > 0)
        openUrl (fullManualUrl());
}

//==============================================================================
juce::TextLayout ManualCard::sentenceLayout (float width) const
{
    juce::AttributedString s;
    s.append (content.text, look.textFont, look.text);
    s.setLineSpacing (2.0f);
    s.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout layout;
    layout.createLayout (s, std::max (1.0f, width));
    return layout;
}

int ManualCard::headerHeight (int width, bool withSentence) const
{
    if (! withSentence || content.text.isEmpty())
        return look.titleLine;
    return look.titleLine + sentenceGap + (int) std::ceil (sentenceLayout ((float) innerWidth (width)).getHeight());
}

void ManualCard::paintHeader (juce::Graphics& g, juce::Rectangle<int> area, bool withSentence) const
{
    auto line = area.removeFromTop (look.titleLine).toFloat();
    line.removeFromRight ((float) look.closeSize + 6.0f);

    // The title, set larger than any heading the section holds (common/DESIGN.md, Manual, The section view); the
    // value after it, on its baseline.
    const auto& font = look.titleFont;
    const auto baseline = std::round (line.getY() + (line.getHeight() + font.getAscent() - font.getDescent()) * 0.5f);
    const auto title = fitted (content.title, look.titleFont, line.getWidth());
    const auto titleWidth = std::ceil (widthOf (look.titleFont, title));
    g.setColour (look.title);
    g.setFont (look.titleFont);
    g.drawSingleLineText (title, (int) line.getX(), (int) baseline);

    const auto tagX = line.getX() + titleWidth + labelGap;
    if (content.tag.isNotEmpty() && line.getRight() - tagX > 24.0f)
    {
        g.setColour (look.dim);
        g.setFont (look.tagFont);
        g.drawSingleLineText (fitted (content.tag, look.tagFont, line.getRight() - tagX), (int) tagX, (int) baseline);
    }

    if (withSentence && content.text.isNotEmpty())
    {
        area.removeFromTop (sentenceGap);
        sentenceLayout ((float) area.getWidth()).draw (g, area.toFloat());
    }
}

namespace
{
    // A dry run of the footer's flow: the label, the links, Full manual at the right end of the last line.
    template <typename Links>
    int footerLines (const Links& links, float width, float label, float full)
    {
        auto x = links.empty() ? 0.0f : label + labelGap;
        auto lines = 1;
        for (auto& l : links)
        {
            const auto lw = (float) l->idealWidth();
            if (x + lw > width && x > 0.0f)
            {
                ++lines;
                x = 0.0f;
            }
            x += lw + (float) linkGap;
        }
        return x + full > width ? lines + 1 : lines;
    }
}

int ManualCard::footerHeight (int width) const
{
    if (shown == Shown::compact)
        return look.footerLine;
    const auto lines = footerLines (seeAlso, (float) innerWidth (width), widthOf (look.labelFont, look.seeAlsoLabel),
                                    (float) fullManual->idealWidth());
    return lines * look.footerLine;
}

int ManualCard::fixedHeight (int width, Shown level) const
{
    if (level == Shown::compact)
        return compactHeight (width);
    return 2 * look.padY + headerHeight (width, level == Shown::full) + 2 * hairlineGap + 1 + look.fromLine + fromGap
           + footerGap + footerHeight (width);
}

void ManualCard::showLevel (Shown level)
{
    shown = level;
    section.setVisible (level != Shown::compact);
}

int ManualCard::heightFor (int width, int maxHeight)
{
    const auto inner = innerWidth (width);
    const auto minSection = (int) std::ceil (minSectionLines * look.section.lineHeight);

    // In a window too low for it all, the sentence gives way first (the status line or the small card says it), then
    // the section: the name, the value and the way to the manual stay.
    showLevel (Shown::full);
    if (fixedHeight (width, Shown::full) + minSection > maxHeight)
    {
        const auto fits = fixedHeight (width, Shown::noSentence) + minSection <= maxHeight;
        showLevel (fits ? Shown::noSentence : Shown::compact);
    }

    if (shown == Shown::compact)
        return compactHeight (width);

    const auto fixed = fixedHeight (width, shown);
    section.setMaximumHeight (std::max (minSection, maxHeight - fixed));
    return fixed + section.heightForWidth (inner);
}

int ManualCard::minimumHeight (int width) const
{
    return fixedHeight (width, Shown::noSentence) + (int) std::ceil (minSectionLines * look.section.lineHeight);
}

int ManualCard::compactHeight (int) const
{
    return 2 * look.padY + look.titleLine + compactGap + look.footerLine;
}

void ManualCard::setCardBounds (juce::Rectangle<int> r)
{
    if (shown != Shown::compact)
        section.setMaximumHeight (std::max (0, r.getHeight() - fixedHeight (r.getWidth(), shown)));
    setBounds (r);
    resized();
}

ManualCard::Areas ManualCard::areasFor (juce::Rectangle<int> inner) const
{
    Areas a;
    if (shown == Shown::compact)
    {
        a.header = inner.removeFromTop (look.titleLine);
        a.footer = inner.removeFromBottom (look.footerLine);
        return a;
    }
    a.header = inner.removeFromTop (headerHeight (getWidth(), shown == Shown::full));
    inner.removeFromTop (2 * hairlineGap + 1);
    a.from = inner.removeFromTop (look.fromLine);
    inner.removeFromTop (fromGap);
    a.footer = inner.removeFromBottom (footerHeight (getWidth()));
    inner.removeFromBottom (footerGap);
    a.section = inner;
    return a;
}

void ManualCard::layOutFooter (juce::Rectangle<int> area)
{
    const auto full = fullManual->idealWidth();
    const auto label = widthOf (look.labelFont, look.seeAlsoLabel);

    // Compact, the See also links stay only where they share the one line with Full manual.
    const auto links = shown != Shown::compact
                       || footerLines (seeAlso, (float) area.getWidth(), label, (float) full) == 1;
    auto x = seeAlso.empty() || ! links ? 0 : (int) std::ceil (label + labelGap);
    auto y = area.getY();
    for (auto& l : seeAlso)
    {
        l->setVisible (links);
        if (! links)
            continue;
        const auto lw = l->idealWidth();
        if (x + lw > area.getWidth() && x > 0)
        {
            y += look.footerLine;
            x = 0;
        }
        l->setBounds (area.getX() + x, y, std::min (lw, area.getWidth()), look.footerLine);
        x += lw + linkGap;
    }
    if (x + full > area.getWidth())
        y += look.footerLine;
    fullManual->setBounds (area.getRight() - full, y, full, look.footerLine);
}

void ManualCard::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    const auto inner = getLocalBounds().reduced (look.padX, look.padY);
    const auto a = areasFor (inner);
    close->setBounds (inner.getRight() - look.closeSize + 4, inner.getY(), look.closeSize, look.closeSize);
    if (shown != Shown::compact)
    {
        section.setMaximumHeight (std::max (0, a.section.getHeight()));
        const auto h = std::min (a.section.getHeight(), section.heightForWidth (a.section.getWidth()));
        section.setBounds (a.section.withHeight (h));
    }
    layOutFooter (a.footer);
}

void ManualCard::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (look.fill);
    g.fillRoundedRectangle (area, look.corner);
    g.setColour (look.edge);
    g.drawRoundedRectangle (area, look.corner, 1.0f);

    const auto inner = getLocalBounds().reduced (look.padX, look.padY);
    const auto a = areasFor (inner);
    paintHeader (g, a.header, shown == Shown::full);

    const auto linksShown = ! seeAlso.empty() && seeAlso.front()->isVisible();
    if (shown == Shown::compact)
    {
        if (linksShown)
        {
            g.setColour (look.dim);
            g.setFont (look.labelFont);
            g.drawText (look.seeAlsoLabel, a.footer.toFloat(), juce::Justification::centredLeft, false);
        }
        return;
    }

    g.setColour (look.hairline);
    g.fillRect (inner.getX(), a.header.getBottom() + hairlineGap, inner.getWidth(), 1);

    auto from = a.from.toFloat();
    g.setColour (look.dim);
    g.setFont (look.labelFont);
    const auto labelWidth = std::ceil (widthOf (look.labelFont, look.fromLabel)) + 1.0f;
    g.drawText (look.fromLabel, from.removeFromLeft (labelWidth), juce::Justification::centredLeft, false);
    from.removeFromLeft (labelGap);
    g.setColour (look.title);
    g.setFont (look.headingFont);
    g.drawText (heading, from, juce::Justification::centredLeft, true);

    if (linksShown)
    {
        g.setColour (look.dim);
        g.setFont (look.labelFont);
        const auto line = a.footer.withHeight (look.footerLine).toFloat();
        g.drawText (look.seeAlsoLabel, line, juce::Justification::centredLeft, false);
    }
}

bool ManualCard::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onClose != nullptr)
            onClose();
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::F1Key && ! key.getModifiers().isAnyModifierKeyDown())
    {
        openFullManual();
        return true;
    }
    // The arrows, the page keys, Home and End scroll the section from anywhere in the card.
    return section.isScrollable() && section.keyPressed (key);
}

std::unique_ptr<juce::AccessibilityHandler> ManualCard::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
}

//==============================================================================
ManualHelp::ManualHelp (juce::Component& e, ManualCard& c, int cardWidth, cardPlacement::Axis a)
    : editor (e), card (c), width (cardWidth), axis (a)
{
    card.onClose = [this] { close(); };
    card.onSizeChanged = [this] { place(); };

    editor.addMouseListener (this, true);
    editor.addComponentListener (this);
    listenToWindow();
}

ManualHelp::~ManualHelp()
{
    if (window != nullptr)
        window->removeKeyListener (this);
    editor.removeComponentListener (this);
    editor.removeMouseListener (this);
}

void ManualHelp::listenToWindow()
{
    // With nothing in keyboard focus, a key goes to the window the editor sits in, not to the editor.
    auto* top = editor.getTopLevelComponent();
    if (top == &editor)
        top = nullptr;
    if (top == window.getComponent())
        return;
    if (window != nullptr)
        window->removeKeyListener (this);
    window = top;
    if (window != nullptr)
        window->addKeyListener (this);
}

void ManualHelp::componentParentHierarchyChanged (juce::Component&)
{
    listenToWindow();
}

void ManualHelp::componentMovedOrResized (juce::Component&, bool, bool wasResized)
{
    if (wasResized && isOpen())
        place();
}

void ManualHelp::shown (const juce::Component* source, const Topic& t, bool fromFocus)
{
    auto* s = const_cast<juce::Component*> (source);
    if (fromFocus)
    {
        focusSource = s;
        focusTopic = t;
    }
    else
    {
        hoverSource = s;
        hoverTopic = t;

        // The open card follows the pointer to another control once it rests there; the card's own parts and the
        // control it shows keep it where it is.
        if (isOpen() && s != nullptr && s != opened.getComponent() && s != &card && ! card.isParentOf (s))
        {
            followingTopic = t;
            if (following.getComponent() != s)
            {
                following = s;
                startTimer (std::max (1, followDelayMs));
            }
        }
        else
            cancelFollow (following);
    }
}

void ManualHelp::hidden (const juce::Component* source, bool fromFocus)
{
    // The card stays while you read: only the help F1 would grow is forgotten, and a control passed over takes nothing.
    if (fromFocus && focusSource == source)
        focusSource = nullptr;
    else if (! fromFocus && hoverSource == source)
        hoverSource = nullptr;
    if (! fromFocus)
        cancelFollow (source);
}

void ManualHelp::cancelFollow (const juce::Component* source)
{
    if (source != nullptr && following.getComponent() == source)
    {
        following = nullptr;
        stopTimer();
    }
}

void ManualHelp::timerCallback()
{
    follow();
}

void ManualHelp::finishFollow()
{
    if (following != nullptr)
        follow();
}

void ManualHelp::follow()
{
    stopTimer();
    auto* target = following.getComponent();
    following = nullptr;
    if (! isOpen() || target == nullptr || ! editor.isParentOf (target))
        return;

    // A control with an entry takes the card (keeping the keyboard in it); one without closes it, and its own help
    // shows as usual.
    const auto keyboard = card.hasKeyboardFocus (true);
    if (! linkFor (followingTopic.id) || ! open (target, followingTopic, keyboard))
        close();
}

std::optional<manual::ManualLink> ManualHelp::linkFor (const juce::String& id)
{
    if (id.isEmpty())
        return std::nullopt;
    return manual::PluginManual::get().link (id.toStdString());
}

bool ManualHelp::hasCurrent() const
{
    return (hoverSource != nullptr && linkFor (hoverTopic.id)) || (focusSource != nullptr && linkFor (focusTopic.id));
}

bool ManualHelp::openCurrent()
{
    if (hoverSource != nullptr && linkFor (hoverTopic.id))
        return open (hoverSource, hoverTopic, false);
    if (focusSource != nullptr && linkFor (focusTopic.id))
        return open (focusSource, focusTopic, focusSource->hasKeyboardFocus (true));
    return false;
}

bool ManualHelp::open (const juce::Component* source, const Topic& given, bool fromKeyboard)
{
    auto t = given;
    if (enabled && source != nullptr && onOpening != nullptr)
        onOpening (source, t);

    const auto link = linkFor (t.id);
    if (! enabled || source == nullptr || ! link)
        return false;

    ManualCard::Content c;
    c.title = t.title;
    c.text = t.text;
    c.tag = valueOf != nullptr ? valueOf (source, t) : juce::String();
    c.link = *link;
    if (! card.setContent (std::move (c)))
        return false;

    const auto wasOpen = isOpen();
    opened = const_cast<juce::Component*> (source);
    openedTopic = t;

    // Kept in the control's own coordinates, so a resize or a rescale moves the spot with it.
    pointerSpot.reset();
    if (! fromKeyboard)
        if (const auto p = source->getMouseXYRelative(); source->getLocalBounds().contains (p))
            pointerSpot = juce::Rectangle<int> (p.x, p.y - 2, 1, 20);

    if (card.getParentComponent() != &editor)
        editor.addChildComponent (card);
    card.setVisible (true);
    place();
    if (! isOpen())
        return false;
    card.toFront (false);

    if (fromKeyboard && card.isShowing())
        card.grabKeyboardFocus();

    if (! wasOpen && onOpenChanged != nullptr)
        onOpenChanged (true);
    return true;
}

void ManualHelp::close()
{
    following = nullptr;
    stopTimer();
    if (! isOpen())
        return;

    const auto hadFocus = card.hasKeyboardFocus (true);
    card.setVisible (false);

    // From the keyboard the focus goes back where it came from.
    if (hadFocus && opened != nullptr && opened->isShowing() && opened->getWantsKeyboardFocus())
        opened->grabKeyboardFocus();
    opened = nullptr;

    if (onOpenChanged != nullptr)
        onOpenChanged (false);
}

bool ManualHelp::sourceShown() const
{
    if (opened == nullptr || ! editor.isParentOf (opened.getComponent()))
        return false;
    for (auto* c = opened.getComponent(); c != nullptr && c != &editor; c = c->getParentComponent())
        if (! c->isVisible() || c->getWidth() <= 0 || c->getHeight() <= 0)
            return false;
    return true;
}

juce::Rectangle<int> ManualHelp::controlArea() const
{
    return opened != nullptr ? editor.getLocalArea (opened, opened->getLocalBounds()) : juce::Rectangle<int>();
}

bool ManualHelp::coversControl() const
{
    return isOpen() && card.getBounds().intersects (controlArea());
}

void ManualHelp::place()
{
    // A control that went (a slot removed, a row hidden) takes its card with it.
    if (! sourceShown())
    {
        close();
        return;
    }

    const auto bounds = editor.getLocalBounds();
    const auto control = controlArea();
    const auto w = cardPlacement::widthFor (width, bounds.getWidth());
    const auto h = card.heightFor (w, cardPlacement::maxHeightFor (bounds.getHeight()));
    const auto withSection = std::min (h, card.minimumHeight (w));
    auto r = cardPlacement::place (bounds, control, w, h, withSection, axis);

    // Outside the control there is no room for the section. A display may be covered, off the pointer's spot
    // (from the keyboard, off its top edge); any other control keeps the compact card outside it.
    if (r.intersects (control) || r.getHeight() < withSection)
    {
        const auto spot = pointerSpot ? editor.getLocalArea (opened, *pointerSpot)
                                      : control.withHeight (std::min (control.getHeight(), cardPlacement::edge));
        if (mayCover != nullptr && mayCover (*opened))
            r = cardPlacement::place (bounds, spot, w, h, withSection, axis);
        else
            r = cardPlacement::place (bounds, control, w, h, card.compactHeight (w), axis);
    }

    // The side it went to is lower than the card: it scrolls more, or goes compact, laid out for the height it has.
    if (r.getHeight() < h)
    {
        const auto fitted = std::min (r.getHeight(), card.heightFor (w, r.getHeight()));
        r = r.withHeight (std::max (fitted, card.compactHeight (w)));
    }
    card.setCardBounds (r);
}

void ManualHelp::refreshValue()
{
    if (isOpen() && opened != nullptr && valueOf != nullptr)
        card.setTag (valueOf (opened, openedTopic));
}

bool ManualHelp::handleKey (const juce::KeyPress& key)
{
    if (! enabled)
        return false;

    if (key.getKeyCode() == juce::KeyPress::F1Key && ! key.getModifiers().isAnyModifierKeyDown())
    {
        if (isOpen())
        {
            card.openFullManual();
            return true;
        }
        return openCurrent();
    }

    if (key == juce::KeyPress::escapeKey && isOpen())
    {
        close();
        return true;
    }
    return false;
}

void ManualHelp::pointerPressed (const juce::Component& target)
{
    if (isOpen() && &target != &card && ! card.isParentOf (&target))
        close();
}

void ManualHelp::mouseDown (const juce::MouseEvent& e)
{
    // A listener, never the target: the press goes on to the control it landed on.
    if (e.eventComponent != nullptr)
        pointerPressed (*e.eventComponent);
}

bool ManualHelp::keyPressed (const juce::KeyPress& key, juce::Component*)
{
    return handleKey (key);
}

} // namespace myzel::ui
