#pragma once

#include "dsp/player/Lanes.h"
#include "dsp/player/PlayRegion.h"
#include "dsp/stream/SampleData.h"

#include <array>
#include <cstdint>
#include <vector>

// The interpolation kernels and their tables (NOTES.md, Tiers): the 16-tap Kaiser sinc on the 2×
// source, linear on the 2× source (Draft), and the ratio-scaled Kaiser sinc on plane E (J. O.
// Smith's method). Tables are built on the message thread for one host rate and shared by every
// player; the read functions are for the audio thread.

namespace agate::player
{

namespace design
{
    double besselI0 (double x) noexcept;
    double kaiser (double r, double beta) noexcept;     // r in [−1, 1]
    double sinc (double x) noexcept;
}

/** The 16-tap Kaiser sinc at the 2× rate, cutoff at the 2× source's Nyquist, 1024 phases (NOTES.md, The 2× kernel). */
class TwoXTable
{
public:
    static constexpr int taps = 16;
    static constexpr int phaseBits = 10;
    static constexpr int phases = 1 << phaseBits;
    static constexpr double beta = 13.75;

    void build();

    /** [phase][tap], taps reading the 2× source at m − 7 … m + 8; each phase sums to 1, phase 0 is a unit impulse. */
    std::vector<float> value, delta;

    /** The same split by plane: per phase 8 plane-E taps, then 8 plane-O taps; for an even and an odd 2× start. */
    std::vector<float> valueEven, deltaEven, valueOdd, deltaOdd;
};

/**
    One wing of a Kaiser-windowed sinc of N taps at 1024 points per sample, (value, difference)
    interleaved, 4·1024 + 2 guard zeros after it. Read at a step of 1024/s points for a stretch
    s = min (max (r, 1), 8), its sum scaled by 1/s, so the cutoff follows the ratio.
*/
class ScaledKernel
{
public:
    static constexpr int pointsPerUnit = 1024;
    static constexpr double maxStretch = 8.0;

    struct Setup
    {
        std::int32_t step = 0, limit = 0;
        float gain = 1.0f;
        double stretch = 1.0;
    };

    void build (int numTaps, double kaiserBeta);
    Setup prepare (double ratio) const noexcept;

    /** Frames the kernel reads on either side of the position at this stretch, the lanes' over-read included. */
    int reach (double stretch) const noexcept;

    int taps() const noexcept { return numTaps; }
    int half() const noexcept { return numTaps / 2; }
    double beta() const noexcept { return kaiserBeta; }
    int fractionBits() const noexcept { return bits; }
    const float* pairs() const noexcept { return table.data(); }

    /** The wing in double, u = i / 1024 for i in [0, half · 1024]: the scalar reference the tests compare against. */
    std::vector<double> wing;

private:
    std::vector<float> table;
    int numTaps = 0, bits = 15;
    double kaiserBeta = 0.0;
};

/** Taps and Kaiser β of a tier's scaled kernel at a host rate (NOTES.md, Tiers: kernel per host rate). */
struct ScaledDesign
{
    int taps = 0;
    double beta = 0.0;
};

ScaledDesign scaledDesign (Tier, double hostRate) noexcept;

/** b = min (20 kHz, 0.4535 · hostRate), the top of the audio band (NOTES.md, Conventions). */
double bandEdge (double hostRate) noexcept;

/** rx = max (1, (1 − b/hostRate) / 0.5465): up to here the 2× path is alias-free. */
double switchRatioFor (double hostRate) noexcept;

/** The 2× source's half-band folded about its centre (../stream/HalfBand.h): O[i] = Σ g[k]·(E[i − k] + E[i + 1 + k]). */
inline constexpr int halfBandTaps = 48;

/**
    Plane O at e[0] + ½ from plane E readable over e[−47 … 48]: each output alone, in double, its taps
    in order, as the loader sums it, so a value made here equals the loader's to the bit.
*/
inline float halfBandOdd (const std::array<double, halfBandTaps>& g, const float* e) noexcept
{
    double acc = 0.0;
    for (int k = 0; k < halfBandTaps; ++k)
        acc += g[(size_t) k] * ((double) e[-k] + (double) e[1 + k]);
    return (float) acc;
}

/** The tables of one host rate. Built on the message thread; read-only afterwards. */
class KernelSet
{
public:
    static constexpr int gainPoints = 1024;

    void prepare (double hostRate);

    double hostRate() const noexcept { return rate; }
    double switchRatio() const noexcept { return rx; }

    /** A voice on the scaled path returns to the 2× path below rx · 2^(−1/12) (NOTES.md, Ratio and control). */
    double returnRatio() const noexcept { return rxBack; }

    const TwoXTable& twoX() const noexcept { return twoXTable; }
    const ScaledKernel& scaled (Tier) const noexcept;

    /** sin (π t / 2) at t = i / 1024, i = 0 … 1024, one guard point: the equal-power crossfade. */
    const std::array<float, gainPoints + 2>& equalPower() const noexcept { return equalPowerTable; }

