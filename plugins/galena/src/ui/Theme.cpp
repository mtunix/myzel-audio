#include "ui/Theme.h"

// Galena's name and accent: lead-blue cyan from galena's bluish lustre (PLAN.md, Settled 25). Light splits it: a
// fill for areas and a dark ink for marks, contrast-checked (src/ui/DESIGN.md, Tokens).
const myzel::workbench::Brand& myzel::workbench::brand()
{
    using C = juce::Colour;
    static const Brand b { "Galena", GALENA_VERSION_STRING,
                           { C (0xff6cc4e0), C (0xff6cc4e0), C (0x00000000), C (0xff1c2a3a) },
                           { C (0xff5fbcd9), C (0xff0f6f8f), C (0xff0f6f8f), C (0xffe9f4fa) } };
    return b;
}

namespace galena::ui::theme
{

std::vector<ContrastPair> contrastPairs (const Tokens& t)
{
    constexpr double text = 4.5, graphic = 3.0;
    const auto cautionTint = t.surface.interpolatedWith (t.caution, 0.14f);
    // Light's raised is white, so an "on" button falls back to the well there (draw::onFill).
    const auto onButton = t.trackActive == t.raised ? t.track : t.trackActive;

    std::vector<ContrastPair> pairs {
        { "text on background", t.text, t.background, text },
        { "text on surface", t.text, t.surface, text },
        { "text on raised", t.text, t.raised, text },
        { "text on canvas (the help card, the scope's labels)", t.text, t.canvas, text },
        { "text on panel (the meters' read-outs)", t.text, t.panel, text },
        { "text on a chosen segment", t.text, t.trackActive, text },
        { "text on hover", t.text, t.hover, text },
        { "text on an 'on' button", t.text, onButton, text },
        { "secondary on background (the toolbar's titles, the latency)", t.secondary, t.background, text },
        { "secondary on surface (labels, captions)", t.secondary, t.surface, text },
        { "secondary on raised (a field's label, the help card's sentence)", t.secondary, t.raised, text },
        { "secondary on canvas (the scope's dB labels)", t.secondary, t.canvas, text },
        { "secondary on panel (the meters' titles)", t.secondary, t.panel, text },
        { "secondary on a segment well", t.secondary, t.track, text },
        { "secondary on hover", t.secondary, t.hover, text },
        { "accent text on surface (the Ceiling's read-out)", t.accentText, t.surface, text },
        { "accent text on panel (the Clip read-out)", t.accentText, t.panel, text },
        { "accent text on the selected tint (Delta on)", t.accentText, t.selectedTint, text },
        { "accent text on hover (a ticked menu item)", t.accentText, t.hover, text },
        { "text on the accent fill (the Ceiling chip)", t.onAccent, t.accentFill, text },
        { "caution on surface", t.caution, t.surface, text },
        { "caution on its tint (Bypass on)", t.caution, cautionTint, text },
        { "focus ring on background", t.focus, t.background, graphic },
        { "focus ring on surface", t.focus, t.surface, graphic },
        { "accent line on surface (knob arcs)", t.accentText, t.surface, graphic },
        { "accent line on canvas (the Ceiling's dashed lines)", t.accentText, t.canvas, graphic },
        { "accent line on raised (the Auto Gain lamp lit)", t.accentText, t.raised, graphic },
        { "accent line on a meter track (the Clip bar and its hold line)", t.accentText, t.track, graphic },
        { "waveform peak on canvas", t.signal, t.canvas, graphic },
        { "RMS bar on its track", t.meterRms, t.track, graphic },
    };

    // Light's removed part is outlined, its fill reading too faint on the paper; Dark's needs no edge.
    if (t.removedEdge.isOpaque())
        pairs.push_back ({ "the removed part's edge on canvas", t.removedEdge, t.canvas, graphic });
    else
        pairs.push_back ({ "the removed part (the accent fill) on canvas", t.accentFill, t.canvas, graphic });

    return pairs;
}

} // namespace galena::ui::theme
