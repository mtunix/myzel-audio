#pragma once

// What Character's gates measure with (CharacterGates.cpp). Internal to support/.

#include "support/Gates.h"

#include <vector>

namespace basalt::measure
{

/**
    The largest bin up to 20 kHz that is no harmonic of the fundamental, against the fundamental.
    `power` holds half a spectrum's bins; the size is coherent with the tone.
*/
double worstAliasDbc (const std::vector<double>& power, int fundamentalBin, double rate, double* atHz = nullptr);

/** The A-weighted noise-to-mask ratio of what is no harmonic (character/NOTES.md, The ANMR procedure), full scale at `fullScaleSpl`. */
double anmrDb (const std::vector<double>& power, int fundamentalBin, double rate, double fullScaleSpl);

/** Both on known answers: the A-weighting's table and M0's synthetic aliases. */
std::vector<Row> characterSelfTest();

} // namespace basalt::measure