    /** LinearPhaseHalfBand<47> at 135.7 dB, folded: what the seam buffer remakes plane O with (ZonePlayer, Splice). */
    const std::array<double, halfBandTaps>& halfBand() const noexcept { return halfBandTable; }

private:
    double rate = 0.0, rx = 1.0, rxBack = 1.0;
    TwoXTable twoXTable;
    std::array<ScaledKernel, 3> scaledKernels;      // Standard, High, Render
    std::array<float, gainPoints + 2> equalPowerTable {};
    std::array<double, halfBandTaps> halfBandTable {};
};

//==============================================================================
// The reads. `run` holds the kernel's window around p (the caller checks); out[0] and, in stereo,
// out[1] receive the channels. They depend on nothing but their arguments, so a sample's value
// never depends on where a block or a run started.

inline std::uint32_t fractionOf (Pos p) noexcept { return (std::uint32_t) (std::uint64_t) p; }

/** Linear on the 2× source (Draft). */
template <bool stereo>
inline void readLinear2x (const stream::FrameRun& run, Pos p, float* out) noexcept
{
    const auto i = intOf (p);
    const auto frac = fractionOf (p);
    const bool odd = (frac >> 31) != 0;
    const auto f = (float) (std::uint32_t) (frac << 1) * (1.0f / 4294967296.0f);

    for (int c = 0; c < (stereo ? 2 : 1); ++c)
    {
        const auto* e = run.evenAt (c, i);
        const auto* o = run.oddAt (c, i);
        const auto a = odd ? o[0] : e[0];
        const auto b = odd ? e[1] : o[0];
        out[c] = a + f * (b - a);
    }
}

/** The 16-tap sinc on the 2× source: 8 taps from each plane (NOTES.md, The 2× source, Storage). */
template <typename L, bool stereo>
inline void readTwoX (const TwoXTable& table, const stream::FrameRun& run, Pos p, float* out) noexcept
{
    const auto i = intOf (p);
    const auto frac = fractionOf (p);
    const bool odd = (frac >> 31) != 0;
    const auto frac2 = (std::uint32_t) (frac << 1);
    const auto phase = (size_t) (frac2 >> (32 - TwoXTable::phaseBits));
    const auto t = L::splat ((float) (std::uint32_t) (frac2 << TwoXTable::phaseBits) * (1.0f / 4294967296.0f));
    const auto* v = (odd ? table.valueOdd : table.valueEven).data() + phase * TwoXTable::taps;
    const auto* d = (odd ? table.deltaOdd : table.deltaEven).data() + phase * TwoXTable::taps;

    const auto ke0 = L::add (L::load (v), L::mul (t, L::load (d)));
    const auto ke1 = L::add (L::load (v + 4), L::mul (t, L::load (d + 4)));
    const auto ko0 = L::add (L::load (v + 8), L::mul (t, L::load (d + 8)));
    const auto ko1 = L::add (L::load (v + 12), L::mul (t, L::load (d + 12)));

    auto channel = [&] (int c)
    {
        const auto* e = run.evenAt (c, i - 3);
        const auto* o = run.oddAt (c, i - (odd ? 3 : 4));
        const auto acc = L::add (L::mul (L::load (e), ke0), L::mul (L::load (o), ko0));
        return L::add (acc, L::add (L::mul (L::load (e + 4), ke1), L::mul (L::load (o + 4), ko1)));
    };

    if constexpr (stereo)
        L::sum2 (channel (0), channel (1), out);
    else
        out[0] = L::sum (channel (0));
}

/** The ratio-scaled sinc on plane E, both wings four taps at a time (the prototype's ScaledFast). */
template <typename L, bool stereo>
inline void readScaled (const ScaledKernel& kernel, const ScaledKernel::Setup& k, const stream::FrameRun& run, Pos p, float* out) noexcept
{
    const auto i = intOf (p);
    const auto frac = fractionOf (p);
    const auto* tab = kernel.pairs();
    const auto bits = kernel.fractionBits();
    const auto step4 = L::splatI (4 * k.step);
    const auto lanes = L::ramp (k.step);
    const auto* yl = run.evenAt (0, i);
    const auto* yr = run.evenAt (stereo ? 1 : 0, i);
    auto al = L::zero(), ar = L::zero();
    std::array<std::int32_t, 4> idx {};

    auto group = [&] (typename L::I u, typename L::F xl, typename L::F xr)
    {
        const auto t = L::split (u, bits, idx);
        typename L::F v, d;
        L::pairs (tab, idx, v, d);
        const auto w = L::add (v, L::mul (t, d));
        al = L::add (al, L::mul (xl, w));
        if constexpr (stereo)
            ar = L::add (ar, L::mul (xr, w));
    };

    const auto uLeft = (std::int32_t) (((std::uint64_t) frac * (std::uint64_t) k.step) >> 32);
    auto u = L::addI (L::splatI (uLeft), lanes);
    for (std::int32_t n = 0; uLeft + n * k.step < k.limit; n += 4, u = L::addI (u, step4))
        group (u, L::loadReversed (yl - n - 3), stereo ? L::loadReversed (yr - n - 3) : L::zero());

    const auto uRight = k.step - uLeft;
    u = L::addI (L::splatI (uRight), lanes);
    for (std::int32_t n = 0; uRight + n * k.step < k.limit; n += 4, u = L::addI (u, step4))
        group (u, L::load (yl + n + 1), stereo ? L::load (yr + n + 1) : L::zero());

    if constexpr (stereo)
    {
        L::sum2 (al, ar, out);
        out[0] *= k.gain;
        out[1] *= k.gain;
    }
    else
    {
        out[0] = L::sum (al) * k.gain;
    }
}

} // namespace agate::player
