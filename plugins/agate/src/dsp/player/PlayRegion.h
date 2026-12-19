#pragma once

#include <cmath>
#include <cstdint>

// The player's plain types, shared by the instrument data (Instrument.h), the engine and the player
// (NOTES.md, State, Position, Loops). Header-only and free of dependencies: INTERFACES.md.

namespace agate::player
{

/** A play position or a ratio in file frames, 32.32 fixed point (NOTES.md, Position). */
using Pos = std::int64_t;

inline constexpr int fracBits = 32;
inline constexpr Pos posOne = Pos (1) << fracBits;

/** llround (frames · 2³²), half away from zero, without the library call: x − trunc (x) is exact (|x| < 2⁶³). */
inline Pos toPos (double frames) noexcept
{
    const auto x = frames * 4294967296.0;
    const auto whole = (std::int64_t) x;
    const auto rest = x - (double) whole;
    return (Pos) (whole + (rest >= 0.5 ? 1 : 0) - (rest <= -0.5 ? 1 : 0));
}
inline std::int64_t intOf (Pos p) noexcept { return p >> fracBits; }      // floor, also below 0
inline Pos wholePos (std::int64_t frame) noexcept { return (Pos) frame << fracBits; }

/** The interpolation tier a voice starts with; the engine picks Render while the host renders offline. */
enum class Tier
{
    draft,
    standard,
    high,
    render
};

enum class LoopMode
{
    off,
    forward,
    reverse,
    alternate
};

enum class LoopCrossfadeShape
{
    equalGain,
    equalPower,
    correlated
};

/** A loop in file frames, `start ≤ ls < le ≤ end`, `0 ≤ crossfade ≤ min (le − ls, ls − start)`. */
struct LoopSpec
{
    LoopMode mode = LoopMode::off;
    std::int64_t start = 0, end = 0;
    std::int64_t crossfade = 0;
    LoopCrossfadeShape shape = LoopCrossfadeShape::equalGain;
    float correlation = 1.0f;       // the r the correlated shape is matched to, −0.5…1
};

/** What the player reads of a zone, resolved by the engine against the file (end never −1 here). */
struct PlayRegion
{
    std::int64_t start = 0, end = 0;            // [start, end)
    std::int64_t fadeIn = 0, fadeOut = 0;       // raised cosine by position, frames
    bool reverse = false;
    LoopSpec loop;
    bool playToEnd = false;                     // on release, leave the loop at its next pass
};

} // namespace agate::player
