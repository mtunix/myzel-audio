#include "dsp/models/mastering/MasteringControls.h"

#include "dsp/models/mastering/MasteringTopology.h"

#include <algorithm>

namespace viridian::dsp::mastering
{

namespace
{
    double pot (const LogRange& range, double value) noexcept
    {
        return std::clamp (range.position (std::max (value, 1.0e-6)), 0.0, 1.0);
    }

    BandPots band (const EqParams& eq, const LogRange& hz, Control freq, Control gain, Control q, bool bell) noexcept
    {
        BandPots p;
        p.freq = pot (hz, eq[freq].value);
        p.gain = std::clamp (0.5 + eq[gain].value / (2.0 * maxGainDb), 0.0, 1.0);
        p.q = pot (bandQ, eq[q].value);
        p.bell = bell;
        return p;
    }
} // namespace

Pots potsFor (const EqParams& eq) noexcept
{
    Pots p;
    p.hpfIn = ! eq[Control::hpfFreq].off;
    p.lpfIn = ! eq[Control::lpfFreq].off;
    if (p.hpfIn)
        p.hpf = pot (hpfHz, eq[Control::hpfFreq].value);
    if (p.lpfIn)
        p.lpf = pot (lpfHz, eq[Control::lpfFreq].value);
    p.low = band (eq, lowHz, Control::lowFreq, Control::lowGain, Control::lowQ, eq[Control::lowShape].value >= 0.5f);
    p.lowMid = band (eq, lowMidHz, Control::lmFreq, Control::lmGain, Control::lmQ, true);
    p.highMid = band (eq, highMidHz, Control::hmFreq, Control::hmGain, Control::hmQ, true);
    p.high = band (eq, highHz, Control::highFreq, Control::highGain, Control::highQ, eq[Control::highShape].value >= 0.5f);
    return p;
}

} // namespace viridian::dsp::mastering
