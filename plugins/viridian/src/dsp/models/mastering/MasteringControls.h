#pragma once

#include "dsp/EqParams.h"

namespace viridian::dsp::mastering
{

/** One band's pots, 0 ... 1 along the knobs' travel. */
struct BandPots
{
    double freq = 0.5, gain = 0.5, q = 0.5;
    bool bell = true;
};

/** Every control of the network. */
struct Pots
{
    bool hpfIn = false, lpfIn = false;
    double hpf = 0.0, lpf = 1.0;
    BandPots low, lowMid, highMid, high;
};

/** The switches a set of networks is built for. */
struct Switches
{
    bool hpfIn = false, lpfIn = false, lowBell = false, highBell = false;

    bool operator== (const Switches&) const = default;
};

/** The knobs' physical values (ModelInfo's Mastering mapping) to the network's pots. */
Pots potsFor (const EqParams&) noexcept;

} // namespace viridian::dsp::mastering
