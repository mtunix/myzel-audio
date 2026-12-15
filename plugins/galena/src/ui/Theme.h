#pragma once

#include "common/ui/workbench/Theme.h"

namespace galena::ui
{

using namespace myzel::workbench;

/** Galena draws with the lane palette alone (src/ui/DESIGN.md, Tokens). */
namespace theme
{
    using namespace myzel::workbench::theme;

    /** The removed part's fill strength in the scope while Bypass is on: what Galena would take, not taking it now. */
    inline constexpr float bypassedRemovedAlpha = 0.4f;
}

} // namespace galena::ui
