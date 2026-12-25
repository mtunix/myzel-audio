#pragma once

#include <array>
#include <cstddef>

namespace viridian::dsp::passive
{

/**
    The make-up amplifier's transfer curve: two push-pull stages (12AX7, then a 12AU7 pair on the
    output transformer's centre-tapped primary) solved with Koren's triode equations and grid
    conduction, then the feedback loop closed around them (NOTES.md, "Amplifier and transformers").
    Volts at the output for volts wanted there: slope 1 at 0. The curve is solved once per process.

    What is left out: the memory of the cathode and coupling capacitors (bias shift after a loud
    passage), which would need the eight valve ports solved every sample.
*/
class ValveCurve
{
public:
    /** Solves the curve on the first call (some milliseconds: not real-time safe). */
    static const ValveCurve& get();

    /** The curve's distance from the straight line, y (x) - x. */
    double residual (double x) const noexcept;

    /** The residual's integral from 0. */
    double integral (double x) const noexcept;

    double output (double x) const noexcept { return x + residual (x); }

    /** The feedback loop's gain at rest. */
    double loopGain() const noexcept { return loop; }

    static constexpr double range = 80.0;       // V, both ways; beyond, the output stands still

private:
    static constexpr int cells = 2048;
    static constexpr double step = 2.0 * range / cells;

    struct Cell
    {
        std::array<double, 4> c {};             // the residual over t = 0 ... 1
        double integral = 0.0;                  // at t = 0
    };

    ValveCurve();

    std::array<Cell, (std::size_t) cells> table {};
    double lowEnd = 0.0, highEnd = 0.0, lowIntegral = 0.0, highIntegral = 0.0, loop = 0.0;
};

} // namespace viridian::dsp::passive
