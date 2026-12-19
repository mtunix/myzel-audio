#include "ui/views/map/MapGeometry.h"

namespace agate::ui
{

juce::Range<int> MapGeometry::wholeOctaves (juce::Range<int> keys) noexcept
{
    const auto newLo = juce::jlimit (0, 120, keys.getStart() - ((keys.getStart() % 12) + 12) % 12);
    auto newHi = juce::jlimit (newLo + 11, 127, keys.getEnd() - 1);
    newHi = std::min (127, newHi + (11 - newHi % 12));
    return { newLo, newHi + 1 };
}

juce::Range<float> MapGeometry::column (int key) const noexcept
{
    const auto geo = keys();
    auto span = geo.keySpan (key);
    if (! KeyboardStrip::Geometry::isBlack (key))
    {
        // A white key's column ends where the black key beside it begins (the keyboard's look at the black keys).
        if (KeyboardStrip::Geometry::isBlack (key - 1))
            span = span.withStart (std::max (span.getStart(), geo.keySpan (key - 1).getEnd()));
        if (KeyboardStrip::Geometry::isBlack (key + 1))
            span = span.withEnd (std::min (span.getEnd(), geo.keySpan (key + 1).getStart()));
    }
    return span + plot.getX();
}

int MapGeometry::keyAt (float x) const noexcept
{
    if (x < plot.getX())
        return lo;
    if (x >= plot.getRight())
        return hi;

    // The strip's own lookup, in the upper part, where every column is the key under it.
    return keys().keyAt (x - plot.getX(), true);
}

int MapGeometry::velocityAt (float y) const noexcept
{
    const auto row = (int) std::floor ((y - plot.getY()) / rowHeight());
    return juce::jlimit (1, 127, (int) std::lround (velTop) - row);
}

juce::Rectangle<float> MapGeometry::zoneRect (const engine::Zone& z) const noexcept
{
    const auto left = column (z.keyLo).getStart();
    const auto right = column (z.keyHi).getEnd();
    const auto top = rowTop ((float) z.velHi);
    const auto bottom = rowTop ((float) z.velLo) + rowHeight();
    return { left, top, std::max (0.0f, right - left), std::max (0.0f, bottom - top) };
}

} // namespace agate::ui
