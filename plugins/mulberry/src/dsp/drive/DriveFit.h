#pragma once

#include "dsp/Machines.h"

#include <algorithm>
#include <array>
#include <cmath>

/**
    The Drive stage's fitted circuits (drive/NOTES.md): what the stage, its generated tables
    (DriveTables.h) and the fit tool (tools/fit, MulberryFit) share. JUCE-free.
*/
namespace mulberry::dsp::drive
{

/** Umber's circuits the stage is fitted to. Never reorder: the tables are in this order. */
enum class Circuit
{
    desk = 0,
    classA,
    valve
};

inline constexpr int numCircuits = 3;

inline const char* circuitName (Circuit c) noexcept
{
    constexpr const char* names[] { "desk", "classa", "valve" };
    return names[(int) c];
}

/** The circuit each machine records through (PLAN.md, Drive stage). Fuzz and Umber's Reel are not used. */
inline Circuit circuitFor (Machine m) noexcept
{
    switch (m)
    {
        case Machine::bucket:
        case Machine::loop:     return Circuit::classA;
        case Machine::oilCan:
        case Machine::drum:     return Circuit::valve;
        case Machine::clean:
        case Machine::rack:
        case Machine::delta:
        case Machine::reel:     break;
    }
    return Circuit::desk;
}

/** The name users see (the Circuit parameter's choices, the UI). */
inline const char* circuitLabel (Circuit c) noexcept
{
    constexpr const char* labels[] { "Desk", "Class A", "Valve" };
    return labels[(int) c];
}

/** The circuit Drive saturates: `chosen` as ChainSettings::driveCircuit, below 0 (By machine) the machine's. */
inline Circuit circuitInUse (int chosen, Machine m) noexcept
{
    return chosen >= 0 && chosen < numCircuits ? static_cast<Circuit> (chosen) : circuitFor (m);
}

inline constexpr float knobMax = 10.0f;

/** Umber's taper: the knob 0 .. 10 drives the circuit by -6 .. +36 dB. */
inline constexpr float knobToDb (float knob) noexcept { return knob * 4.2f - 6.0f; }

/** Sessions saved before the 0 .. 10 knob stored Drive in dB (-12 .. +24). */
inline float knobFromLegacyDb (float db) noexcept { return std::clamp ((db + 6.0f) / 4.2f, 0.0f, knobMax); }

/** The stage fades in over the knob's first unit: Drive 0 passes the input unchanged. */
inline constexpr float fadeFor (float knob) noexcept { return std::clamp (knob, 0.0f, 1.0f); }

/** Make-up tables: the knob 0 .. 10 in 0.5 steps. */
inline constexpr int tablePoints = 21;
using MakeUpTable = std::array<float, tablePoints>;

inline float makeUpDbAt (const MakeUpTable& table, float knob) noexcept
{
    const auto pos = std::clamp (knob, 0.0f, knobMax) * 2.0f;
    const auto i = std::min ((int) pos, tablePoints - 2);
    const auto f = pos - (float) i;
    return table[(size_t) i] + f * (table[(size_t) i + 1] - table[(size_t) i]);
}

/**
    A fitted model: pre-filter, a static curve, post-filter (the inverse of the pre-filter), and
    for Class A and Valve one slow bias state.

    The curve is c h(v / c), h(t) = t / (1 + |t|^knee)^(1 / knee), around an operating
    point (bias), with its own ceiling each side (ceilPos, ceilNeg), plus symMix times a
    symmetric curve of its own (symCeil, symKnee: odd harmonics without even ones), normalised
    to slope 1 and 0 at rest. Its pre-filter is a first-order low shelf (shelfGain at DC, unity
    above shelfHz): which frequencies saturate first. Desk adds a second low shelf in cascade
    (coreGain, coreHz), so the lows its transformers' cores saturate reach the curve well before
    the low mids. The bias state follows the pre-filtered level over biasThreshold and moves the
    operating point by biasDepth per unit: a hit squashes, then recovers.
*/
struct FitParams
{
    double bias = 0.0;
    double ceilPos = 1.0, ceilNeg = 1.0;
    double knee = 2.0;
    double shelfGain = 1.0, shelfHz = 100.0;
    double biasDepth = 0.0, biasThreshold = 1.0;
    double biasAttackMs = 5.0, biasReleaseMs = 150.0;
    double symMix = 0.0, symCeil = 1.0, symKnee = 2.0;
    double coreGain = 1.0, coreHz = 30.0;

    bool hasCore() const noexcept { return coreGain > 1.0; }
};

/** A circuit's fit and its make-up over the knob (dB). */
struct CircuitTables
{
    FitParams fit;
    MakeUpTable makeUpDb {};
};

/** The unit shaper t / (1 + |t|^p)^(1/p), its slope and its antiderivative's integrand. */
namespace unit
{
    inline double value (double t, double p) noexcept
    {
        return t / std::pow (1.0 + std::pow (std::abs (t), p), 1.0 / p);
    }

