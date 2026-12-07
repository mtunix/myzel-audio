#pragma once

#include "common/dsp/Oversampler2x.h"
#include "dsp/drive/DriveShaper.h"
#include "dsp/drive/DriveTables.h"

#include <array>

namespace mulberry::dsp::drive
{

/**
    Clean's linear-phase half-band (myzel::dsp::LinearPhaseHalfBand, the same coefficients) for
    two channels at once: the symmetric taps folded, independent accumulators, no modulo. The
    shared class keeps its own summation order, which Clean's goldens depend on.
*/
template <int K>
class StereoHalfBand
{
public:
    static constexpr int taps = 2 * K + 2;
    static constexpr int pairs = K + 1;

    explicit StereoHalfBand (double stopDb)
    {
        const myzel::dsp::LinearPhaseHalfBand<K> reference { stopDb };
        for (int j = 0; j < pairs; ++j)
            coefficients[(size_t) j] = reference.coefficient (j);
    }

    void reset() noexcept
    {
        up = {};
        downOdd = {};
        downEven = {};
        upIndex = downIndex = 0;
    }

    /** One stereo sample in, two out (in time order). */
    void upsample (double l, double r, double& l0, double& r0, double& l1, double& r1) noexcept
    {
        upIndex = upIndex == 0 ? taps - 1 : upIndex - 1;
        put (up, upIndex, l, r);
        const auto* h = up.data() + 2 * upIndex;
        double a0, a1;
        fold (h, a0, a1);
        l0 = 2.0 * a0;
        r0 = 2.0 * a1;
        l1 = h[2 * K];
        r1 = h[2 * K + 1];
    }

    /** Two stereo samples in (in time order), one out. */
    void downsample (double evenL, double evenR, double oddL, double oddR, double& l, double& r) noexcept
    {
        downIndex = downIndex == 0 ? taps - 1 : downIndex - 1;
        put (downOdd, downIndex, oddL, oddR);
        put (downEven, downIndex, evenL, evenR);
        double a0, a1;
        fold (downOdd.data() + 2 * downIndex, a0, a1);
        const auto* e = downEven.data() + 2 * downIndex;
        l = a0 + 0.5 * e[2 * K];
        r = a1 + 0.5 * e[2 * K + 1];
    }

private:
    using History = std::array<double, (size_t) (4 * taps)>;    // L, R interleaved, twice over

    static void put (History& h, int index, double l, double r) noexcept
    {
        h[(size_t) (2 * index)] = h[(size_t) (2 * (index + taps))] = l;
        h[(size_t) (2 * index + 1)] = h[(size_t) (2 * (index + taps) + 1)] = r;
    }

    void fold (const double* h, double& left, double& right) const noexcept
    {
        double l0 = 0.0, r0 = 0.0, l1 = 0.0, r1 = 0.0;
        int j = 0;
        for (; j + 1 < pairs; j += 2)
        {
            const auto c0 = coefficients[(size_t) j], c1 = coefficients[(size_t) j + 1];
            l0 += c0 * (h[2 * j] + h[2 * (taps - 1 - j)]);
            r0 += c0 * (h[2 * j + 1] + h[2 * (taps - 1 - j) + 1]);
            l1 += c1 * (h[2 * (j + 1)] + h[2 * (taps - 2 - j)]);
            r1 += c1 * (h[2 * (j + 1) + 1] + h[2 * (taps - 2 - j) + 1]);
        }
        for (; j < pairs; ++j)
        {
            const auto c = coefficients[(size_t) j];
            l0 += c * (h[2 * j] + h[2 * (taps - 1 - j)]);
            r0 += c * (h[2 * j + 1] + h[2 * (taps - 1 - j) + 1]);
        }
        left = l0 + l1;
        right = r0 + r1;
    }

