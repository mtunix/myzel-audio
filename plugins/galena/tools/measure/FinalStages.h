#pragma once

#include "support/Measure.h"

namespace galena::measure
{

/**
    The final-stage study (src/dsp/clip/NOTES.md, Final stages against the safety clip; issue #52):
    candidates for the stage after the down-sampler, applied to what the safety clip sees, read for
    aliasing, sample and true peak, level and residue. Study code: the shipped chain is untouched.
    Writes finalstages.csv, finalstages_sines.csv and, in full, finalstages_cpu.csv to o.outDir; every
    row it returns is reported.
*/
std::vector<Row> finalStages (const Options&);

} // namespace galena::measure
