#pragma once

#include "common/dsp/ClassACircuit.h"
#include "common/dsp/LineAmp.h"
#include "common/dsp/TransformerStage.h"
#include "common/dsp/TriodeStage.h"
#include "dsp/drive/DriveFit.h"

#include <cmath>
#include <memory>

/**
    The circuits the Drive stage is fitted to: Umber's Desk, Class A and Valve, built from the
    shared common/dsp stages with Umber's component values copied in, at Bias 0 (Mulberry does
    not depend on Umber; the fits are a snapshot, so a later Umber retune does not move them).
    Each is unity small-signal gain at 1 kHz and non-inverting, as Umber's models.
*/
namespace mulberry::fit
{

class ReferenceCircuit
{
public:
    virtual ~ReferenceCircuit() = default;
    virtual void prepare (double rate) = 0;
    virtual void reset() = 0;
    virtual double process (double x) = 0;
};

/**
    plugins/umber/src/dsp/models/desk/DeskModel.cpp (DeskCircuit::standard): 10k:10k bridging
    input transformer, +18 dB line amplifier, 600:600 output transformer; 2.5 V peak per unit.
*/
class DeskReference final : public ReferenceCircuit
{
public:
    DeskReference()
    {
        myzel::dsp::TransformerParams in {};
        in.core                  = { 5.5e5, 3.0, 1.0, 0.5, 3.0e-7 };
        in.R1                    = 600.0 + 350.0;
        in.Cc                    = 0.0;
        in.Lleak                 = 30.0e-3;
        in.R2                    = 350.0;
        in.Cw                    = 150.0e-12;
        in.RL                    = 10.0e3;
        in.saturationFlux        = 0.06;
        in.smallSignalInductance = 46.0;

        myzel::dsp::TransformerParams out {};
        out.core                  = { 1.1e6, 20.0, 5.0, 0.7, 2.0e-6 };
        out.R1                    = 47.0 + 40.0;
        out.Cc                    = 2200.0e-6;
        out.Lleak                 = 10.0e-3;
        out.R2                    = 40.0;
        out.Cw                    = 250.0e-12;
        out.RL                    = 10.0e3;
        out.saturationFlux        = 0.04;
        out.smallSignalInductance = 2.5;

        amp = { 8.0, 3.0, 15.0, 0.92, 5.0e6 };
        inputStage.setParams (in);
        outputStage.setParams (out);
        lineAmp.setParams (amp);
        makeup = 1.0 / std::abs (voltsPerUnit * in.smallSignalResponse (1000.0) * amp.gain * out.smallSignalResponse (1000.0));
    }

    void prepare (double rate) override
    {
        inputStage.prepare (rate);
        outputStage.prepare (rate);
        lineAmp.prepare (rate);
        reset();
    }

    void reset() override
    {
        inputStage.reset();
        outputStage.reset();
        lineAmp.reset();
        lineAmp.setInputOffset (0.0);
    }

    double process (double x) override
    {
        return makeup * outputStage.process (lineAmp.process (inputStage.process (voltsPerUnit * x)));
    }

private:
    static constexpr double voltsPerUnit = 2.5;
    myzel::dsp::LineAmpParams amp {};
    myzel::dsp::TransformerStage inputStage, outputStage;
    myzel::dsp::LineAmp lineAmp;
    double makeup = 1.0;
};

/**
    plugins/umber/src/dsp/models/classa/ClassAModel.cpp (standardComponents): a degenerated
    common-emitter stage DC-coupled to a class-A emitter follower into an output transformer;
    35 mV per unit, the driving stage soft-limited at 12 V.
*/
class ClassAReference final : public ReferenceCircuit
{
public:
    ClassAReference()
    {
        c.vcc      = 24.0;
        c.rs       = 600.0;
        c.cin      = 4.7e-6;
        c.r1       = 47.0e3;
        c.r2       = 6.8e3;
        c.rbb      = 120.0;
        c.re1      = 22.0;
        c.re2      = 1.0e3;
        c.ce       = 1000.0e-6;
        c.rc       = 5.6e3;
        c.ccb      = 33.0e-12;
        c.re3      = 1.5e3;
        c.cout     = 100.0e-6;
        c.rw       = 40.0;
        c.lm       = 4.0;
        c.rl       = 600.0;
        c.phiSat   = 0.016;
        c.coreKnee = 0.3;
        c.is1      = 1.0e-14;
        c.betaF1   = 250.0;
        c.betaR1   = 4.0;
        c.is2      = 4.0e-14;
        c.betaF2   = 120.0;
        c.vt       = 0.025852;
        c.biasTrimAmps = 600.0e-6;
    }

    void prepare (double rate) override
    {
        circuit.prepare (rate, c);
        const auto h = circuit.outputResponse (1000.0) * inputVolts;
        makeup = (h.real() < 0.0 ? -1.0 : 1.0) / std::abs (h);
        reset();
    }

    void reset() override
    {
        circuit.setBias (0.0);
        circuit.reset();
    }

    double process (double x) override
    {
        constexpr double invRail2 = 1.0 / (railVolts * railVolts);
        const auto v = inputVolts * x;
        circuit.process (v / std::sqrt (1.0 + v * v * invRail2));
        return makeup * circuit.lastOutput();
    }

private:
    static constexpr double inputVolts = 0.035, railVolts = 12.0;
    myzel::dsp::ClassAComponents c {};
    myzel::dsp::ClassACircuit circuit;
    double makeup = 1.0;
};

/**
    plugins/umber/src/dsp/models/valve/ValveModel.cpp (standardComponents): one 12AX7
    common-cathode stage; 0.6 V per unit, the source soft-limited from 10 V towards 20 V.
*/
class ValveReference final : public ReferenceCircuit
{
public:
    ValveReference()
    {
        c.supplyVolts     = 262.0;
        c.supplyResistor  = 10.0e3;
        c.supplyCap       = 22.0e-6;
        c.inputCap        = 100.0e-9;
        c.gridLeak        = 220.0e3;
        c.gridStopper     = 47.0e3;
        c.plateLoad       = 100.0e3;
        c.gridPlateCap    = 1.7e-12;
        c.plateCap        = 10.0e-12;
        c.cathodeResistor = 1.5e3;
        c.cathodeCap      = 47.0e-6;
        c.outputCap       = 47.0e-9;
        c.load            = 1.0e6;
    }

    void prepare (double rate) override
    {
        stage.setBiasRange (1.3);
        stage.prepare (c, rate);
        const auto h = stage.smallSignalGain (1000.0);
        makeup = (h.real() < 0.0 ? -1.0 : 1.0) / (std::abs (h) * inputVolts);
        reset();
    }

    void reset() override
    {
        stage.setBiasVolts (0.0);
        stage.reset();
    }

    double process (double x) override
    {
        return makeup * stage.process (myzel::dsp::tubes::softLimit (inputVolts * x, 10.0, 20.0));
    }

private:
    static constexpr double inputVolts = 0.6;
    myzel::dsp::tubes::TriodeStageComponents c {};
    myzel::dsp::tubes::TriodeStage stage;
    double makeup = 1.0;
};

inline std::unique_ptr<ReferenceCircuit> makeReference (dsp::drive::Circuit c)
{
    switch (c)
    {
        case dsp::drive::Circuit::desk:   return std::make_unique<DeskReference>();
        case dsp::drive::Circuit::classA: return std::make_unique<ClassAReference>();
        case dsp::drive::Circuit::valve:  break;
    }
    return std::make_unique<ValveReference>();
}

} // namespace mulberry::fit
