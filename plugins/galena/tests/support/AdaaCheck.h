#pragma once

// ADAA1 and ADAA2 against the exact reference (src/dsp/clip/NOTES.md, Ill-conditioning; Gates, the
// ADAA self-test): the worst error per class of input. Checked by tests/ClipTests.cpp "[adaa]" and
// GalenaMeasure's self-test.

#include "dsp/Modes.h"

namespace galena::measure
{

struct AdaaErrors
{
    double uniform = 0.0;           // inputs uniform in [−3, 3]
    double nearBoundaries = 0.0;    // points and spacings 10⁻¹² … 10⁻² from ±t, ±e, ±1, 0
    double fallback = 0.0;          // ADAA2 only: d within 10⁻⁷ of a, the |d − a| < ε2 fallback
    double nearEpsilon = 0.0;       // spacings either side of ε (ADAA1 10⁻⁸ … 10⁻⁴, ADAA2 10⁻⁷ … 10⁻³)
    double largest = 0.0;           // the largest |value| over the boundary and ε samples: at most 1, the bound
};

AdaaErrors adaa1Errors (Mode, int trials = 20000);
AdaaErrors adaa2Errors (Mode, int trials = 20000);

} // namespace galena::measure
