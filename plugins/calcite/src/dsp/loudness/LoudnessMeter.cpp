#include "dsp/loudness/LoudnessMeter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace calcite::loudness
{

// BS.1770's 48 kHz coefficients come from these analogue prototypes; the parameters are the ones
// libebur128 fits to them (dsp/NOTES.md, Loudness), checked against the 48 kHz values in the tests.
Biquad kShelf (double sampleRate)
{
    constexpr double f0 = 1681.974450955533, gainDb = 3.999843853973347, q = 0.7071752369554196;
    const auto k = std::tan (std::numbers::pi * f0 / sampleRate);
    const auto vh = std::pow (10.0, gainDb / 20.0);
    const auto vb = std::pow (vh, 0.4996667741545416);
    const auto a0 = 1.0 + k / q + k * k;

    return { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
             2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
}

Biquad kHighPass (double sampleRate)
{
    constexpr double f0 = 38.13547087602444, q = 0.5003270373238773;
    const auto k = std::tan (std::numbers::pi * f0 / sampleRate);
    const auto a0 = 1.0 + k / q + k * k;

    return { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
}

double toLufs (double meanSquare) noexcept
{
    return -0.691 + 10.0 * std::log10 (meanSquare + 1.0e-300);
}

void LoudnessMeter::prepare (double sampleRate, double windowSeconds)
{
    shelf = kShelf (sampleRate);
    highPass = kHighPass (sampleRate);
    hopLength = std::max (1, static_cast<int> (std::lround (sampleRate * 0.1)));
    window.assign (static_cast<size_t> (std::max (1L, std::lround (windowSeconds * 10.0))), 0.0);
    reset();
}

void LoudnessMeter::reset()
{
    states = {};
    hopFill = 0;
    hopSum = 0;
    hops = {};
    hopsSeen = 0;
    windowNext = 0;
    windowCount = 0;
    reading.reset();
}

double LoudnessMeter::run (const Biquad& f, State& s, double x) noexcept
{
    const auto y = f.b0 * x + f.b1 * s.x1 + f.b2 * s.x2 - f.a1 * s.y1 - f.a2 * s.y2;
    s.x2 = s.x1;
    s.x1 = x;
    s.y2 = s.y1;
    s.y1 = y;
    return y;
}

bool LoudnessMeter::process (const float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, 2);
    auto completed = false;

    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& s = states[(size_t) ch];
            // A NaN or infinity would stay in the filters for good: it counts as silence.
            const auto x = std::isfinite (channels[ch][i]) ? (double) channels[ch][i] : 0.0;
            const auto y = run (highPass, s[1], run (shelf, s[0], x));
            hopSum += y * y;
        }

        if (++hopFill == hopLength)
        {
            completeHop();
            completed = true;
        }
    }

    // A denormal tail in the filters after the signal stops costs time on some CPUs.
    for (auto& channel : states)
        for (auto& s : channel)
            if (std::abs (s.y1) < 1.0e-30 && std::abs (s.y2) < 1.0e-30)
                s = {};

    return completed;
}

void LoudnessMeter::completeHop() noexcept
{
    for (size_t i = 0; i + 1 < hops.size(); ++i)
        hops[i] = hops[i + 1];
    hops.back() = hopSum;
    hopSum = 0;
    hopFill = 0;

    if (++hopsSeen < (int) hops.size())
        return;

    const auto meanSquare = (hops[0] + hops[1] + hops[2] + hops[3]) / (4.0 * hopLength);
    if (toLufs (meanSquare) <= absoluteGate)
        return;

    window[(size_t) windowNext] = meanSquare;
    windowNext = (windowNext + 1) % (int) window.size();
    windowCount = std::min (windowCount + 1, (int) window.size());
    recompute();
}

void LoudnessMeter::recompute() noexcept
{
    auto sum = 0.0;
    for (int i = 0; i < windowCount; ++i)
        sum += window[(size_t) i];
    const auto threshold = toLufs (sum / windowCount) + relativeGate;

    auto gated = 0.0;
    auto count = 0;
    for (int i = 0; i < windowCount; ++i)
        if (toLufs (window[(size_t) i]) > threshold)
        {
            gated += window[(size_t) i];
            ++count;
        }

    if (count > 0)
        reading = toLufs (gated / count);
}

} // namespace calcite::loudness
