#pragma once

#include <cmath>

namespace viridian
{

/**
    A sample as the meters, the spectrum and Drive's caption count it. What no signal reaches (not
    finite, or past +80 dBFS, where the chain clamps its input too) counts as silence: it would
    stand in the displays long after it has passed. The audio itself is the chain's to clean.
*/
inline float measured (float sample) noexcept
{
    return std::abs (sample) <= 1.0e4f ? sample : 0.0f;     // NaN fails the comparison
}

} // namespace viridian
