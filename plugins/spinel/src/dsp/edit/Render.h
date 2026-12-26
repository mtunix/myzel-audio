#pragma once

#include "dsp/edit/Plan.h"

#include <algorithm>
#include <cmath>

namespace spinel::edit
{

/** The gains of a splice's two sides at sample `t` of song time. */
struct FadeGains
{
    float before = 1.0f, after = 0.0f;
};

inline FadeGains fadeAt (const Splice& s, std::int64_t t) noexcept
{
    const auto begin = s.at - s.fade / 2;
    if (t < begin)
        return {};
    if (t >= begin + s.fade)
        return { 0.0f, 1.0f };
    const auto x = (static_cast<double> (t - begin) + 0.5) / s.fade;
    if (s.equalPower)
    {
        const auto angle = x * 1.5707963267948966;
        return { static_cast<float> (std::cos (angle)), static_cast<float> (std::sin (angle)) };
    }
    const auto smooth = x * x * (3.0 - 2.0 * x);
    return { static_cast<float> (1.0 - smooth), static_cast<float> (smooth) };
}

/** Plays a plan over a whole take in memory: the tools' and the tests' reference for the live player. */
inline void renderPlan (const Plan& plan, const float* in, float* out, int numSamples)
{
    const auto at = [&] (std::int64_t i) { return i >= 0 && i < numSamples ? in[i] : 0.0f; };
    std::size_t next = 0;
    int offset = 0;
    for (std::int64_t t = 0; t < numSamples; ++t)
    {
        if (next < plan.size() && t >= plan[next].at - plan[next].fade / 2)
        {
            const auto& s = plan[next];
            const auto g = fadeAt (s, t);
            out[t] = g.before * at (t + s.before) + g.after * at (t + s.after);
            if (t + 1 >= s.at - s.fade / 2 + s.fade)
            {
                offset = s.after;
                ++next;
            }
            continue;
        }
        out[t] = at (t + offset);
    }
}

} // namespace spinel::edit
