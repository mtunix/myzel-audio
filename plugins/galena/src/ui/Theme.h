#pragma once

#include "common/ui/workbench/Theme.h"

#include <vector>

namespace galena::ui
{

using namespace myzel::workbench;

namespace theme
{
    using namespace myzel::workbench::theme;

    /** Every text and mark pairing the editor draws, with the ratio it must meet (src/ui/DESIGN.md, Contrast). */
    std::vector<ContrastPair> contrastPairs (const Tokens&);

    /** The removed part's fill strength in the scope while Bypass is on: what Galena would take, not taking it now. */
    inline constexpr float bypassedRemovedAlpha = 0.4f;
}

} // namespace galena::ui
