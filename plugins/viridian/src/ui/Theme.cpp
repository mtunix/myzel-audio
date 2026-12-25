#include "ui/Theme.h"

#include "common/ui/StudioTheme.h"

namespace viridian::ui
{

namespace
{
    using C = juce::Colour;

    Palette makePalette()
    {
        Palette p;

        // Deep viridian powder coat: blue-green, barely lit from the top-left.
        p.panelTop        = C (0xff1d5146);
        p.panelBottom     = C (0xff17443a);
        p.panelGrain      = C (0xffffffff);
        p.panelVignette   = C (0xff03110d);
        p.panelEdgeLight  = C (0x40ffffff);

        // Pale silkscreen with a soft drop shadow. legend >= 7:1 on the panel, legendDim >= 4.5:1.
        p.legend          = C (0xffeff8f3);
        p.legendDim       = C (0xffb9d8cb);
        p.legendShadow    = C (0x14ffffff);
        p.legendLight     = C (0x5c00140d);
        p.grooveDark      = C (0x8c04190f);
        p.grooveLight     = C (0x2effffff);

        p.wellFill        = C (0xff0f322a);
        p.wellShadow      = C (0xd0020e0a);
        p.wellLip         = C (0x40ffffff);

        // Dark green rail and key caps: the family's dark surfaces, tinted viridian.
        p.headerTop       = C (0xff16241f);
        p.headerBottom    = C (0xff111d19);
        p.headerLegend    = C (0xffe5f1ec);
        p.headerLegendDim = C (0xff8fa79d);
        p.displayGlass    = C (0xff0a1411);
        p.displayText     = C (0xffeaf5f0);
        p.displayTextDim  = C (0xff80978e);
        p.keyTop          = C (0xff33443d);
        p.keyBottom       = C (0xff25332d);
        p.keyText         = C (0xffcfdfd8);
        p.keyTextActive   = C (0xfff6fcf9);

        // Graphite knobs with cool aluminium caps.
        p.skirtLight      = C (0xff3a403d);
        p.skirtDark       = C (0xff0c100e);
        p.capLight        = C (0xffe0e6e3);
        p.capDark         = C (0xff69736e);
        p.pointer         = C (0xfff4f9f6);
        p.tickMajor       = C (0xffe2f1ea);
        p.tickMinor       = C (0x99bcdccf);

        // The only accent: amber, the old panel lamp, for lamps and active states.
        p.accentCore      = C (0xfffff4d6);
        p.accent          = C (0xffffc55a);
        p.accentDeep      = C (0xff9a6412);
        p.lensOff         = C (0xff101d18);
        p.lensOffRim      = C (0xff050c09);

        p.focus           = C (0xffffd98f);
        p.focusOnDark     = C (0xffffc55a);
        p.bubbleFill      = C (0xff101c18);
        p.bubbleEdge      = C (0x40ffffff);
        p.overlayDim      = C (0x8a04110c);
        p.danger          = C (0xffff9d8f);   // destructive dialog actions and errors only
        p.caution         = C (0xffff7b62);   // Bypass: vermilion, never used for "on"
        p.cautionDeep     = C (0xff4a2620);

        p.tickShadow      = p.legendLight;
        p.primaryTop      = p.accentDeep;
        p.primaryBottom   = p.accentDeep.darker (0.35f);
        return p;
    }

    Extras makeExtras()
    {
        Extras p;
        p.bezel           = C (0xff131d19);
        p.bezelInner      = C (0xff030706);
        p.screenTop       = C (0xff0c1916);
        p.screenBottom    = C (0xff060e0c);
        p.screenGrid      = C (0x1cb4e6d2);
        p.screenGridZero  = C (0x4cb4e6d2);
        p.screenText      = C (0xffcde6db);
        p.screenTextDim   = C (0xff7d978c);
        p.drawerValue     = C (0xfff4faf7);
        return p;
    }

