#include "common/ui/workbench/ManualLook.h"

namespace myzel::workbench
{

ui::ManualLook manualLook (const Tokens& t)
{
    juce::SharedResourcePointer<Fonts> fonts;
    ui::ManualLook l;
    l.ground = t.raised;
    l.text = t.secondary;
    l.ink = t.text;
    l.dim = t.secondary;
    l.accentInk = t.accentText;
    l.selectedTint = t.selectedTint;
    l.hairline = t.line;
    l.codeFill = t.track;
    l.scrollThumb = t.zeroLine;
    l.focus = t.focus;

    // The help card's own body size; a subsection heading sits under its title (SemiBold, type::control) by size,
    // over the body by weight and ink.
    l.body = fonts->sans (type::label);
    l.bold = fonts->sansSemiBold (type::label);
    l.code = fonts->mono (type::label);
    l.heading = fonts->sansSemiBold (type::label);
    l.label = fonts->sansMedium (type::caps).withExtraKerningFactor (0.08f);
    l.link = fonts->sansMedium (type::label);
    l.lineHeight = 15.0f;
    return l;
}

} // namespace myzel::workbench

namespace myzel::workbench
{

ui::ManualCard::Look manualCardLook (const Tokens& t)
{
    juce::SharedResourcePointer<Fonts> fonts;
    ui::ManualCard::Look l;
    l.section = manualLook (t);
    l.fill = t.raised;
    l.edge = t.line;
    l.title = t.text;
    l.text = t.secondary;
    l.dim = t.secondary;
    l.link = t.accentText;
    l.hairline = t.line;
    l.focus = t.focus;
    l.hover = t.hover;
    l.keycapFill = t.raised;
    l.keycapEdge = t.zeroLine;
    l.keycapText = t.secondary;

    l.titleFont = fonts->sansSemiBold (type::preset);
    l.tagFont = fonts->mono (type::label);
    l.textFont = fonts->sans (type::control);
    l.labelFont = fonts->sansMedium (type::caps).withExtraKerningFactor (0.08f);
    l.headingFont = fonts->sansSemiBold (type::button);
    l.linkFont = fonts->sansMedium (type::label);
    l.keycapFont = fonts->mono (type::axis);
    l.corner = 8.0f;
    l.padX = 14;
    l.padY = 12;
    return l;
}

} // namespace myzel::workbench
