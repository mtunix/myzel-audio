#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <numbers>

// The per-sample smoothers and fades of ../NOTES.md, Gains and pan and Click-free events. Each
// snaps to its target once within 10⁻⁹ of it, so a settled smoother holds its target to the bit
// and the voice can skip the multiply (Gate 1).

namespace agate::voice
{

inline constexpr double snapDistance = 1.0e-9;

/** The one-pole coefficient for a time constant τ in seconds. */
inline double onePoleCoefficient (double seconds, double sampleRate) noexcept
{
    return 1.0 - std::exp (-1.0 / (seconds * sampleRate));
}

/** Two one-poles in series, critically damped (ENV 1's, τ 0.5 ms each; the gains', 1 ms); the first target after reset() is taken at once. */
class TwoPole
{
public:
    void setCoefficient (double a) noexcept { coefficient = a; }

    void reset (double v) noexcept
    {
        first = second = target = v;
        primed = false;
    }

    /** Settles at v at once; later targets glide. */
    void jump (double v) noexcept
    {
        first = second = target = v;
        primed = true;
    }

    void setTarget (double t) noexcept
    {
        target = t;

        if (! primed)
        {
            first = second = t;
            primed = true;
        }
    }

    double next() noexcept
    {
        if (std::abs (target - first) < snapDistance)
            first = target;
        else
            first += (target - first) * coefficient;

        if (std::abs (first - second) < snapDistance)
            second = first;
        else
            second += (first - second) * coefficient;

        return second;
    }

    double get() const noexcept { return second; }
    bool settled() const noexcept { return juce::exactlyEqual (second, target) && juce::exactlyEqual (first, target); }
    bool isPrimed() const noexcept { return primed; }

private:
    double coefficient = 1.0, first = 1.0, second = 1.0, target = 1.0;
    bool primed = false;
};

/** 0 → 1 over length samples as a raised cosine; the first sample is already above 0, the last is exactly 1. */
inline double raisedCosineIn (int position, int length) noexcept
{
    if (position + 1 >= length)
        return 1.0;

    return 0.5 - 0.5 * std::cos (std::numbers::pi * (double) (position + 1) / (double) length);
}

/** A raised-cosine fade (start ramp, kill fade, crossfades), counted in samples. */
class Fade
{
public:
    void start (int samples) noexcept
    {
        length = std::max (samples, 1);
        position = 0;
    }

    void clear() noexcept { length = position = 0; }

    /** For a fade that turns round: 1 − next() continues from the weight it had reached. */
    void reverse() noexcept { position = std::max (0, length - position - 2); }

    bool running() const noexcept { return position < length; }
    int remaining() const noexcept { return length - position; }

    /** The weight of the sample, 0 → 1 across the fade, then 1. */
    double next() noexcept
    {
        if (! running())
            return 1.0;

        return raisedCosineIn (position++, length);
    }

private:
    int length = 0, position = 0;
};

} // namespace agate::voice
