#include "ui/WaveColumns.h"

#include "ui/Theme.h"

#include <utility>

namespace halite::ui
{

namespace
{
    constexpr auto none = std::numeric_limits<float>::quiet_NaN();
}

WavePainter::WavePainter (juce::Image::BitmapData& b, const scales::TimelineGeometry& g, float s)
    : bits (b), geo (g), scale (s), previousS (none), previousEdge (none), previousCutEdge (none)
{
    const auto& t = theme::current();
    const auto& axis = geo.sibilance;
    auto row = [this] (float y) { return (y - geo.plot.getY()) * scale; };

    centre = row (geo.centreY);
    halfHeight = geo.halfHeight * scale;
    bottom = row (geo.plot.getBottom());
    cutPx = geo.cutPxPerDb * scale;
    harshPx = geo.harshPxPerDb * scale;

    // Under 4 px of half-height the core and the peak merge: the column is one tone.
    coreFrom = 4.0f * scale;
    lineHalf = 0.65f * scale;

    essRemoved = t.accentFill.withAlpha (0.9f).getPixelARGB();
    harshRemoved = t.secondFill.withAlpha (0.9f).getPixelARGB();
    cutFill = t.accentFill.withAlpha (0.85f).getPixelARGB();
    harshFill = t.secondFill.withAlpha (0.6f).getPixelARGB();
    signal = t.signal.getPixelARGB();
    core = t.signalCore.getPixelARGB();
    background = t.background.getPixelARGB();
    grid = t.grid.getPixelARGB();

    // Light's Ess fill reads 1.7:1 on the paper, so its removed part and its hanging cut take an ink edge one logical
    // px wide; Harsh's deeper fill reads alone as a broad area (PLAN.md, N7; Settled 155, 158).
    removedEdge = t.removedEdge.getPixelARGB();
    edged = t.removedEdge.getAlpha() > 0;
    edgeWidth = scale;

    // The line fades out over the axis' bottom 12 dB (in Voice, under Learn's −24 dB ess floor), so a vowel's
    // low S stays quiet and the line never ends in a bare stroke at the floor.
    sLine = t.text.withAlpha (0.85f).getPixelARGB();
    fadeTop = row (axis.yOf (axis.lowDb + 12.0f));
    fadeBottom = row (axis.yOf (axis.lowDb));
}

float WavePainter::inHalfOf (const WaveColumn& col) const noexcept { return std::min (col.in, 1.0f) * halfHeight; }
float WavePainter::outHalfOf (const WaveColumn& col) const noexcept { return std::max (std::min (col.out, 1.0f) * halfHeight, 0.5f); }
float WavePainter::cutDepthOf (const WaveColumn& col) const noexcept { return std::min (col.cut, 24.0f) * cutPx; }

// The half-height of a column's edged removed part, or none. A part thinner than the edge would be edge alone,
// a dark cap on a vowel's peak, so it has none.
float WavePainter::edgeHalfOf (const WaveColumn& col) const noexcept
{
    const auto inHalf = inHalfOf (col);
    return edged && col.any && col.harsh <= col.cut && inHalf - outHalfOf (col) >= edgeWidth ? inHalf : none;
}

// The hanging cut takes the same edge along its lower outline, where it is at least as deep as the edge.
float WavePainter::cutEdgeOf (const WaveColumn& col) const noexcept
{
    const auto depth = cutDepthOf (col);
    return edged && col.any && depth >= edgeWidth ? depth : none;
}

void WavePainter::startAfter (const WaveColumn& before)
{
    previousS = before.s;
    previousEdge = edgeHalfOf (before);
    previousCutEdge = cutEdgeOf (before);
}

void WavePainter::draw (int x, const WaveColumn& col, bool onGrid)
{
    namespace raster = myzel::workbench::raster;
    raster::fillColumn (bits, x, onGrid ? grid : background);

    const auto before = std::exchange (previousS, col.s);
    const auto edgeHalf = edgeHalfOf (col);
    const auto edgeBefore = std::exchange (previousEdge, edgeHalf);
    const auto cutEdge = cutEdgeOf (col);
    const auto cutEdgeBefore = std::exchange (previousCutEdge, cutEdge);
    if (! col.any)
        return;

    if (col.cut > 0.0f)
        span (x, 0.0f, cutDepthOf (col), cutFill);

    if (! std::isnan (cutEdge))
    {
        const auto deeper = std::isnan (cutEdgeBefore) ? cutEdge : std::max (cutEdge, cutEdgeBefore);
        const auto shallower = std::isnan (cutEdgeBefore) ? cutEdge : std::min (cutEdge, cutEdgeBefore);
        span (x, shallower - edgeWidth, deeper, removedEdge);
    }

    // The removed part takes the colour of the band that took more here (PLAN.md, Colours: Harsh is the deeper accent).
    const auto inHalf = inHalfOf (col), outHalf = outHalfOf (col);
    if (inHalf > outHalf)
        span (x, centre - inHalf, centre + inHalf, col.harsh > col.cut ? harshRemoved : essRemoved);

    // The edge joins the column before inside a removed run, so a steep flank stays outlined; the peak covers its inner side.
    if (! std::isnan (edgeHalf))
    {
        const auto outer = std::isnan (edgeBefore) ? edgeHalf : std::max (edgeHalf, edgeBefore);
        const auto inner = std::isnan (edgeBefore) ? edgeHalf : std::min (edgeHalf, edgeBefore);
        span (x, centre - outer, centre - inner + edgeWidth, removedEdge);
        span (x, centre + inner - edgeWidth, centre + outer, removedEdge);
    }

    // The peak around its core, each pixel drawn once but for the two the core's edges share.
    const auto coreHalf = outHalf >= coreFrom ? std::min (std::min (col.core, 1.0f) * halfHeight, outHalf) : 0.0f;
    if (coreHalf > 0.0f)
    {
        span (x, centre - outHalf, std::ceil (centre - coreHalf), signal);
        span (x, std::floor (centre + coreHalf), centre + outHalf, signal);
        span (x, centre - coreHalf, centre + coreHalf, core);
    }
    else
    {
        span (x, centre - outHalf, centre + outHalf, signal);
    }

    if (col.harsh > 0.0f)
        span (x, bottom - std::min (col.harsh, 12.0f) * harshPx, bottom, harshFill);

    // The line joins the column before it; where it rises from or falls under the floor it runs to the floor,
    // fading out on the way.
    if (! std::isnan (col.s) || ! std::isnan (before))
    {
        auto row = [this] (float y) { return (y - geo.plot.getY()) * scale; };
        const auto y = std::isnan (col.s) ? fadeBottom : row (geo.sibilance.yOf (col.s));
        const auto yBefore = std::isnan (before) ? fadeBottom : row (geo.sibilance.yOf (before));
        raster::blendSpanFading (bits, x, std::min (y, yBefore) - lineHalf, std::max (y, yBefore) + lineHalf, sLine, fadeTop, fadeBottom);
    }
}

} // namespace halite::ui