    std::array<double, (size_t) pairs> coefficients {};
    History up {}, downOdd {}, downEven {};
    int upIndex = 0, downIndex = 0;
};

/**
    One fitted circuit on both channels, for driven input u (the knob's gain applied):

        DC block (u + post (curve (pre (u)) - pre (u)))

    The residual runs at 8x through Clean's linear-phase half-bands, the filters with it, with
    the curve's first-order antiderivative antialiasing centred on each 8x sample (one 8x
    sample of lookahead), so it lines up with u exactly latencySamples later. The caller passes
    u that much delayed. drive/NOTES.md.
*/
class CircuitStage
{
public:
    static constexpr int latencySamples = 39;   // 28.5 + 8.25 + 2.125 + 0.125 (the lookahead)

    void prepare (double hostRate, const CircuitShapers& shapers) noexcept;
    void reset() noexcept;

    void process (double uL, double uR, double delayedL, double delayedR, double& outL, double& outR) noexcept;

    void flushTinyStates() noexcept;

private:
    /** The curve's antialiased residual: its last input and its antiderivative there. */
    struct Antialiased
    {
        double vPrev = 0.0, uPrev = 0.0, antiderivativePrev = 0.0;

        void reset (const Shaper& s, double operatingPoint) noexcept;
        double residual (const Shaper& s, double v, double u) noexcept;
    };

    struct Channel
    {
        FirstOrder pre, post, corePre, corePost, dc;
        BiasEnvelope envelope;
        Antialiased main;
    };

    double residual (Channel& c, double x) const noexcept;
    void eightTimes (double qL, double qR, double& rL, double& rR) noexcept;

    const CircuitShapers* shapers = nullptr;
    bool dynamic = false, hasCore = false;
    std::array<Channel, 2> channels;
    StereoHalfBand<14> outer { 90.0 };
    StereoHalfBand<8> mid { 95.0 };
    StereoHalfBand<4> inner { 90.0 };
};

/**
    The Drive stage in front of the loop (PLAN.md, Drive stage): Drive 0 .. 10 into a fitted
    circuit, with a fixed make-up per circuit over the knob so the echo keeps its loudness.

        y = x + w (makeUp (knob) * circuit (gain (knob) * x) - x),   w = min (knob, 1)

    Everything comes out latencySamples late, Drive 0 included (then y is x, delayed); the
    chain reads its output heads that much earlier. The knob glides through two one-poles, the
    gain, make-up and fade following it, so a jump from 0 to 10 does not click. A change of
    circuit crossfades the two circuits over 20 ms. At Drive 0 the circuits rest.
*/
class DriveStage
{
public:
    static constexpr int latencySamples = CircuitStage::latencySamples;

    explicit DriveStage (const std::array<CircuitTables, numCircuits>& fits = drive::tables);

    void prepare (double sampleRate);
    void reset() noexcept;

    /** Snaps the knob and the circuit: the next block starts there, without a glide. */
    void snapTo (float knob, Circuit circuit) noexcept;

    void process (float* left, float* right, int numSamples, float knob, Circuit circuit) noexcept;

    float makeUpDb (Circuit c, float knob) const noexcept { return makeUpDbAt (circuits[(size_t) c].makeUpDb, knob); }

private:
    struct Gains
    {
        double drive = 1.0, fade = 0.0;
        std::array<double, 2> makeUp { 1.0, 1.0 };
    };

    Gains gainsAt (double knob) const noexcept;
    void startCrossfade (Circuit circuit) noexcept;

    std::array<CircuitTables, numCircuits> circuits;
    std::array<CircuitShapers, numCircuits> shapers;
    std::array<CircuitStage, 2> stages;
    std::array<Circuit, 2> stageCircuit { Circuit::desk, Circuit::desk };
    int current = 0;
    float crossfade = 1.0f, crossfadeStep = 0.0f;   // 1: no crossfade running

    double fs = 48000.0;
    double knobA = 0.0, knobB = 0.0, glideCoefficient = 1.0;
    Gains gains;
    bool resting = true;

    static constexpr int ringSize = 64;
    static_assert (ringSize > latencySamples);
    std::array<std::array<double, ringSize>, 2> dry {}, driven {};
    int ringPos = 0;
};

} // namespace mulberry::dsp::drive
