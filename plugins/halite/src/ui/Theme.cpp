#include "ui/Theme.h"

// Halite's name and accent: amber, the Ess band (src/ui/DESIGN.md, Identity). Light splits it (PLAN.md, N7).
const myzel::workbench::Brand& myzel::workbench::brand()
{
    using C = juce::Colour;
    static const Brand b { "Halite", HALITE_VERSION_STRING,
                           { C (0xfff0b44c), C (0xfff0b44c), C (0x00000000), C (0xff2a2418) },
                           { C (0xfff2b44a), C (0xff8f5600), C (0xff8f5600), C (0xfffdf3e1) } };
    return b;
}

namespace halite::ui
{

namespace
{
    using C = juce::Colour;

    Tokens withHarsh (ThemeName name, C fill, C text)
    {
        Tokens t;
        static_cast<myzel::workbench::Tokens&> (t) = myzel::workbench::theme::tokens (name);
        t.harshFill = fill;
        t.harshText = text;
        return t;
    }
}

namespace theme
{
    const Tokens& tokens (ThemeName name) noexcept
    {
        static const Tokens dark = withHarsh (ThemeName::dark, C (0xffc06a2e), C (0xffde8240)),
                            light = withHarsh (ThemeName::light, C (0xffd9783c), C (0xff7a3212));
        return name == ThemeName::light ? light : dark;
    }

    const Tokens& current() noexcept { return tokens (currentName()); }

    std::vector<ContrastPair> contrastPairs (const Tokens& t)
    {
        constexpr double text = 4.5, graphic = 3.0;
        const auto cautionTint = t.surface.interpolatedWith (t.caution, 0.14f);
        const auto learnRemainder = t.surface.overlaidWith (t.accentFill.withMultipliedAlpha (progressRemainderAlpha));
        const auto dimmedHarshChip = t.background.overlaidWith (t.harshFill.withMultipliedAlpha (dimmedChipAlpha));
        // Light's raised is white, so an "on" button falls back to the well there (draw::onFill).
        const auto onButton = t.trackActive == t.raised ? t.track : t.trackActive;

        std::vector<ContrastPair> pairs {
            { "text on background", t.text, t.background, text },
            { "text on surface", t.text, t.surface, text },
            { "text on raised", t.text, t.raised, text },
            { "text on canvas", t.text, t.canvas, text },
            { "text on panel", t.text, t.panel, text },
            { "text on a chosen segment", t.text, t.trackActive, text },
            { "text on hover", t.text, t.hover, text },
            { "text on a selected row", t.text, t.selectedTint, text },
            { "secondary on background", t.secondary, t.background, text },
            { "secondary on surface", t.secondary, t.surface, text },
            { "secondary on raised", t.secondary, t.raised, text },
            { "secondary on canvas", t.secondary, t.canvas, text },
            { "secondary on panel", t.secondary, t.panel, text },
            { "secondary on a segment well", t.secondary, t.track, text },
            { "secondary on a selected row", t.secondary, t.selectedTint, text },
            { "secondary on a hovered row", t.secondary, t.hover, text },
            { "Ess text on a hovered row", t.accentText, t.hover, text },
            { "Ess text on background", t.accentText, t.background, text },
            { "Ess text on surface", t.accentText, t.surface, text },
            { "Ess text on raised", t.accentText, t.raised, text },
            { "Ess text on canvas", t.accentText, t.canvas, text },
            { "Ess text on panel (also the histogram's threshold, knocked out of the bars)", t.accentText, t.panel, text },
            { "Ess text on the selected tint (a selected pill, freeze held)", t.accentText, t.selectedTint, text },
            { "Harsh text on background", t.harshText, t.background, text },
            { "Harsh text on surface", t.harshText, t.surface, text },
            { "Harsh text on canvas", t.harshText, t.canvas, text },
            { "Harsh text on panel", t.harshText, t.panel, text },
            { "Harsh text on a selected pill", t.harshText, t.selectedTint, text },
            { "a lit Ess solo's letter (surface on the Ess ink)", t.surface, t.accentText, text },
            { "a lit Harsh solo's letter (surface on the Harsh ink)", t.surface, t.harshText, text },
            { "a dimmed lit Harsh solo's letter on its well", t.harshText, t.track, text },
            { "a hovered solo's letter on its well", t.text, t.track, text },
            { "text on the Ess fill (Learn, chips)", t.onAccent, t.accentFill, text },
            { "text on the Harsh fill (chips)", t.onAccent, t.harshFill, text },
            { "text on the dimmed Harsh chip (Harsh off)", t.text, dimmedHarshChip, text },
            { "text on an 'on' tool, menu or More button", t.text, onButton, text },
            { "text on Learn's part still to come (listening)", t.text, learnRemainder, text },
            { "caution on surface", t.caution, t.surface, text },
            { "caution on its tint (Bypass on)", t.caution, cautionTint, text },
            { "focus ring on background", t.focus, t.background, graphic },
            { "focus ring on surface", t.focus, t.surface, graphic },
            { "Ess line on surface (knob arcs)", t.accentText, t.surface, graphic },
            { "Harsh line on surface (knob arcs, the switch on)", t.harshText, t.surface, graphic },
            { "Harsh line on raised (the pill's dot, the switch on a pill)", t.harshText, t.raised, graphic },
            { "Ess line on background (threshold, Cloud stems)", t.accentText, t.background, graphic },
            { "Ess line on canvas (the cut curve, handles)", t.accentText, t.canvas, graphic },
            { "Harsh line on canvas (its curve and handle)", t.harshText, t.canvas, graphic },
            { "spectrum output line on canvas", t.signalLine, t.canvas, graphic },
            { "waveform on background", t.signal, t.background, graphic },
            { "histogram bars under the threshold on panel", t.signal, t.panel, graphic },
            { "RMS bar on its track", t.meterRms, t.track, graphic },
            { "Ess cut bar on its track", t.accentText, t.track, graphic },
            { "Harsh cut bar on its track", t.harshText, t.track, graphic },
        };

        // Light's removed part is outlined because its fill reads too faint on the background; Dark's needs no edge.
        if (t.removedEdge.isOpaque())
            pairs.push_back ({ "the removed part's edge on background", t.removedEdge, t.background, graphic });

        return pairs;
    }
}

} // namespace halite::ui
