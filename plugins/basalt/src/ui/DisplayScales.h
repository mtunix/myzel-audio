#pragma once

#include <juce_graphics/juce_graphics.h>

#include <cstdint>
#include <utility>

// The display's mappings, apart from any component so they can be tested (src/ui/DESIGN.md, The ruler).

namespace basalt::ui
{

/**
    The one dB ruler every part of the display shares: 0 dBFS near the top, −60 at the bottom. The
    histogram, the timeline, the curve's output axis and the meters are as tall as each other, so a
    level sits at the same height in all four, and a dB of reduction is as long as a dB of level.
*/
struct Ruler
{
    float top = 10.0f, bottom = 100.0f;

    static constexpr float lowDb = -60.0f;
    static constexpr float topMargin = 10.0f, axisHeight = 20.0f;

    static Ruler forHeight (float height) noexcept
    {
        return { topMargin, std::max (topMargin + 1.0f, height - axisHeight) };
    }

    float height() const noexcept { return bottom - top; }
    float pxPerDb() const noexcept { return height() / -lowDb; }

    /** A level over 0 runs into the margin; under −60 it sits on the bottom. */
    float yOf (float db) const noexcept { return std::clamp (top - db * pxPerDb(), 0.0f, bottom); }

    /** Clamped to −60 … 0. */
    float dbAt (float y) const noexcept { return std::clamp ((top - y) / pxPerDb(), lowDb, 0.0f); }

    /** Lines every so many dB: 6 where they keep 24 px apart, else 12. */
    int gridStep() const noexcept { return 6.0f * pxPerDb() >= 24.0f ? 6 : 12; }
};

/**
    Records onto pixel columns in integer arithmetic (Halite's ColumnMap): a column holds the same
    records however it was reached, which is what lets a scrolled image equal a full redraw. A column
    covers at least `minRecords` records ending with its own, so a bass reads as a level, not a comb.
*/
struct ColumnMap
{
    std::int64_t span = 1;      // records in the window
    int columns = 1;
    int minRecords = 1;

    static ColumnMap make (float seconds, double recordsPerSecond, int columns);

    std::int64_t columnOf (std::int64_t record) const noexcept;
    std::int64_t firstRecordOf (std::int64_t column) const noexcept;

    /** The records [first, second) a column summarises. */
    std::pair<std::int64_t, std::int64_t> recordsOf (std::int64_t column) const noexcept;

    /** The newest column all of whose records are in, given the newest record. */
    std::int64_t endColumn (std::int64_t newestRecord) const noexcept { return columnOf (newestRecord + 1) - 1; }

    bool operator== (const ColumnMap&) const = default;

    static constexpr double envelopeSeconds = 0.020;
};

/** 20·log10 of a linear magnitude, −100 at the least. */
float toDb (double linear) noexcept;

/** 10·log10 of a mean square on the plain dBFS scale, −100 at the least. */
float powerToDb (double meanSquare) noexcept;

inline constexpr float floorDb = -100.0f;

} // namespace basalt::ui
