#pragma once

#include "common/ui/Theme.h"
#include "dsp/ModelInfo.h"

#include <array>
#include <cmath>

namespace viridian::ui
{

// The shared UI kit (theme, knobs, keys, header parts) is used unqualified throughout the UI.
using namespace myzel::ui;

/**
    Colours of Viridian's own displays: the curve window and the Advanced deck. The kit colours (a
    deep viridian panel with pale silkscreen, graphite knobs, a dark green header rail and a single
    amber accent) are Theme::palette(). See src/ui/DESIGN.md.
*/
struct Extras
{
    // Curve window (glass)
    juce::Colour bezel, bezelInner;
    juce::Colour screenTop, screenBottom, screenGrid, screenGridZero, screenText, screenTextDim;

    // Advanced deck
    juce::Colour drawerValue;
};

/** What a curve window draws with, on the panel's glass and on the studio's flat card. */
struct CurveColours
{
    juce::Colour sum, sumGlow, slot, slotFill;
    juce::Colour postFill, postLine, preLine;
    juce::Colour node, nodeText, nodeIdle;
};

struct Theme : myzel::ui::Theme
{
    static const Extras& extras() noexcept;
    static const CurveColours& curveOnGlass() noexcept;
    static const CurveColours& curveOnCard() noexcept;
};

namespace metrics
{
    using namespace myzel::ui::metrics;

    inline constexpr int baseWidth  = 1088;
    inline constexpr int baseHeight = 640;

    inline constexpr float deckLegendSize = 11.0f;
    inline constexpr float deckValueSize  = 11.5f;
}

/** Fixed positions of every control, in base coordinates (the layout grid, see DESIGN.md). */
namespace layout
{
    using R = juce::Rectangle<float>;
    using P = juce::Point<float>;

    // The curve window over six slot columns of 130 (x 20 ... 800); the model keys beside the
    // window and the level controls below them (x 834 ... 1060), behind one groove.
    inline constexpr float left = 20.0f, slotWidth = 130.0f;
    inline constexpr float rightX = 834.0f, rightWidth = 226.0f, rightGrooveX = 818.0f;
    inline constexpr float rightCentreX = rightX + rightWidth * 0.5f;

    inline R curveWindow() { return { left, 66.0f, 780.0f, 180.0f }; }

    inline constexpr float slotTitleY = 266.0f;
    inline constexpr float freqRowY = 326.0f, gainRowY = 436.0f, qRowY = 546.0f;
    inline constexpr float slotKnobDiameter = 52.0f;

    inline float slotCentreX (Slot s) { return left + slotWidth * ((float) s + 0.5f); }

    /** Where a knob control sits; the shapes are keys (shapeKey). */
    inline P controlCentre (Control c)
    {
        constexpr auto f = freqRowY, g = gainRowY, q = qRowY;
        constexpr std::array<float, (size_t) numControls> rows { f, f, g, q, f, f, g, q, f, g, q, f, g, q, f, f };
        return { slotCentreX (slotOf (c)), rows[(size_t) c] };
    }

    // LOW and HIGH print their title left of the shape key; the pair is centred on the column.
    inline constexpr float shapeKeyWidth = 58.0f, shapeKeyHeight = 20.0f;
    inline R shapeKey (Slot s) { return { slotCentreX (s) + 1.0f, slotTitleY - shapeKeyHeight * 0.5f, shapeKeyWidth, shapeKeyHeight }; }
    inline R slotTitle (Slot s)
    {
        const auto x = slotCentreX (s);
        if (s == Slot::low || s == Slot::high)
            return { x - 60.0f, slotTitleY - 7.0f, 54.0f, 14.0f };
        return { x - 60.0f, slotTitleY - 7.0f, 120.0f, 14.0f };
    }

    // EQ IN and the Alt key under the two filters, between the gain and the Q row.
    inline constexpr float keyWidth = 72.0f, keyHeight = 48.0f;
    inline constexpr float keyRowY = 0.5f * (gainRowY + qRowY);
    inline R eqInKey() { return R (keyWidth, keyHeight).withCentre ({ slotCentreX (Slot::hpf), keyRowY }); }
    inline R altKey()  { return R (keyWidth, keyHeight).withCentre ({ slotCentreX (Slot::lpf), keyRowY }); }

    // Five model keys as tall together as the curve window.
    inline constexpr float modelKeyGap = 6.0f, modelKeyHeight = 31.0f;
    inline R modelKey (int index)
    {
        // Whole pixels: half ones round to uneven gaps.
        const auto top = std::floor (curveWindow().getY() + 0.5f * (curveWindow().getHeight() - 5.0f * modelKeyHeight - 4.0f * modelKeyGap));
        return { rightX, top + (float) index * (modelKeyHeight + modelKeyGap), rightWidth, modelKeyHeight };
    }

    inline constexpr float driveDiameter = 104.0f;
    inline P driveCentre()  { return { rightCentreX, 352.0f }; }
    /** Under Drive's legend, clear of the scales of Stereo and Output. */
    inline R autoGainKey()  { return R (98.0f, 22.0f).withCentre ({ rightCentreX, 473.0f }); }
    inline P stereoCentre() { return { rightCentreX - 58.0f, qRowY }; }
    inline P outputCentre() { return { rightCentreX + 58.0f, qRowY }; }

    // Advanced deck: a lower section of the instrument; ADVANCED sits on the bottom edge.
    inline constexpr float deckHeight = 120.0f;
    inline R deck() { return { 0.0f, (float) metrics::baseHeight, (float) metrics::baseWidth, deckHeight }; }
    inline R advancedTab (bool open)
    {
        const auto bottom = (float) metrics::baseHeight + (open ? deckHeight : 0.0f);
        return { (float) metrics::baseWidth * 0.5f - 208.0f, bottom - 28.0f, 416.0f, 20.0f };
    }

    /** Knob component bounds include room for the legend underneath. */
    inline R knobBounds (P centre, float diameter)
    {
        const auto pad = diameter * 0.30f;
        return { centre.x - diameter * 0.5f - pad, centre.y - diameter * 0.5f - pad,
                 diameter + 2.0f * pad, diameter + 2.0f * pad };
    }
}

} // namespace viridian::ui
