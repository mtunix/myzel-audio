#include "dsp/player/Kernels.h"

#include "common/dsp/FloatCompare.h"
#include "common/dsp/Oversampler2x.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace agate::player
{

namespace design
{
    double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 200; ++k)
        {
            term *= (x * 0.5 / k) * (x * 0.5 / k);
            sum += term;
            if (term < 1.0e-20 * sum)
                break;
        }
        return sum;
    }

    double kaiser (double r, double beta) noexcept
    {
        return std::abs (r) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - r * r)) / besselI0 (beta);
    }

    double sinc (double x) noexcept
    {
        // Exact zeros at the integers, so phase 0 of every table is a unit impulse.
        if (myzel::dsp::isExactly (x, std::round (x)))
            return myzel::dsp::isExactly (x, 0.0) ? 1.0 : 0.0;
        return std::sin (std::numbers::pi * x) / (std::numbers::pi * x);
    }
}

//==============================================================================
void TwoXTable::build()
{
    constexpr int half = taps / 2;
    const size_t rows = (size_t) phases + 1;
    std::vector<double> h (rows * taps);

    for (size_t p = 0; p < rows; ++p)
    {
        const double f = (double) p / phases;
        double sum = 0.0;
        for (int j = 0; j < taps; ++j)
        {
            const double x = (double) (j - (half - 1)) - f;
            const double v = design::sinc (x) * design::kaiser (x / half, beta);
            h[p * taps + (size_t) j] = v;
            sum += v;
        }
        for (int j = 0; j < taps; ++j)
            h[p * taps + (size_t) j] /= sum;
    }

    value.assign (h.size(), 0.0f);
    delta.assign (h.size(), 0.0f);
    for (size_t i = 0; i < h.size(); ++i)
        value[i] = (float) h[i];
    for (size_t p = 0; p + 1 < rows; ++p)
        for (size_t j = 0; j < taps; ++j)
            delta[p * taps + j] = value[(p + 1) * taps + j] - value[p * taps + j];

    // An even 2× start reads plane E at taps 2j + 1 and plane O at 2j; an odd one the other way round.
    for (auto* v : { &valueEven, &deltaEven, &valueOdd, &deltaOdd })
        v->assign (rows * taps, 0.0f);

    for (size_t p = 0; p < rows; ++p)
        for (size_t j = 0; j < 8; ++j)
        {
            const auto row = p * taps;
            valueEven[row + j] = value[row + 2 * j + 1];
            valueEven[row + 8 + j] = value[row + 2 * j];
            deltaEven[row + j] = delta[row + 2 * j + 1];
            deltaEven[row + 8 + j] = delta[row + 2 * j];
            valueOdd[row + j] = value[row + 2 * j];
            valueOdd[row + 8 + j] = value[row + 2 * j + 1];
            deltaOdd[row + j] = delta[row + 2 * j];
            deltaOdd[row + 8 + j] = delta[row + 2 * j + 1];
        }
}

//==============================================================================
void ScaledKernel::build (int taps, double kaiserBetaToUse)
{
    numTaps = taps;
    kaiserBeta = kaiserBetaToUse;
    const int n = half() * pointsPerUnit;

    wing.assign ((size_t) n + 1, 0.0);
    for (int i = 0; i <= n; ++i)
    {
        const double u = (double) i / pointsPerUnit;
        wing[(size_t) i] = design::sinc (u) * design::kaiser (u / half(), kaiserBeta);
    }

    // The guard zeros let the last group of four run past the wing's end without a test.
    const size_t points = (size_t) n + 4 * (size_t) pointsPerUnit + 2;
    std::vector<float> value (points, 0.0f);
    for (int i = 0; i <= n; ++i)
        value[(size_t) i] = (float) wing[(size_t) i];

    table.assign (2 * points, 0.0f);
    for (size_t i = 0; i < points; ++i)
    {
        table[2 * i] = value[i];
        table[2 * i + 1] = i + 1 < points ? value[i + 1] - value[i] : 0.0f;
    }

    // As many fractional bits as keep the wing's far end, plus the guard, inside an int32.
    bits = 30 - (int) std::ceil (std::log2 ((double) (half() + 4) * pointsPerUnit));
}

ScaledKernel::Setup ScaledKernel::prepare (double ratio) const noexcept
{
    const double s = std::clamp (ratio, 1.0, maxStretch);
    Setup k;
    k.step = (std::int32_t) std::llround ((double) pointsPerUnit / s * (double) (1 << bits));
    k.limit = (std::int32_t) ((half() * pointsPerUnit) << bits);
    k.gain = (float) (1.0 / s);
    k.stretch = s;
    return k;
}

int ScaledKernel::reach (double stretch) const noexcept
{
    return (int) std::ceil (half() * std::clamp (stretch, 1.0, maxStretch)) + 8;
}

//==============================================================================
double bandEdge (double hostRate) noexcept
{
    return std::min (20000.0, 0.4535 * hostRate);
}

double switchRatioFor (double hostRate) noexcept
{
    constexpr double halfBandStop = 0.5465;
    return std::max (1.0, (1.0 - bandEdge (hostRate) / hostRate) / halfBandStop);
}

ScaledDesign scaledDesign (Tier tier, double hostRate) noexcept
{
    const int column = tier == Tier::high ? 1 : tier == Tier::render ? 2 : 0;

    if (hostRate < 46000.0)
        return std::array<ScaledDesign, 3> { { { 32, 4.5 }, { 96, 14.0 }, { 96, 14.0 } } }[(size_t) column];
    if (hostRate < 80000.0)
        return std::array<ScaledDesign, 3> { { { 16, 4.0 }, { 48, 12.5 }, { 64, 16.75 } } }[(size_t) column];
    return std::array<ScaledDesign, 3> { { { 8, 7.25 }, { 16, 14.5 }, { 24, 22.0 } } }[(size_t) column];
}

void KernelSet::prepare (double hostRate)
{
    rate = hostRate;
    rx = switchRatioFor (hostRate);
    rxBack = rx * std::pow (2.0, -1.0 / 12.0);
    twoXTable.build();

    const Tier tiers[] = { Tier::standard, Tier::high, Tier::render };
    for (size_t i = 0; i < 3; ++i)
    {
        const auto d = scaledDesign (tiers[i], hostRate);
        scaledKernels[i].build (d.taps, d.beta);
    }

    for (int i = 0; i <= gainPoints; ++i)
        equalPowerTable[(size_t) i] = (float) std::sin (0.5 * std::numbers::pi * i / gainPoints);
    equalPowerTable[gainPoints + 1] = equalPowerTable[gainPoints];

    // The stream area's taps (HalfBand.cpp): upsample()'s 2·c[47 − k].
    const myzel::dsp::LinearPhaseHalfBand<47> filter (135.7);
    for (int k = 0; k < halfBandTaps; ++k)
        halfBandTable[(size_t) k] = 2.0 * filter.coefficient (47 - k);
}

const ScaledKernel& KernelSet::scaled (Tier tier) const noexcept
{
    return scaledKernels[tier == Tier::high ? 1 : tier == Tier::render ? 2 : 0];
}

} // namespace agate::player
