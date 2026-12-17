#include "common/ui/workbench/Theme.h"

#include "common/ui/StudioTheme.h"

#include <MyzelAssets.h>
#include <WorkbenchAssets.h>

namespace myzel::workbench
{

namespace
{
    using C = juce::Colour;

    // The lane palette (common/DESIGN.md, Workbench, Lane palette): Halite's amber and Harsh, and the categorical set
    // "Stepped" (issue #71), whose lightness alternates so neighbours differ in brightness as well as hue.
    constexpr std::array<juce::uint32, Tokens::categoryCount> categoryFill { 0xff98dbff, 0xff9576dc, 0xff70ddb1, 0xff6fa7ee, 0xfff594c3, 0xffcef682 };
    constexpr std::array<juce::uint32, Tokens::categoryCount> categoryInkLight { 0xff00729b, 0xff532796, 0xff047554, 0xff0053a4, 0xffa42c71, 0xff557200 };

    Tokens makeDark()
    {
        Tokens t;
        t.background   = C (0xff0e121b);
        t.surface      = C (0xff131927);
        t.raised       = C (0xff1b2234);
        t.line         = C (0xff283047);
        t.text         = C (0xffe8eaf0);
        t.secondary    = C (0xff99a1b4);
        t.signal       = C (0xff5c6684);
        t.signalFill   = C (0xff1a2132);
        t.signalCore   = C (0xff8f97ad);
        t.accentFill   = C (0xfff0b44c);
        t.accentText   = C (0xfff0b44c);
        t.removedEdge  = C (0x00000000);
        t.secondFill   = C (0xffc06a2e);
        t.secondText   = C (0xffde8240);

        t.caution      = C (0xffff7a6e);   // coral red, never an accent
        t.lineSoft     = C (0xff1a2030);
        t.canvas       = C (0xff0b0f17);
        t.panel        = C (0xff111623);
        t.track        = C (0xff0b0f17);
        t.trackActive  = C (0xff242c42);
        t.hover        = C (0xff1f2639);
        t.selectedTint = C (0xff2a2418);
        t.faint        = C (0xff586078);
        t.grid         = C (0xff161c2a);
        t.zeroLine     = C (0xff343d57);
        t.onAccent     = C (0xff0e121b);
        t.signalLine   = C (0xff8f97ad);
        t.meterPeak    = C (0xff3a4462);
        t.meterRms     = C (0xff8f97ad);
        t.focus        = t.accentText;
        t.overlay      = C (0x99000000);

        for (size_t i = 0; i < t.categories.size(); ++i)
            t.categories[i] = { C (categoryFill[i]), C (categoryFill[i]) };
        return t;
    }

    // Light's colours are split (common/DESIGN.md, Workbench, Tokens): the fill only for areas carrying navy text, a dark ink for
    // lines, arcs, handles and accent text, and an ink edge on the removed part, where the fill reads too faint on paper.
    Tokens makeLight()
    {
        Tokens t;
        t.background   = C (0xfff3f4f8);
        t.surface      = C (0xfffafbfd);
        t.raised       = C (0xffffffff);
        t.line         = C (0xffd8dce6);
        t.text         = C (0xff141a2b);
        t.secondary    = C (0xff525a6f);
        t.signal       = C (0xff7d87a3);
        t.signalFill   = C (0xffe3e7f0);
        t.signalCore   = C (0xff4f5872);
        t.accentFill   = C (0xfff2b44a);
        t.accentText   = C (0xff8f5600);
        t.removedEdge  = C (0xff8f5600);
        t.secondFill   = C (0xffd9783c);
        t.secondText   = C (0xff7a3212);

        t.caution      = C (0xffb3261e);
        t.lineSoft     = C (0xffe8ebf2);
        t.canvas       = C (0xffeef0f5);
        t.panel        = C (0xfff7f8fb);
        t.track        = C (0xffe6e9f0);
        t.trackActive  = C (0xffffffff);
        t.hover        = C (0xffeceff5);
        t.selectedTint = C (0xfffdf3e1);
        t.faint        = C (0xffa2a9ba);
        t.grid         = C (0xffe5e8ef);
        t.zeroLine     = C (0xffc2c8d6);
        t.onAccent     = C (0xff141a2b);
        t.signalLine   = C (0xff4f5872);
        t.meterPeak    = C (0xffc9cfdd);
        t.meterRms     = C (0xff6b7491);
        t.focus        = t.accentText;
        t.overlay      = C (0x4d141a2b);

        for (size_t i = 0; i < t.categories.size(); ++i)
            t.categories[i] = { C (categoryFill[i]), C (categoryInkLight[i]) };
        return t;
    }

