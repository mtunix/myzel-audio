#pragma once

#include "dsp/engine/Instrument.h"

#include "common/dsp/Blocks.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// An LFO's shapes, phase and fade-in (../NOTES.md, LFOs). The voice runs one per poly LFO, the
// instrument one per mono LFO; both evaluate it once per control tick.

namespace agate::voice
{

inline constexpr double minimumLfoRate = 0.01, maximumLfoRate = 100.0;

/** The rate in Hz: free, or the synced note value at the tempo, times 2^octaves from the matrix, clamped. */
inline double lfoRateHz (const engine::LfoSettings& s, double tempoBpm, double octaves) noexcept
{
    const auto base = s.sync ? tempoBpm / 60.0 / s.syncRate.beats() : (double) s.rateHz;
    return std::clamp (juce::exactlyEqual (octaves, 0.0) ? base : base * std::exp2 (octaves), minimumLfoRate, maximumLfoRate);
}

/** The delay and fade-in gain, `age` seconds after its start (note-on, or the mono LFO's first note). */
inline double lfoFadeGain (const engine::LfoSettings& s, double age) noexcept
{
    if (age < (double) s.delay)
        return 0.0;

    if (s.fade <= 0.0f)
        return 1.0;

    return std::min (1.0, (age - (double) s.delay) / (double) s.fade);
}

/** The shape's value at a phase in [0, 1): every shape but the random ones passes 0 at phase 0. */
inline double lfoShape (engine::LfoShape shape, double phase, double held, double previous) noexcept
{
    using engine::LfoShape;

    switch (shape)
    {
        case LfoShape::sine:          return std::sin (2.0 * std::numbers::pi * phase);
        case LfoShape::triangle:      return 4.0 * std::abs (std::fmod (phase + 0.75, 1.0) - 0.5) - 1.0;
        case LfoShape::sawUp:         return 2.0 * std::fmod (phase + 0.5, 1.0) - 1.0;
        case LfoShape::sawDown:       return 1.0 - 2.0 * std::fmod (phase + 0.5, 1.0);
        case LfoShape::square:        return phase < 0.5 ? 1.0 : -1.0;
        case LfoShape::sampleHold:    return held;
        case LfoShape::smoothRandom:  return previous + (held - previous) * (0.5 - 0.5 * std::cos (std::numbers::pi * phase));
    }

    return 0.0;
}

/** One LFO's running state: its phase and its random values (a new draw at every wrap). */
class Lfo
{
public:
    /** Phase in cycles; the random shapes draw their first two values from rng. */
    void start (double startPhase, myzel::dsp::Rng& generator) noexcept
    {
        rng = generator;
        phase = startPhase - std::floor (startPhase);
        previous = rng.bipolar();
        held = rng.bipolar();
    }

    void reseed (std::uint32_t seed) noexcept { rng.setSeed (seed); }

    /** Moves the phase on by a number of cycles; every wrap draws a new random value. */
    void advance (double cycles) noexcept
    {
        phase += cycles;

        if (phase < 1.0)
            return;

        const auto wraps = std::floor (phase);
        phase -= wraps;

        // Only the last two draws are audible; a few more keep the sequence honest at high rates.
        for (int i = 0; i < std::min (4, (int) wraps); ++i)
            draw();
    }

    /** Sets the phase outright (a mono LFO locked to the song position); crossing a whole cycle draws. */
    void setCycles (double cycles) noexcept
    {
        const auto whole = std::floor (cycles);

        if (! juce::exactlyEqual (whole, lastWhole))
        {
            lastWhole = whole;
            draw();
        }

        phase = cycles - whole;
    }

    double value (engine::LfoShape shape) const noexcept { return lfoShape (shape, phase, held, previous); }
    double getPhase() const noexcept { return phase; }

private:
    void draw() noexcept
    {
        previous = held;
        held = rng.bipolar();
    }

    myzel::dsp::Rng rng;
    double phase = 0.0, held = 0.0, previous = 0.0, lastWhole = 0.0;
};

} // namespace agate::voice