    inline double slope (double t, double p) noexcept
    {
        return std::pow (1.0 + std::pow (std::abs (t), p), -1.0 / p - 1.0);
    }
}

/** The curve before normalising: c h(u / c), with c the ceiling on u's side, plus the symmetric part. */
inline double rawShape (const FitParams& f, double u) noexcept
{
    const auto c = u >= 0.0 ? f.ceilPos : f.ceilNeg;
    return c * unit::value (u / c, f.knee) + f.symMix * f.symCeil * unit::value (u / f.symCeil, f.symKnee);
}

inline double rawSlope (const FitParams& f, double u) noexcept
{
    const auto c = u >= 0.0 ? f.ceilPos : f.ceilNeg;
    return unit::slope (u / c, f.knee) + f.symMix * unit::slope (u / f.symCeil, f.symKnee);
}

/** First-order section y = b0 x + b1 x1 - a1 y1, in double. */
struct FirstOrder
{
    double b0 = 1.0, b1 = 0.0, a1 = 0.0;
    double x1 = 0.0, y1 = 0.0;

    double process (double x) noexcept
    {
        const auto y = b0 * x + b1 * x1 - a1 * y1;
        x1 = x;
        y1 = y;
        return y;
    }

    void reset() noexcept { x1 = y1 = 0.0; }
};

/** (s + w0) / (s + w0 / gain), bilinear; the inverse swaps the zero and the pole. */
inline FirstOrder lowShelf (double gain, double hz, double rate, bool inverse) noexcept
{
    const auto c = 2.0 * rate;
    const auto w0 = 2.0 * 3.141592653589793 * hz;
    auto zero = w0, pole = w0 / std::max (gain, 1.0);
    if (inverse)
        std::swap (zero, pole);
    FirstOrder f;
    const auto norm = c + pole;
    f.b0 = (c + zero) / norm;
    f.b1 = (zero - c) / norm;
    f.a1 = (pole - c) / norm;
    return f;
}

inline FirstOrder dcBlock (double hz, double rate) noexcept
{
    FirstOrder f;
    const auto r = std::exp (-2.0 * 3.141592653589793 * hz / rate);
    f.b0 = (1.0 + r) * 0.5;
    f.b1 = -f.b0;
    f.a1 = -r;
    return f;
}

inline constexpr double dcBlockHz = 5.0;

/** The bias state's envelope: the level over the threshold, with its own attack and release. */
struct BiasEnvelope
{
    double attack = 0.0, release = 0.0, threshold = 1.0, env = 0.0;

    void prepare (const FitParams& f, double rate) noexcept
    {
        attack = 1.0 - std::exp (-1.0 / (std::max (f.biasAttackMs, 0.01) * 0.001 * rate));
        release = 1.0 - std::exp (-1.0 / (std::max (f.biasReleaseMs, 0.01) * 0.001 * rate));
        threshold = f.biasThreshold;
        env = 0.0;
    }

    double next (double v) noexcept
    {
        const auto over = std::max (0.0, std::abs (v) - threshold);
        env += (over - env) * (over > env ? attack : release);
        return env;
    }
};

/**
    The fitted model as fitted: one channel at one rate, the curves evaluated directly (no
    oversampling, no table). MulberryFit fits it at 192 kHz; the stage runs the same model at 8x
    with a tabulated, antialiased curve.
*/
class ContinuousModel
{
public:
    void prepare (double rate, const FitParams& params) noexcept
    {
        f = params;
        pre = lowShelf (f.shelfGain, f.shelfHz, rate, false);
        post = lowShelf (f.shelfGain, f.shelfHz, rate, true);
        corePre = lowShelf (f.coreGain, f.coreHz, rate, false);
        corePost = lowShelf (f.coreGain, f.coreHz, rate, true);
        dc = dcBlock (dcBlockHz, rate);
        envelope.prepare (f, rate);
        offset0 = rawShape (f, f.bias);
        slope0 = rawSlope (f, f.bias);
        reset();
    }

    void reset() noexcept
    {
        for (auto* s : { &pre, &post, &corePre, &corePost, &dc })
            s->reset();
        envelope.env = 0.0;
    }

    double process (double x) noexcept
    {
        const auto v = f.hasCore() ? corePre.process (pre.process (x)) : pre.process (x);
        const auto shift = std::abs (f.biasDepth) > 0.0 ? f.biasDepth * envelope.next (v) : 0.0;
        const auto shaped = (rawShape (f, v + f.bias - shift) - offset0) / slope0;
        const auto r = post.process (shaped - v);
        return dc.process (x + (f.hasCore() ? corePost.process (r) : r));
    }

private:
    FitParams f;
    FirstOrder pre, post, corePre, corePost, dc;
    BiasEnvelope envelope;
    double offset0 = 0.0, slope0 = 1.0;
};

} // namespace mulberry::dsp::drive
