#pragma once

#include "common/ui/workbench/Raster.h"
#include "ui/DisplayScales.h"

#include <limits>

namespace halite::ui
{

/** What one pixel column of a waveform view shows: the Timeline's from its records, Blocks' from the scanned song. */
struct WaveColumn
{
    bool any = false;                                       // nothing known: ground and grid alone
    float in = 0.0f, out = 0.0f, core = 0.0f;               // linear: the input's and the output's peak, the output's level inside it
    float cut = 0.0f, harsh = 0.0f;                         // dB ≥ 0
    float s = std::numeric_limits<float>::quiet_NaN();      // NaN where S is unknown or under the axis
};

/**
    Draws such columns into an opaque image's pixels, each whole in itself (ground, grid, data) but for the lines that
    join the column before (src/ui/DESIGN.md, Display, Parts: Timeline).
*/
class WavePainter
{
public:
    /** The image's row 0 is the plot's top; `scale` its physical pixels to a logical one. */
    WavePainter (juce::Image::BitmapData&, const scales::TimelineGeometry&, float scale);

    /** The column left of the first one drawn: what its lines join. */
    void startAfter (const WaveColumn& before);

    void draw (int x, const WaveColumn&, bool onGrid);

private:
    float inHalfOf (const WaveColumn&) const noexcept;
    float outHalfOf (const WaveColumn&) const noexcept;
    float cutDepthOf (const WaveColumn&) const noexcept;
    float edgeHalfOf (const WaveColumn&) const noexcept;
    float cutEdgeOf (const WaveColumn&) const noexcept;
    void span (int x, float y0, float y1, juce::PixelARGB colour) { myzel::workbench::raster::blendSpan (bits, x, y0, y1, colour); }

    juce::Image::BitmapData& bits;
    const scales::TimelineGeometry geo;
    const float scale;

    // In the image's physical rows.
    float centre, halfHeight, bottom, cutPx, harshPx, coreFrom, lineHalf, edgeWidth, fadeTop, fadeBottom;
    bool edged;
    juce::PixelARGB essRemoved, harshRemoved, cutFill, harshFill, signal, core, background, grid, removedEdge, sLine;

    float previousS, previousEdge, previousCutEdge;
};

} // namespace halite::ui