    ThemeName& active()
    {
        static ThemeName name = ThemeName::dark;
        return name;
    }

    // The family kit's colours, for what a workbench plugin links from it (EditorController); rewritten on a theme change.
    myzel::ui::Palette& kitPalette()
    {
        static myzel::ui::Palette p;
        return p;
    }

    void fillKitPalette (const Tokens& t)
    {
        auto& p = kitPalette();
        p.panelTop = p.panelBottom = t.background;
        p.panelGrain = C (0xffffffff);
        p.panelVignette = t.background;
        p.panelEdgeLight = t.line;
        p.legend = t.text;
        p.legendDim = t.secondary;
        p.legendShadow = p.legendLight = C (0x00000000);
        p.grooveDark = t.line;
        p.grooveLight = t.lineSoft;
        p.wellFill = t.track;
        p.wellShadow = C (0x33000000);
        p.wellLip = t.line;
        p.headerTop = p.headerBottom = t.surface;
        p.headerLegend = t.text;
        p.headerLegendDim = t.secondary;
        p.displayGlass = t.raised;
        p.displayText = t.text;
        p.displayTextDim = t.secondary;
        p.keyTop = p.keyBottom = t.raised;
        p.keyText = t.text;
        p.keyTextActive = t.text;
        p.skirtLight = p.skirtDark = p.capLight = p.capDark = t.raised;
        p.pointer = t.text;
        p.tickMajor = t.text;
        p.tickMinor = t.secondary;
        p.tickShadow = C (0x00000000);
        p.accentCore = t.accentText;
        p.accent = p.accentDeep = t.accentFill;
        p.primaryTop = p.primaryBottom = t.accentFill;
        p.lensOff = t.track;
        p.lensOffRim = t.line;
        p.focus = p.focusOnDark = t.focus;
        p.bubbleFill = t.raised;
        p.bubbleEdge = t.line;
        p.overlayDim = t.overlay;
        p.danger = t.caution;
        p.caution = t.caution;
        p.cautionDeep = t.caution.withAlpha (0.2f);
    }

