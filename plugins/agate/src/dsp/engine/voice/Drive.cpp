#include "dsp/engine/voice/Drive.h"

#include <cmath>
#include <numbers>

namespace agate::voice
{

double driveCurve (double x, double d) noexcept
{
    return std::tanh (d * x) / std::tanh (d);
}

double logCosh (double v) noexcept
{
    const auto a = std::abs (v);

    // log1p (2·sinh² (a/2)) keeps its relative precision as a → 0; the second form cannot overflow.
    if (a < 1.0)
    {
        const auto s = std::sinh (0.5 * a);
        return std::log1p (2.0 * s * s);
    }

    return a + std::log1p (std::exp (-2.0 * a)) - std::numbers::ln2;
}

void AntiderivativeTanh::setDrive (double d) noexcept
{
    previousD = d;
    tanhD = std::tanh (d);
    normalise = 1.0 / (d * tanhD);
    previousG = logCosh (d * previous) * normalise;
}

double AntiderivativeTanh::process (double x, double d) noexcept
{
    if (! juce::exactlyEqual (d, previousD))
        setDrive (d);

    const auto g = logCosh (d * x) * normalise;
    const auto dx = x - previous;
    const auto y = std::abs (dx) < 1.0e-5 ? std::tanh (d * 0.5 * (x + previous)) / tanhD
                                          : (g - previousG) / dx;
    previous = x;
    previousG = g;
    return y;
}

void Drive::reset() noexcept
{
    for (auto& o : oversamplers)
        o.reset();

    for (auto& s : shapers)
        s.reset();
}

void Drive::process (double* x, int n, int channel, const double* d) noexcept
{
    auto& os = oversamplers[(size_t) channel];
    auto& shaper = shapers[(size_t) channel];

    for (int i = 0; i < n; ++i)
    {
        double a, b;
        os.upsample (x[i], a, b);
        a = shaper.process (a, d[i]);
        b = shaper.process (b, d[i]);
        x[i] = os.downsample (a, b);
    }
}

void Drive::warm (const float* x, int n, int channel, double d) noexcept
{
    auto& os = oversamplers[(size_t) channel];
    auto& shaper = shapers[(size_t) channel];

    for (int i = 0; i < n; ++i)
    {
        double a, b;
        os.upsample ((double) x[i], a, b);
        a = shaper.process (a, d);
        b = shaper.process (b, d);
        os.downsample (a, b);
    }
}

double Drive::latencySamples() const noexcept
{
    // The ADAA's half sample at 2× is a quarter of a host sample.
    return oversamplers[0].latencySamples() + 0.25;
}

} // namespace agate::voice
