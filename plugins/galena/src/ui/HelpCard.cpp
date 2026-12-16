#include "ui/HelpCard.h"

#include "common/ui/workbench/StatusLine.h"
#include "common/ui/workbench/Widgets.h"

namespace galena::ui
{

namespace
{
    constexpr float pad = 10.0f, radius = 8.0f;
}

HelpCard::HelpCard()
{
    setInterceptsMouseClicks (false, false);
    setAccessible (false);     // every control carries the same sentence as its description
    setVisible (false);
}

void HelpCard::follow (const juce::Component* source, const myzel::workbench::HelpText& h, juce::Rectangle<int> area, bool above, bool manual)
{
    if (manual != manualHint)
    {
        manualHint = manual;
        if (isVisible() && source == current)
            place();
    }

    if (source == current && h.title == text.title && h.text == text.text)
    {
        // The same help: a pointer moving over a large part (the scope) carries the card with it once it shows.
        if (anchor != area)
        {
            anchor = area;
            if (isVisible())
                place();
        }
        return;
    }

    const auto wasShowing = isVisible() && current == source;
    current = source;
    text = h;
    anchor = area;
    placeAbove = above;

    if (h.title.isEmpty() && h.text.isEmpty())
    {
        clear();
        return;
    }

    // Moving within one control (a line of the scope to the scope) changes the words, not the wait.
    if (wasShowing)
    {
        place();
        repaint();
        return;
    }

    waited = 0.0;
    setVisible (false);
}

void HelpCard::clear()
{
    current = nullptr;
    text = {};
    waited = 0.0;
    setVisible (false);
}

void HelpCard::tick (double dt, bool mousePressed)
{
    if (current == nullptr)
        return;

    if (mousePressed)
    {
        waited = 0.0;
        setVisible (false);
        return;
    }

    waited += dt;
    if (! isVisible() && waited >= delaySeconds)
    {
        place();
        setVisible (true);
        toFront (false);
    }
}

juce::TextLayout HelpCard::layoutFor (float width) const
{
    const auto& t = theme::current();
    juce::AttributedString s;
    s.append (text.title + "\n", fonts->sansSemiBold (type::control), t.text);
    s.append (text.text, fonts->sans (type::label), t.secondary);
    s.setLineSpacing (2.0f);
    s.setWordWrap (juce::AttributedString::byWord);

    juce::TextLayout l;
    l.createLayout (s, width);
    return l;
}

void HelpCard::place()
{
    auto* parent = getParentComponent();
    if (parent == nullptr)
        return;

    const auto bounds = parent->getLocalBounds().reduced (margin);
    const auto width = (float) std::min (maxWidth, bounds.getWidth());
    layout = layoutFor (width - 2.0f * pad);
    const auto hint = manualHint ? textWidth (fonts->sans (type::label), myzel::workbench::StatusLine::manualLabel) + 5.0f
                                       + myzel::workbench::draw::keycapWidth ("F1")
                                 : 0.0f;
    const auto w = (int) std::ceil (std::min (width, std::max (layout.getWidth(), hint) + 2.0f * pad + 1.0f));
    const auto h = (int) std::ceil (layout.getHeight() + 2.0f * pad) + (manualHint ? hintHeight : 0);

    auto y = placeAbove ? anchor.getY() - margin - h : anchor.getBottom() + margin;
    if (y + h > bounds.getBottom())
        y = anchor.getY() - margin - h;
    if (y < bounds.getY())
        y = anchor.getBottom() + margin;
    y = juce::jlimit (bounds.getY(), std::max (bounds.getY(), bounds.getBottom() - h), y);

    const auto x = juce::jlimit (bounds.getX(), std::max (bounds.getX(), bounds.getRight() - w), anchor.getCentreX() - w / 2);
    setBounds (x, y, w, h);
    repaint();
}

void HelpCard::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (t.raised);
    g.fillRoundedRectangle (area, radius);
    g.setColour (t.line);
    g.drawRoundedRectangle (area, radius, 1.0f);

    auto inner = area.reduced (pad - 0.5f);
    if (manualHint)
    {
        // Not a link (the card takes no mouse): it says what F1 does here; the right-click menu says it too.
        auto hint = inner.removeFromBottom ((float) hintHeight - 2.0f);
        const auto font = fonts->sans (type::label);
        const auto& label = myzel::workbench::StatusLine::manualLabel;
        g.setColour (t.secondary);
        g.setFont (font);
        const auto w = textWidth (font, label) + 1.0f;
        g.drawText (label, hint.removeFromLeft (w), juce::Justification::centredLeft, false);
        hint.removeFromLeft (5.0f);
        myzel::workbench::draw::keycap (g, hint.withWidth (myzel::workbench::draw::keycapWidth ("F1")), "F1");
    }
    layout.draw (g, inner);
}

} // namespace galena::ui
