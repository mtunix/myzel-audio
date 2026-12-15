#pragma once

#include "common/ui/workbench/Theme.h"

#include <vector>

namespace halite::ui
{

using namespace myzel::workbench;

/** Halite draws with the lane palette: Ess is the accent, Harsh the second accent (src/ui/DESIGN.md, Tokens). */
namespace theme
{
    using namespace myzel::workbench::theme;

    /** The pairings the editor draws beyond the lane palette's, with the ratio each must meet. */
    std::vector<ContrastPair> ownContrastPairs (const Tokens&);

    /** The Harsh threshold chip's fill strength while Harsh is off. */
    inline constexpr float dimmedChipAlpha = 0.6f;
}

} // namespace halite::ui
