#pragma once

#include "common/ui/workbench/Theme.h"

namespace basalt::ui
{

using namespace myzel::workbench;

/** Basalt draws with the lane palette alone (src/ui/DESIGN.md, Tokens). */
namespace theme
{
    using namespace myzel::workbench::theme;

    /** The reduction's strength while Bypass is on: what Basalt would take, not taking it now. */
    inline constexpr float bypassedAlpha = 0.4f;

    /** The timeline's peaks: on a dB scale a level fills most of the plot, so only its RMS core takes the full tone. */
    inline constexpr float peakAlpha = 0.5f;

    /** The reduction's and the lift's fill over the waveform, which stays readable through it. */
    inline constexpr float reductionAlpha = 0.45f;
}

} // namespace basalt::ui
