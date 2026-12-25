#include "dsp/models/passive/PassiveControls.h"

#include <algorithm>

namespace viridian::dsp::passive
{

Pots potsFor (const EqParams& eq) noexcept
{
    auto dial = [&] (Control c) { return std::clamp ((double) eq[c].value / 10.0, 0.0, 1.0); };
    auto detent = [&] (Control c) { return std::max (0, eq[c].detent); };
    Pots p;
    p.lowFreq = detent (Control::lowFreq);
    p.lowBoost = audioTaper (dial (Control::lowGain));
    p.lowAtten = audioTaper (dial (Control::lowQ));
    p.dipFreq = detent (Control::lmFreq);
    p.dip = 1.0 - audioTaper (1.0 - dial (Control::lmGain));        // the drawing's reverse log
    p.highFreq = detent (Control::hmFreq);
    p.highBoost = dial (Control::hmGain);
    p.bandwidth = dial (Control::hmQ);
    p.attenFreq = detent (Control::highFreq);
    p.highAtten = dial (Control::highGain);
    return p;
}

} // namespace viridian::dsp::passive
