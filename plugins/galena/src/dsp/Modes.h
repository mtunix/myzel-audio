#pragma once

// The choice values, in their saved index order (PLAN.md, Parameter IDs). Sessions, presets and
// automation store the index: never reorder, never remove, never insert.

namespace galena
{

/** The clip curve (PLAN.md, Modes). */
enum class Mode
{
    hard = 0,
    soft,
    smooth,
    warm
};

inline constexpr int numModes = 4;

/** The resampling filters (PLAN.md, Controls, Signal flow): the osFilter state. */
enum class OversamplingFilter
{
    linear = 0,
    minimum
};

inline constexpr int numOversamplingFilters = 2;

/** osLive and osRender hold a factor index: Off, 2x, 4x, 8x, 16x, 32x. */
inline constexpr int numOversamplingFactors = 6;

/** The oversampling factor of an index: 1 (Off), 2, 4, 8, 16, 32. */
inline constexpr int oversamplingFactor (int index) noexcept { return 1 << index; }

/** The oversampling state (not host parameters; PLAN.md, Parameter IDs, Settled 28). */
struct OversamplingSettings
{
    int live = 2;       // 4x
    int render = 4;     // 16x
    OversamplingFilter filter = OversamplingFilter::linear;
};

} // namespace galena
