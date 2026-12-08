#pragma once

#include "common/dsp/ClassACircuit.h"
#include "dsp/common/BiasRamp.h"
#include "dsp/common/CircuitModel.h"

#include <algorithm>

namespace umber::dsp
{

/**
    Class A: single-ended discrete transistor console stage.

    A degenerated common-emitter BJT voltage amplifier (bypassed bias resistor, coupling caps)
    DC-coupled to a class-A emitter follower that drives an output transformer through a
    coupling cap. Solved per sample at circuit level (Ebers–Moll transistors, nonlinear
    transformer core, nodal DK method with Newton–Raphson) — see classa/NOTES.md.

    Character: H2-dominant soft onset from the transistor's exponential, asymmetric clipping
    (follower cut-off against Q1 saturation/cut-off) bringing in a strong H3, bias shift and
    compression on sustained level as the coupling and emitter caps charge, and mild LF core
    saturation in the output transformer.
*/
class ClassAModel final : public CircuitModel
{
public:
    ClassAModel() = default;

    /** For validation tools: a component variation and a different input calibration. */
    ClassAModel (const myzel::dsp::ClassAComponents& c, double inputVoltsPerUnit);

    /** The voiced circuit (values and reasons: classa/NOTES.md). */
    static myzel::dsp::ClassAComponents standardComponents();

    void prepare (double oversampledRate) override;
    void reset() noexcept override;
    void process (float* samples, int numSamples) noexcept override;
    void setBias (double amount) noexcept override { bias.setTarget (std::clamp (amount, -1.0, 1.0)); }

    const myzel::dsp::ClassACircuit& getCircuit() const noexcept { return circuit; }
    double getMakeupGain() const noexcept { return makeup; }

    /** Newton cap of every solve: rare hot samples need up to 28 iterations, and stopping at the
        shared default of 16 costs up to -5 dB of error (classa/NOTES.md, "Newton cap"). */
    static constexpr int newtonCap = 32;

    /** For validation: another cap (applied from the next prepare()). */
    void setMaxIterations (int cap) noexcept { maxIterations = cap; }

    /** Source EMF in volts for a full-scale (1.0) input sample. */
    static constexpr double defaultInputVolts = 0.035;

    /** Peak swing of the driving line stage; the source soft-limits towards it. */
    static constexpr double sourceRailVolts = 12.0;

private:
    myzel::dsp::ClassAComponents components = standardComponents();
    myzel::dsp::ClassACircuit circuit;
    double inputVolts = defaultInputVolts;
    double makeup = 1.0;
    int maxIterations = newtonCap;
    BiasRamp bias;   // kept across prepare()
};

} // namespace umber::dsp
