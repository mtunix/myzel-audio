#include "common/ui/workbench/StatusLine.h"

#include "common/ui/workbench/Theme.h"
#include "common/ui/workbench/Widgets.h"

namespace myzel::workbench
{

const juce::String StatusLine::manualLabel { juce::CharPointer_UTF8 ("Manual \xe2\x80\xba") };

namespace
{
    constexpr float keyGap = 5.0f;
}

StatusLine::StatusLine (Controller& c)
    : controller (c)
{
    setTitle ("Status");
    setOpaque (true);
}

bool StatusLine::hasManual (const HelpText& h) const
{
    auto* host = findParentComponentOfClass<HelpHost>();
    return host != nullptr && controller.currentHelpSource() != nullptr && host->hasManual (h);
}

void StatusLine::update()
{
    const auto h = controller.currentHelp();
    const auto s = controller.modeSummary();
    const auto m = h.title.isNotEmpty() && hasManual (h);

    if (h.title != help.title || h.text != help.text || h.id != help.id || s != summary || m != manual)
    {
        help = h;
        summary = s;
        manual = m;
        setDescription (help.title.isEmpty() ? summary : help.title + ": " + help.text);
        setMouseCursor (juce::MouseCursor::NormalCursor);
        overLink = false;
        repaint();
    }
}

StatusLine::Areas StatusLine::areas() const
{
    return areasFor (help, manual);
}

StatusLine::Areas StatusLine::areasFor (const HelpText& h, bool withManual) const
{
    // Right: the mode summary, clear of the corner resizer.
    Areas a;
    auto area = getLocalBounds().toFloat().reduced (14.0f, 0.0f).withTrimmedRight (6.0f);
    auto needed = 0.0f;
    if (h.title.isNotEmpty())
        needed = textWidth (fonts->sansSemiBold (type::control), h.title) + 12.0f + textWidth (fonts->sans (type::control), h.text);
    if (withManual)
        needed += 8.0f + draw::keycapWidth ("F1");
    // The summary takes at most half the line, and yields down to 30 % where the help needs the room to show whole.
    const auto w = area.getWidth();
    const auto room = std::max (w * 0.3f, std::min (w * 0.5f, w - 16.0f - needed));
    a.summary = area.removeFromRight (std::min (textWidth (fonts->mono (type::label), summary) + 2.0f, room));
    area.removeFromRight (16.0f);
    a.title = area.removeFromLeft (std::min (textWidth (fonts->sansSemiBold (type::control), h.title) + 2.0f, area.getWidth()));
    area.removeFromLeft (10.0f);

    if (withManual)
    {
        const auto key = draw::keycapWidth ("F1");
        const auto words = textWidth (fonts->sansMedium (type::control), manualLabel) + keyGap + key + 2.0f;
        a.words = textWidth (fonts->sans (type::control), h.text) + 12.0f + words <= area.getWidth();
        a.manual = area.removeFromRight (std::min (a.words ? words : key, area.getWidth()));
        area.removeFromRight (a.words ? 12.0f : 8.0f);
    }
    a.text = area;
    return a;
}

bool StatusLine::helpFits() const
{
    return fits (help);
}

bool StatusLine::fits (const HelpText& h) const
{
    return textWidth (fonts->sans (type::control), h.text) <= areasFor (h, hasManual (h)).text.getWidth();
}

juce::Rectangle<float> StatusLine::manualLinkArea() const
{
    return manual ? areas().manual : juce::Rectangle<float>();
}

bool StatusLine::manualLinkHasWords() const
{
    return manual && areas().words;
}

bool StatusLine::holdsPointer() const
{
    return isShowing() && getLocalBounds().contains (getMouseXYRelative());
}

void StatusLine::openManual()
{
    if (! manual)
        return;
    if (auto* host = findParentComponentOfClass<HelpHost>())
        host->openManual (controller.currentHelpSource(), help, false);
}

void StatusLine::mouseMove (const juce::MouseEvent& e)
{
    const auto over = manualLinkArea().contains (e.position);
    if (over != overLink)
    {
        overLink = over;
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void StatusLine::mouseExit (const juce::MouseEvent&)
{
    overLink = false;
    if (auto* host = findParentComponentOfClass<HelpHost>())
        host->releaseHelp();
    update();
}

void StatusLine::mouseUp (const juce::MouseEvent& e)
{
    // On release: the press closed an open card on its way through the editor; this opens the one asked for.
    if (manualLinkArea().contains (e.position) && e.mouseWasClicked())
        openManual();
}

void StatusLine::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.canvas);
    g.setColour (t.lineSoft);
    g.fillRect (0, 0, getWidth(), 1);

    const auto a = areas();
    const auto monoFont = fonts->mono (type::label);
    const auto textFont = fonts->sans (type::control);
    g.setFont (monoFont);
    g.setColour (t.secondary);
    g.drawText (fitted (summary, monoFont, a.summary.getWidth()), a.summary, juce::Justification::centredRight, false);

    if (help.title.isEmpty())
        return;

    g.setFont (fonts->sansSemiBold (type::control));
    g.setColour (t.text);
    g.drawText (help.title, a.title, juce::Justification::centredLeft, false);

    g.setFont (textFont);
    g.setColour (t.secondary);
    g.drawText (fitted (help.text, textFont, a.text.getWidth()), a.text, juce::Justification::centredLeft, false);

    if (manual)
    {
        auto link = a.manual;
        if (a.words)
        {
            const auto linkFont = fonts->sansMedium (type::control);
            const auto labelWidth = textWidth (linkFont, manualLabel) + 1.0f;
            g.setFont (linkFont);
            g.setColour (t.accentText);
            const auto label = link.removeFromLeft (labelWidth);
            g.drawText (manualLabel, label, juce::Justification::centredLeft, false);
            if (overLink)
            {
                const auto y = std::round (label.getCentreY() + linkFont.getAscent() * 0.5f) + 1.0f;
                g.fillRect (label.getX(), y, labelWidth - 1.0f, 1.0f);
            }
            link.removeFromLeft (keyGap);
        }
        draw::keycap (g, link.withWidth (draw::keycapWidth ("F1")), "F1");
    }
}

} // namespace myzel::workbench
