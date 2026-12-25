#pragma once

#include "dsp/EqParams.h"

namespace viridian::dsp::inductor
{

/** Every control of the networks: switch positions and wipers (0 full cut ... 1 full boost). */
struct Pots
{
    int highPass = 0, lowPass = 0;      // 0: out, then the positions from 1
    int presence = 2, lowCapacitor = 1;
    bool hiQ = false;
    double low = 0.5, mid = 0.5, high = 0.5, midTrim = 0.5;
};

/** The switches a set of networks is built for; the low shelf's capacitors glide instead. */
struct Switches
{
    int highPass = 0, lowPass = 0, presence = 2;
    bool hiQ = false;

    bool operator== (const Switches&) const = default;
};

Pots potsFor (const EqParams&) noexcept;

/** The low shelf's wiper for a shelf height at DC. */
double lowWiper (double db) noexcept;

/** The presence wiper for a height at the tank's resonance. */
double presenceWiper (double db, double windingOhms) noexcept;

/** The high shelf's wiper for a height at 12 kHz, the low shelf centred. */
double highWiper (double db) noexcept;

/** Builds highWiper()'s table; call once off the audio thread. */
void prepareLaws();

} // namespace viridian::dsp::inductor
