#pragma once

#include "dsp/analysis/Analysis.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace spinel::match
{

/**
    What it costs to say that the double sings the lead's frame `lead` that many frames later: about -log of
    how likely it is (NOTES.md, Evidence). A held vowel costs the same over a wide stretch of shifts, a
    consonant only where it is.
*/
class Evidence
{
public:
    Evidence (const analysis::TakeAnalysis& lead, const analysis::TakeAnalysis& dbl, int rangeFrames);

    int frames() const noexcept { return count; }
    int range() const noexcept { return reach; }
    float at (int lead, int shift) const noexcept { return static_cast<float> (cells[cell (lead, shift)]) / perNat; }
    /** Between two whole shifts. */
    float between (int lead, float shift) const noexcept
    {
        const auto s = std::clamp (shift, -static_cast<float> (reach), static_cast<float> (reach));
        const auto below = std::min (reach - 1, static_cast<int> (s + static_cast<float> (reach)) - reach);
        const auto part = s - static_cast<float> (below);
        return (1.0f - part) * at (lead, below) + part * at (lead, below + 1);
    }

private:
    static constexpr float perNat = 16.0f;
    std::size_t cell (int lead, int shift) const noexcept
    {
        return static_cast<std::size_t> (lead) * static_cast<std::size_t> (2 * reach + 1) + static_cast<std::size_t> (shift + reach);
    }

    int count = 0, reach = 0;
    std::vector<std::uint8_t> cells;        // a long take has many
};

} // namespace spinel::match
