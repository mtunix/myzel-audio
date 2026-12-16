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