    double luminance (juce::Colour c)
    {
        auto channel = [] (juce::uint8 v)
        {
            const auto s = v / 255.0;
            return s <= 0.03928 ? s / 12.92 : std::pow ((s + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel (c.getRed()) + 0.7152 * channel (c.getGreen()) + 0.0722 * channel (c.getBlue());
    }
}

namespace theme
{
    const Tokens& tokens (ThemeName name) noexcept
    {
        static const Tokens dark = makeDark(), light = makeLight();
        return name == ThemeName::light ? light : dark;
    }

    const Tokens& current() noexcept { return tokens (active()); }
    ThemeName currentName() noexcept { return active(); }

    void apply (ThemeName name)
    {
        active() = name;
        fillKitPalette (tokens (name));
    }

    ThemeName resolve (ThemeChoice choice)
    {
        switch (choice)
        {
            case ThemeChoice::dark:   return ThemeName::dark;
            case ThemeChoice::light:  return ThemeName::light;
            case ThemeChoice::system: break;
        }

        // JUCE reads the desktop's setting on macOS, Windows and Linux desktops that publish it (XSettings).
        return juce::Desktop::getInstance().isDarkModeActive() ? ThemeName::dark : ThemeName::light;
    }

    juce::String toString (ThemeChoice choice)
    {
        switch (choice)
        {
            case ThemeChoice::light:  return "light";
            case ThemeChoice::system: return "system";
            case ThemeChoice::dark:   break;
        }
        return "dark";
    }

    ThemeChoice choiceFromString (const juce::String& s, ThemeChoice fallback)
    {
        if (s == "dark")   return ThemeChoice::dark;
        if (s == "light")  return ThemeChoice::light;
        if (s == "system") return ThemeChoice::system;
        return fallback;
    }

    double contrast (juce::Colour a, juce::Colour b)
    {
        const auto la = luminance (a), lb = luminance (b);
        return (std::max (la, lb) + 0.05) / (std::min (la, lb) + 0.05);
    }

    std::vector<ContrastPair> contrastPairs (const Tokens& t)
    {
        constexpr double text = 4.5, graphic = 3.0;
        const auto cautionTint = t.surface.interpolatedWith (t.caution, 0.14f);
        const auto progressRemainder = t.surface.overlaidWith (t.accentFill.withMultipliedAlpha (progressRemainderAlpha));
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
            { "text on the selected tint", t.text, t.selectedTint, text },
            { "text on an 'on' tool or menu button", t.text, onButton, text },
            { "text on a filled button's part still to come", t.text, progressRemainder, text },
            { "secondary on background", t.secondary, t.background, text },
            { "secondary on surface", t.secondary, t.surface, text },
            { "secondary on raised", t.secondary, t.raised, text },
            { "secondary on canvas", t.secondary, t.canvas, text },
            { "secondary on panel", t.secondary, t.panel, text },
            { "secondary on a segment well", t.secondary, t.track, text },
            { "secondary on hover", t.secondary, t.hover, text },
            { "secondary on the selected tint", t.secondary, t.selectedTint, text },
            { "accent ink on background", t.accentText, t.background, text },
            { "accent ink on surface", t.accentText, t.surface, text },
            { "accent ink on raised", t.accentText, t.raised, text },
            { "accent ink on canvas", t.accentText, t.canvas, text },
            { "accent ink on panel", t.accentText, t.panel, text },
            { "accent ink on hover (a ticked menu item)", t.accentText, t.hover, text },
            { "accent ink on the selected tint", t.accentText, t.selectedTint, text },
            { "accent ink on a meter track", t.accentText, t.track, graphic },
            { "second ink on background", t.secondText, t.background, text },
            { "second ink on surface", t.secondText, t.surface, text },
            { "second ink on raised", t.secondText, t.raised, text },
            { "second ink on canvas", t.secondText, t.canvas, text },
            { "second ink on panel", t.secondText, t.panel, text },
            { "second ink on the selected tint", t.secondText, t.selectedTint, text },
            { "second ink on a meter track", t.secondText, t.track, graphic },
            { "navy on the accent fill (chips, the filled button)", t.onAccent, t.accentFill, text },
            { "navy on the second fill (chips)", t.onAccent, t.secondFill, text },
            { "surface on the accent ink (a lit solo's letter)", t.surface, t.accentText, text },
            { "surface on the second ink (a lit solo's letter)", t.surface, t.secondText, text },
            { "caution on surface (Bypass)", t.caution, t.surface, text },
            { "caution on its tint (Bypass on)", t.caution, cautionTint, text },
            { "focus ring on background", t.focus, t.background, graphic },
            { "focus ring on surface", t.focus, t.surface, graphic },
            { "waveform peak on background", t.signal, t.background, graphic },
            { "waveform peak on canvas", t.signal, t.canvas, graphic },
            { "spectrum line on canvas", t.signalLine, t.canvas, graphic },
            { "RMS bar on its track", t.meterRms, t.track, graphic },
        };

        // Light's removed part is outlined because its fill reads too faint on the paper; Dark's fill reads alone.
        if (t.removedEdge.isOpaque())
        {
            pairs.push_back ({ "the removed part's edge on background", t.removedEdge, t.background, graphic });
            pairs.push_back ({ "the removed part's edge on canvas", t.removedEdge, t.canvas, graphic });
        }
        else
        {
            pairs.push_back ({ "the removed part (the accent fill) on canvas", t.accentFill, t.canvas, graphic });
        }

        for (size_t i = 0; i < t.categories.size(); ++i)
        {
            const auto& c = t.categories[i];
            const juce::String name (categoryNames[i]);
            pairs.push_back ({ name + " ink on background", c.text, t.background, text });
            pairs.push_back ({ name + " ink on surface", c.text, t.surface, text });
            pairs.push_back ({ name + " ink on canvas", c.text, t.canvas, text });
            pairs.push_back ({ name + " ink on panel", c.text, t.panel, text });
            pairs.push_back ({ name + " ink on raised", c.text, t.raised, graphic });
            pairs.push_back ({ "navy on the " + name + " fill", t.onAccent, c.fill, text });
        }

        return pairs;
    }
}

//==============================================================================
namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
}

Fonts::Fonts()
    : regular (load (WorkbenchAssets::InterRegular_ttf, WorkbenchAssets::InterRegular_ttfSize)),
      medium (load (WorkbenchAssets::InterMedium_ttf, WorkbenchAssets::InterMedium_ttfSize)),
      semiBold (load (WorkbenchAssets::InterSemiBold_ttf, WorkbenchAssets::InterSemiBold_ttfSize)),
      monoRegular (load (MyzelAssets::JetBrainsMonoRegular_ttf, MyzelAssets::JetBrainsMonoRegular_ttfSize)),
      monoMed (load (WorkbenchAssets::JetBrainsMonoMedium_ttf, WorkbenchAssets::JetBrainsMonoMedium_ttfSize))
{
}

juce::Font Fonts::sans (float px) const         { return juce::Font (juce::FontOptions (regular).withPointHeight (px)); }
juce::Font Fonts::sansMedium (float px) const   { return juce::Font (juce::FontOptions (medium).withPointHeight (px)); }
juce::Font Fonts::sansSemiBold (float px) const { return juce::Font (juce::FontOptions (semiBold).withPointHeight (px)); }
juce::Font Fonts::mono (float px) const         { return juce::Font (juce::FontOptions (monoRegular).withPointHeight (px)); }
juce::Font Fonts::monoMedium (float px) const   { return juce::Font (juce::FontOptions (monoMed).withPointHeight (px)); }

float textWidth (const juce::Font& font, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (font, text);
}

juce::String fitted (const juce::String& text, const juce::Font& font, float width)
{
    if (textWidth (font, text) <= width)
        return text;

    const juce::String ellipsis (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
    auto cut = text;

    while (cut.isNotEmpty() && textWidth (font, cut.trimEnd() + ellipsis) > width)
        cut = cut.dropLastCharacters (1);

    return cut.isEmpty() ? juce::String() : cut.trimEnd() + ellipsis;
}

juce::String withMinus (const juce::String& s)
{
    if (s.startsWithChar ('-'))
        return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + s.substring (1);
    return s;
}

} // namespace myzel::workbench

// The family kit's colours: declared in common/ui/Theme.h, defined here for every workbench plugin. The workbench
// draws none of the family kit's widgets; the palette follows the workbench theme for anything that might.
const myzel::ui::Palette& myzel::ui::Theme::palette() noexcept
{
    static const bool filled = [] { myzel::workbench::theme::apply (myzel::workbench::theme::currentName()); return true; }();
    juce::ignoreUnused (filled);
    return myzel::workbench::kitPalette();
}

const myzel::ui::PanelLook& myzel::ui::Theme::look() noexcept
{
    static const PanelLook l = []
    {
        PanelLook p;
        p.lightFalloff = 0.0f;
        p.grain = 0.0f;
        p.vignetteEdge = p.vignetteMid = 0.0f;
        return p;
    }();
    return l;
}

// The workbench has no studio view; the family kit's studio pieces are linked but never shown.
const myzel::ui::StudioPalette& myzel::ui::Theme::studio() noexcept
{
    static const StudioPalette s = []
    {
        const auto& t = myzel::workbench::theme::tokens (myzel::workbench::ThemeName::dark);
        StudioPalette p;
        p.background = t.background;
        p.card = t.surface;
        p.cardEdge = t.line;
        p.inset = t.canvas;
        p.insetEdge = t.line;
        p.hover = t.hover;
        p.text = t.text;
        p.textDim = t.secondary;
        p.textFaint = t.faint;
        p.title = t.secondary;
        p.track = t.track;
        p.trackFill = p.trackFillEdge = p.marker = t.text;
        p.chipOff = t.track;
        p.chipOffText = t.secondary;
        p.accent = p.accentDeep = t.accentFill;
        p.accentSoft = t.accentFill.withAlpha (0.25f);
        p.accentText = t.onAccent;
        p.grid = t.grid;
        p.gridText = t.secondary;
        p.meterBack = t.track;
        p.meterFill = p.meterPeak = t.text;
        p.meterHot = t.accentFill;
        p.meterClip = p.caution = t.caution;
        p.reduction = t.accentFill;
        p.cautionDeep = t.caution.withAlpha (0.2f);
        return p;
    }();
    return s;
}
