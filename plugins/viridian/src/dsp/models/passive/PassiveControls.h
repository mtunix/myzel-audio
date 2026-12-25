#pragma once

#include "dsp/ModelInfo.h"
#include "dsp/models/EqModel.h"

#include <cmath>

namespace viridian::dsp::passive
{

/** The networks' pots as the resistance in circuit (0 ... 1) and the switches' positions, for one channel. */
struct Pots
{
    double lowBoost = 0.0, lowAtten = 0.0, highBoost = 0.0, bandwidth = 0.5, highAtten = 0.0, dip = 0.0;
    int lowFreq = 2, highFreq = 3, attenFreq = 1, dipFreq = 4;
    double lowTrim = 0.5, highTrim = 0.5, dipTrim = 0.5;
};

/** No switch changes the circuit: every one swaps a part, which glides (Network). */
struct Switches
{
    bool operator== (const Switches&) const = default;
};

/** An audio (log) taper: 15 % of the resistance at mid-travel. */
inline double audioTaper (double x) noexcept
{
    constexpr double base = (0.85 / 0.15) * (0.85 / 0.15);
    return (std::pow (base, x) - 1.0) / (base - 1.0);
}

Pots potsFor (const EqParams&) noexcept;

} // namespace viridian::dsp::passive
