#include "common/ui/workbench/StatusLine.h"

#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

StatusLine::StatusLine (Controller& c)
    : controller (c)
{
    setTitle ("Status");
    setOpaque (true);
}

void StatusLine::update()
{
    const auto h = controller.currentHelp();
    const auto s = controller.modeSummary();

    if (h.title != help.title || h.text != help.text || s != summary)
    {
        help = h;
        summary = s;
        setDescription (help.title.isEmpty() ? summary : help.title + ": " + help.text);
        repaint();
    }
}

StatusLine::Areas StatusLine::areas() const
{
    return areasFor (help);
}

StatusLine::Areas StatusLine::areasFor (const HelpText& h) const
{
    // Right: the mode summary, clear of the corner resizer. It yields to the help when space is short.
    Areas a;
    auto area = getLocalBounds().toFloat().reduced (14.0f, 0.0f).withTrimmedRight (6.0f);
    a.summary = area.removeFromRight (std::min (textWidth (fonts->mono (type::label), summary) + 2.0f, area.getWidth() * 0.5f));
    area.removeFromRight (16.0f);
    a.title = area.removeFromLeft (std::min (textWidth (fonts->sansSemiBold (type::control), h.title) + 2.0f, area.getWidth()));
    area.removeFromLeft (10.0f);
    a.text = area;
    return a;
}

bool StatusLine::helpFits() const
{
    return fits (help);
}

bool StatusLine::fits (const HelpText& h) const
{
    return textWidth (fonts->sans (type::control), h.text) <= areasFor (h).text.getWidth();
}

void StatusLine::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.canvas);
    g.setColour (t.lineSoft);
    g.fillRect (0, 0, getWidth(), 1);

    const auto a = areas();
    const auto monoFont = fonts->mono (type::label);
    g.setFont (monoFont);
    g.setColour (t.secondary);
    g.drawText (fitted (summary, monoFont, a.summary.getWidth()), a.summary, juce::Justification::centredRight, false);

    if (help.title.isEmpty())
        return;

    g.setFont (fonts->sansSemiBold (type::control));
    g.setColour (t.text);
    g.drawText (help.title, a.title, juce::Justification::centredLeft, false);

    const auto textFont = fonts->sans (type::control);
    g.setFont (textFont);
    g.setColour (t.secondary);
    g.drawText (fitted (help.text, textFont, a.text.getWidth()), a.text, juce::Justification::centredLeft, false);
}

} // namespace myzel::workbench
