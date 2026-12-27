#include "ui/views/sidebar/SidebarParts.h"

#include "ui/Theme.h"

namespace agate::ui
{

RuleRow::RuleRow (const juce::String& name) : HelpedButton (name), label (name)
{
    setTitle (name);
}

void RuleRow::setLabel (const juce::String& l)
{
    if (l != label)
    {
        label = l;
        setTitle (l);
        repaint();
    }
}

void RuleRow::setValue (const juce::String& v)
{
    if (v != value)
    {
        value = v;
        setButtonText (v);
        repaint();
    }
}

void RuleRow::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = theme::current();
    auto area = getLocalBounds();
    if (highlighted || down)
    {
        g.setColour (down ? t.trackActive : t.hover);
        g.fillRect (area);
    }

    area.reduce (12, 0);
    const auto valueFont = fonts->mono (type::control);
    const auto labelFont = fonts->sans (11.5f);
    const auto valueWidth = std::min ((float) area.getWidth() * 0.62f, textWidth (valueFont, value) + 2.0f);

    g.setColour (t.text);
    g.setFont (valueFont);
    const auto valueArea = area.removeFromRight ((int) std::ceil (valueWidth));
    g.drawText (fitted (value, valueFont, (float) valueArea.getWidth()), valueArea, juce::Justification::centredRight, false);

    g.setColour (t.secondary);
    g.setFont (labelFont);
    g.drawText (fitted (label, labelFont, (float) area.getWidth() - 6.0f), area, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, getLocalBounds().toFloat().reduced (2.0f, 1.0f), 3.0f);
}

//==============================================================================
PreviewButton::PreviewButton() : HelpedButton ("Preview")
{
    setTitle ("Preview");
}

void PreviewButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = theme::current();
    const auto d = (float) std::min (getWidth(), getHeight());
    const auto disc = getLocalBounds().toFloat().withSizeKeepingCentre (d, d);
    g.setColour (isEnabled() ? (down ? t.accentText : t.accentFill) : t.track);
    g.fillEllipse (disc);
    if (highlighted && isEnabled())
    {
        g.setColour (t.accentText);
        g.drawEllipse (disc.reduced (0.5f), 1.0f);
    }

    g.setColour (isEnabled() ? t.onAccent : t.faint);
    const auto c = disc.getCentre();
    if (playing)
        g.fillRoundedRectangle (juce::Rectangle<float> (d * 0.3f, d * 0.3f).withCentre (c), 1.0f);
    else
    {
        juce::Path p;
        const auto s = d * 0.16f;
        p.addTriangle (c.x - s * 0.8f, c.y - s * 1.1f, c.x - s * 0.8f, c.y + s * 1.1f, c.x + s * 1.2f, c.y);
        g.fillPath (p);
    }

    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, disc.expanded (2.0f), d * 0.5f + 2.0f);
}

//==============================================================================
LabelledSwitch::LabelledSwitch (const juce::String& label) : text (label), toggle (label)
{
    setTitle (label);
    toggle.setTitle (label);
    toggle.onClick = [this]
    {
        toggle.setToggleState (! toggle.getToggleState(), juce::dontSendNotification);
        if (onChange != nullptr)
            onChange (toggle.getToggleState());
    };
    addAndMakeVisible (toggle);
}

int LabelledSwitch::idealWidth() const
{
    return 22 + 6 + (int) std::ceil (textWidth (fonts->sans (type::control), text));
}

void LabelledSwitch::resized()
{
    toggle.setBounds (getLocalBounds().removeFromLeft (22));
}

void LabelledSwitch::paint (juce::Graphics& g)
{
    g.setColour (theme::current().text);
    g.setFont (fonts->sans (type::control));
    g.drawText (text, getLocalBounds().withTrimmedLeft (28), juce::Justification::centredLeft, false);
}

void LabelledSwitch::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && getLocalBounds().contains (e.getPosition()) && e.mouseWasClicked())
        toggle.triggerClick();
}

//==============================================================================
namespace sidebarDraw
{
    void glyph (juce::Graphics& g, Glyph which, juce::Rectangle<float> area, juce::Colour colour)
    {
        static const juce::Path star = juce::Drawable::parseSVGPath ("M6 1.2l1.4 3 3.3.4-2.4 2.3.6 3.3L6 8.6 3.1 10.2l.6-3.3L1.3 4.6l3.3-.4z");
        static const juce::Path folder = juce::Drawable::parseSVGPath ("M1 3h3.5l1 1.2H11v5.8H1z");
        static const juce::Path pack = juce::Drawable::parseSVGPath ("M3 1.5h6l2 3-5 6-5-6z");
        static const juce::Path clock = juce::Drawable::parseSVGPath ("M6 1.2a4.8 4.8 0 1 0 0 9.6a4.8 4.8 0 1 0 0-9.6zM6 3.5V6l1.8 1.2");
        static const juce::Path file = juce::Drawable::parseSVGPath ("M2.5 1h4.5l2.5 2.5V11h-7z");

        const auto box = area.withSizeKeepingCentre (12.0f, 12.0f);
        const auto place = juce::AffineTransform::translation (box.getX(), box.getY());
        g.setColour (colour);
        if (which == Glyph::play)
        {
            juce::Path p;
            p.addTriangle (box.getX() + 2.0f, box.getY() + 1.5f, box.getX() + 2.0f, box.getY() + 9.5f, box.getX() + 9.0f, box.getY() + 5.5f);
            g.fillPath (p);
            return;
        }
        const auto& path = which == Glyph::star ? star : which == Glyph::folder ? folder : which == Glyph::pack ? pack
                         : which == Glyph::clock ? clock : file;
        g.strokePath (path, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), place);
    }

    void tag (juce::Graphics& g, const Fonts& fonts, const juce::String& text, juce::Rectangle<float> cell)
    {
        if (text.isEmpty())
            return;
        const auto& t = theme::current();
        const auto font = fonts.mono (type::axis);
        const auto w = std::min (cell.getWidth(), textWidth (font, text) + 10.0f);
        const auto box = cell.withWidth (w).withSizeKeepingCentre (w, 14.0f);
        g.setColour (t.line);
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
        g.setColour (t.secondary);
        g.setFont (font);
        g.drawText (text, box, juce::Justification::centred, false);
    }

    void swatch (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour fill)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (area.withSizeKeepingCentre (10.0f, 10.0f), 3.0f);
    }
}

} // namespace agate::ui