    CurveColours makeCurveOnGlass()
    {
        CurveColours c;
        c.sum       = C (0xffffd27a);
        c.sumGlow   = C (0xffffb43c);
        c.slot      = C (0x80a9dcc8);
        c.slotFill  = C (0x1ea9dcc8);
        c.postFill  = C (0x4c3f9c80);
        c.postLine  = C (0xa06cc7aa);
        c.preLine   = C (0xb0d6dedb);   // neutral: no band curve is grey
        c.node      = c.sum;
        c.nodeText  = C (0xff1a1206);
        c.nodeIdle  = C (0xff86a297);
        return c;
    }

    PanelLook makeLook()
    {
        PanelLook l;
        l.lightFalloff     = 0.10f;
        l.grain            = 0.026f;
        l.grainSeed        = 0x71d1;
        l.vignetteEdge     = 0.16f;
        l.vignetteMid      = 0.03f;
        l.tickShadowOffset = { 0.3f, 0.8f };
        l.tickShadowMajor  = 1.4f;
        l.tickShadowMinor  = 1.0f;
        l.hoverRing        = 0.22f;
        l.hoverRingDrag    = 0.40f;
        // EQ IN and Alt (48 px, as Cerulean's keys): lamp and label caps centred as a group.
        l.keyLookHeight    = layout::keyHeight;
        l.keyLedY          = 17.5f;
        l.keyLabelY        = 33.0f;
        return l;
    }

    StudioPalette makeStudio()
    {
        StudioPalette p;

        // Flat dark green-grey: cards a step lighter than the ground, hairline edges.
        p.background      = C (0xff0c1512);
        p.card            = C (0xff13201b);
        p.cardEdge        = C (0xff22362f);
        p.inset           = C (0xff09110e);
        p.insetEdge       = C (0xff1d2f28);
        p.hover           = C (0xff1a2c25);

        p.text            = C (0xffe5f0eb);
        p.textDim         = C (0xffa1b6ad);
        p.textFaint       = C (0xff859b91);
        p.title           = C (0xff8da39a);

        p.track           = C (0xff243a32);
        p.trackFill       = C (0xffa9741f);
        p.trackFillEdge   = C (0xffffc55a);
        p.marker          = C (0xff567066);
        p.chipOff         = C (0xff1e302a);
        p.chipOffText     = C (0xffa1b6ad);

        p.accent          = C (0xffffc55a);
        p.accentDeep      = C (0xff865711);   // lit chips: white text >= 4.5:1
        p.accentSoft      = C (0x33a9741f);
        p.accentText      = C (0xff1a1206);

        p.grid            = C (0x1cb4e6d2);
        p.gridText        = C (0xff879e94);

        p.meterBack       = C (0xff070e0b);
        p.meterFill       = C (0xff58b395);
        p.meterHot        = C (0xffffc55a);
        p.meterClip       = C (0xffff7b62);
        p.meterPeak       = C (0xffdcf3ea);
        p.reduction       = C (0xffffc55a);
        p.caution         = C (0xffff7b62);
        p.cautionDeep     = C (0xff4a2620);
        return p;
    }
}

const Extras& Theme::extras() noexcept
{
    static const Extras extras = makeExtras();
    return extras;
}

const CurveColours& Theme::curveOnGlass() noexcept
{
    static const CurveColours c = makeCurveOnGlass();
    return c;
}

const CurveColours& Theme::curveOnCard() noexcept
{
    static const CurveColours c = []
    {
        auto flat = makeCurveOnGlass();
        flat.sumGlow = juce::Colours::transparentBlack;
        flat.sum = studio().accent;
        flat.node = studio().accent;
        return flat;
    }();
    return c;
}

} // namespace viridian::ui

// The kit colours: declared in common/ui/Theme.h, defined here for this plugin.
const myzel::ui::Palette& myzel::ui::Theme::palette() noexcept
{
    static const Palette palette = viridian::ui::makePalette();
    return palette;
}

const myzel::ui::PanelLook& myzel::ui::Theme::look() noexcept
{
    static const PanelLook look = viridian::ui::makeLook();
    return look;
}

const myzel::ui::StudioPalette& myzel::ui::Theme::studio() noexcept
{
    static const StudioPalette s = viridian::ui::makeStudio();
    return s;
}
