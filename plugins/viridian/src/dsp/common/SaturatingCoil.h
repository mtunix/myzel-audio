#pragma once

#include "common/dsp/MagneticCore.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace viridian::dsp
{

/** An EQ coil: its inductance at low level, winding resistance, the flux linkage it saturates at and its core. */
struct CoilParams
{
    double inductance = 1.0, resistance = 0.0, saturationFlux = 0.1;
    myzel::dsp::JaMaterial core { 4.0e5, 1000.0, 300.0, 0.95, 0.0 };
};

/**
    The Jiles-Atherton core of an inductor against a resistive port, trapezoidal in flux and solved
    as TransformerStage solves its root (one predictor, one corrector, the field from the exact
    flux balance). What the linear networks leave out is excessFlux(): the flux linkage beyond
    L i; it vanishes with the square of the level, so a network plus its coils' excess is the
    network itself at low level, whatever the coil's own discretisation bends (inductor NOTES.md,
    "Coils").
*/
class SaturatingCoil
{
public:
    void prepare (double sampleRate, const CoilParams& p) noexcept
    {
        core.setMaterial (p.core);
        ms = p.core.Ms;
        halfT = 0.5 / sampleRate;
        chi0 = p.core.initialSusceptibility();
        flux = p.saturationFlux / ms;
        turns = flux * (1.0 + chi0) / p.inductance;
        reset();
    }

    void reset() noexcept { field = magnetisation = lastVoltage = 0.0; }

    /** One sample of the port v = e - r i; returns the current. */
    double process (double e, double r) noexcept
    {
        const auto rk = halfT * r * turns;
        const auto drive = halfT * (e + lastVoltage);
        const auto p = flux * (field + magnetisation) + drive;
        const auto step = drive - rk * field;
        const auto delta = step >= 0.0 ? 1.0 : -1.0;

        const auto start = core.susceptibility (field, magnetisation, delta);
        const auto q = step / (flux * (start.den + start.num) + rk * start.den);
        const auto mid = core.susceptibility (field + 0.5 * q * start.den, magnetisation + 0.5 * q * start.num, delta);
        const auto dM = step * mid.num / (flux * (mid.den + mid.num) + rk * mid.den);

        magnetisation = std::clamp (magnetisation + dM, -ms, ms);
        field = (p - flux * magnetisation) / (flux + rk);
        const auto current = turns * field;
        lastVoltage = e - r * current;
        return current;
    }

    /** The flux linkage beyond that of the ideal coil at this current, in V s. */
    double excessFlux() const noexcept { return flux * (magnetisation - chi0 * field); }

    void flushDenormals() noexcept
    {
        for (auto* s : { &field, &magnetisation, &lastVoltage })
            if (std::abs (*s) < 1.0e-30)
                *s = 0.0;
    }

private:
    myzel::dsp::JaCore core;
    double ms = 1.0, halfT = 0.0, chi0 = 1.0, flux = 1.0, turns = 1.0;
    double field = 0.0, magnetisation = 0.0, lastVoltage = 0.0;
};

/**
    A series R-L-C leg whose current an inverting amplifier adds to its output through `transfer`:
    H = 1 + transfer k / Z, Z = R + s L + 1 / (s C), k the share of the input the leg sees (a
    presence band). process() returns what to add to the section's input so that the linear
    section behind it plays the leg with its real core.
*/
class SeriesCoilLeg
{
public:
    void prepare (double sampleRate, const CoilParams& coilParams, double capacitance, double transferOhms) noexcept
    {
        coil.prepare (sampleRate, coilParams);
        capStep = 0.5 / (sampleRate * capacitance);
        transfer = transferOhms;
        inductance = coilParams.inductance;
        impedance = std::sqrt (coilParams.inductance / capacitance);
        g = std::tan (0.5 / (sampleRate * std::sqrt (coilParams.inductance * capacitance)));
        reset();
    }

    void reset() noexcept
    {
        coil.reset();
        capVoltage = lastCurrent = s1 = s2 = 0.0;
    }

    /** The leg's resistance and the input's share (the gain pot), from the next process() on. */
    void setPot (double ohms, double share) noexcept
    {
        resistance = ohms;
        k = share;
        damping = (ohms + transfer * share) / impedance;
        norm = 1.0 / (1.0 + g * (g + damping));
    }

    double process (double volts) noexcept
    {
        const auto held = capVoltage + capStep * lastCurrent;
        const auto i = coil.process (k * volts - held, resistance + capStep);
        capVoltage = held + capStep * i;
        lastCurrent = i;

        // -transfer s flux / (Z + transfer k): a second-order high-pass of the excess flux.
        const auto x = coil.excessFlux();
        const auto high = (x - (damping + g) * s1 - s2) * norm;
        const auto band = g * high + s1;
        s1 = g * high + band;
        const auto low = g * band + s2;
        s2 = g * band + low;
        return -transfer / inductance * high;
    }

    void flushDenormals() noexcept
    {
        coil.flushDenormals();
        for (auto* s : { &capVoltage, &lastCurrent, &s1, &s2 })
            if (std::abs (*s) < 1.0e-30)
                *s = 0.0;
    }

private:
    SaturatingCoil coil;
    double capStep = 0.0, transfer = 1.0, inductance = 1.0, impedance = 1.0, g = 0.1;
    double resistance = 1.0, k = 0.0, damping = 1.0, norm = 1.0;
    double capVoltage = 0.0, lastCurrent = 0.0, s1 = 0.0, s2 = 0.0;
};

/**
    The shunt coil of a C-L-C high-pass between a source and a load resistance, as SeriesCoilLeg:
    process() returns what to add to the filter's input.
*/
class ShuntCoil
{
public:
    void prepare (double sampleRate, const CoilParams& coilParams, double seriesCapacitance, double sourceOhms, double loadOhms) noexcept
    {
        coil.prepare (sampleRate, coilParams);
        capStep = 0.5 / (sampleRate * seriesCapacitance);
        g1 = 1.0 / (sourceOhms + capStep);
        g2 = 1.0 / (loadOhms + capStep);
        port = 1.0 / (g1 + g2);
        winding = coilParams.resistance;

        // flux (1 / C + s Rs) / (r + s L), bilinear.
        const auto w = 2.0 * sampleRate;
        const auto a0 = winding + w * coilParams.inductance;
        b0 = (1.0 / seriesCapacitance + w * sourceOhms) / a0;
        b1 = (1.0 / seriesCapacitance - w * sourceOhms) / a0;
        a1 = (winding - w * coilParams.inductance) / a0;
        reset();
    }

    void reset() noexcept
    {
        coil.reset();
        v1 = v2 = i1 = i2 = z = 0.0;
    }

    double process (double volts) noexcept
    {
        const auto h1 = v1 + capStep * i1, h2 = v2 + capStep * i2;
        const auto open = (g1 * (volts - h1) + g2 * h2) * port;
        const auto i = coil.process (open, port + winding);
        const auto node = open - port * i;
        i1 = g1 * (volts - h1 - node);
        i2 = g2 * (node - h2);
        v1 = h1 + capStep * i1;
        v2 = h2 + capStep * i2;

        const auto x = coil.excessFlux();
        const auto y = b0 * x + z;
        z = b1 * x - a1 * y;
        return y;
    }

    void flushDenormals() noexcept
    {
        coil.flushDenormals();
        for (auto* s : { &v1, &v2, &i1, &i2, &z })
            if (std::abs (*s) < 1.0e-30)
                *s = 0.0;
    }

private:
    SaturatingCoil coil;
    double capStep = 0.0, g1 = 1.0, g2 = 1.0, port = 0.5, winding = 0.0, b0 = 0.0, b1 = 0.0, a1 = 0.0;
    double v1 = 0.0, v2 = 0.0, i1 = 0.0, i2 = 0.0, z = 0.0;
};

} // namespace viridian::dsp
