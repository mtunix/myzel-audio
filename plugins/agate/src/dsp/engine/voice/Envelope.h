#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

// The DAHDSR of ../NOTES.md, Envelopes. Every timed stage follows one normalised law, so the tests
// check each against its closed form, and a time change mid-segment bends the curve without a step.

namespace agate::voice
{

/** ln 1001: κ = c·ln 1001, so c = +1 is the overshoot form with r = 0.001. */
inline constexpr double curveLog = 6.908754779315221;

/**
    One segment's progress u = t/T and shape s(u) = (1 − e^(−κu))/(1 − e^(−κ)) (s = u at κ = 0), both
    0 → 1, advanced per sample by the recursion s ← G + (s − G)·α, G = 1/(1 − e^(−κ)), α = e^(−κ/N),
    or n samples at once with α^n. A new length changes the step and α, never u or s: the rest of the
    segment takes the new time from where it is. A segment of N samples outputs s(1/N) … s(N/N) = 1;
    a zero length arrives at once.
*/
class Segment
{
public:
    void begin (double samples, double curve) noexcept
    {
        u = s = 0.0;
        kappa = std::clamp (curve, -1.0, 1.0) * curveLog;
        linear = std::abs (kappa) < 1.0e-9;
        target = linear ? 0.0 : 1.0 / (1.0 - std::exp (-kappa));
        length = -1.0;
        setLength (samples);
    }

    void setLength (double samples) noexcept
    {
        if (juce::exactlyEqual (samples, length))
            return;

        length = samples;
        step = samples > 0.0 ? 1.0 / samples : 2.0;
        alpha = linear ? 1.0 : std::exp (-kappa * step);
        poweredN = 0;
    }

    /** One sample; true once the segment has arrived (s exactly 1). */
    bool advance() noexcept
    {
        u += step;

        // The tolerance absorbs the rounding of u over millions of steps, never a whole sample.
        if (u >= 1.0 - 1.0e-9)
        {
            u = s = 1.0;
            return true;
        }

        s = linear ? u : target + (s - target) * alpha;
        return false;
    }

    /**
        Up to n samples at once, where n calls of advance() would land (u within rounding, s by α^n);
        returns the samples taken, fewer than n when the segment arrives on the way.
    */
    int advance (int n) noexcept
    {
        // Far from the arrival the quotient below exceeds n whatever its rounding: the division is
        // needed only near it (the margin 1e-12 is far above the products' rounding).
        const auto rest = 1.0 - 1.0e-9 - u;

        if (! (rest > (double) n * step * (1.0 + 1.0e-12)))
        {
            const auto toArrival = std::max (1.0, std::ceil (rest / step));

            if (toArrival <= (double) n)
            {
                u = s = 1.0;
                return (int) toArrival;
            }
        }

        u += (double) n * step;

        if (linear)
        {
            s = u;
        }
        else
        {
            if (n != poweredN)
            {
                poweredAlpha = std::pow (alpha, (double) n);
                poweredN = n;
            }

            s = target + (s - target) * poweredAlpha;
        }

        return n;
    }

    bool arrived() const noexcept { return u >= 1.0; }
    double shape() const noexcept { return s; }
    double progress() const noexcept { return u; }

private:
    double u = 0.0, s = 0.0, kappa = 0.0, target = 0.0, step = 2.0, alpha = 1.0, length = -1.0;
    double poweredAlpha = 1.0;
    int poweredN = 0;
    bool linear = true;
};

/** A DAHDSR: times in samples, levels linear, curves −1…+1. State in double, advanced per sample. */
class Envelope
{
public:
    enum class Stage : std::uint8_t
    {
        delay,
        attack,
        hold,
        decay,
        sustain,
        release,
        done
    };

    struct Times
    {
        double delay = 0.0, attack = 0.0, hold = 0.0, decay = 0.0, release = 0.0;
    };

    struct Curves
    {
        double attack = 0.0, decay = 1.0, release = 1.0;
    };

    /** Sustain moves to a new value linearly over this many samples, one control tick. */
    static constexpr int sustainRampSamples = 16;

    /** Delay, then attack from startLevel (0 at a note-on). */
    void start (double startLevel, const Times& t, double sustainLevel, const Curves& c) noexcept
    {
        times = t;
        curves = c;
        sustain = sustainTarget = std::clamp (sustainLevel, 0.0, 1.0);
        sustainSteps = 0;
        from = level = startLevel;

        if (times.delay > 0.0)
        {
            stage = Stage::delay;
            segment.begin (times.delay, 0.0);
        }
        else
        {
            beginAttack();
        }
    }

    /** Times for the stages to come and the one running (its rest bends to the new length). */
    void setTimes (const Times& t) noexcept
    {
        times = t;

        switch (stage)
        {
            case Stage::delay:      segment.setLength (times.delay); break;
            case Stage::attack:     segment.setLength (times.attack); break;
            case Stage::hold:       segment.setLength (times.hold); break;
            case Stage::decay:      segment.setLength (times.decay); break;
            case Stage::release:    segment.setLength (times.release); break;
            case Stage::sustain:
            case Stage::done:
                break;
        }
    }

    /** The curves of the segments that start from now on. */
    void setCurves (const Curves& c) noexcept { curves = c; }

    void setSustain (double target, bool immediately) noexcept
    {
        target = std::clamp (target, 0.0, 1.0);

        if (immediately)
        {
            sustain = sustainTarget = target;
            sustainSteps = 0;
            if (stage == Stage::sustain)
                level = sustain;
            return;
        }

        if (juce::exactlyEqual (target, sustainTarget))
            return;

        sustainTarget = target;
        sustainStep = (sustainTarget - sustain) / sustainRampSamples;
        sustainSteps = sustainRampSamples;
    }

    /** The gate closes: release from the current level, in any stage. */
    void release() noexcept
    {
        if (stage == Stage::release || stage == Stage::done)
            return;

        from = level;
        stage = Stage::release;
        segment.begin (times.release, curves.release);
    }

    /** One sample: advances, then returns the level of that sample. */
    double next() noexcept
    {
        if (sustainSteps > 0)
        {
            sustain = --sustainSteps == 0 ? sustainTarget : sustain + sustainStep;
        }

        switch (stage)
        {
            case Stage::delay:
                if (segment.advance())
                    beginAttack();
                break;

            case Stage::attack:
                if (segment.advance())
                {
                    level = 1.0;
                    beginHold();
                }
                else
                {
                    level = from + (1.0 - from) * segment.shape();
                }
                break;

            case Stage::hold:
                if (segment.advance())
                    beginDecay();
                break;

            case Stage::decay:
                if (segment.advance())
                {
                    stage = Stage::sustain;
                    level = sustain;
                }
                else
                {
                    level = sustain + (1.0 - sustain) * (1.0 - segment.shape());
                }
                break;

            case Stage::sustain:
                level = sustain;
                break;

            case Stage::release:
                if (segment.advance())
                {
                    level = 0.0;
                    stage = Stage::done;
                }
                else
                {
                    level = from * (1.0 - segment.shape());
                }
                break;

            case Stage::done:
                break;
        }

        return level;
    }

    /**
        Many samples at once, for an envelope only read at control ticks (ENV 2, 3): the levels n
        calls of next() reach, within rounding, at a cost that does not grow with n.
    */
    void advance (int samples) noexcept
    {
        if (samples <= 0)
            return;

        if (sustainSteps > 0)
        {
            const auto k = std::min (samples, sustainSteps);
            sustainSteps -= k;
            sustain = sustainSteps == 0 ? sustainTarget : sustain + k * sustainStep;
        }

        while (samples > 0)
        {
            switch (stage)
            {
                case Stage::delay:
                    samples -= segment.advance (samples);
                    if (segment.arrived())
                        beginAttack();
                    break;

                case Stage::attack:
                    samples -= segment.advance (samples);
                    if (segment.arrived())
                    {
                        level = 1.0;
                        beginHold();
                    }
                    else
                    {
                        level = from + (1.0 - from) * segment.shape();
                    }
                    break;

                case Stage::hold:
                    samples -= segment.advance (samples);
                    if (segment.arrived())
                        beginDecay();
                    break;

                case Stage::decay:
                    samples -= segment.advance (samples);
                    if (segment.arrived())
                    {
                        stage = Stage::sustain;
                        level = sustain;
                    }
                    else
                    {
                        level = sustain + (1.0 - sustain) * (1.0 - segment.shape());
                    }
                    break;

                case Stage::sustain:
                    level = sustain;
                    samples = 0;
                    break;

                case Stage::release:
                    samples -= segment.advance (samples);
                    if (segment.arrived())
                    {
                        level = 0.0;
                        stage = Stage::done;
                    }
                    else
                    {
                        level = from * (1.0 - segment.shape());
                    }
                    break;

                case Stage::done:
                    samples = 0;
                    break;
            }
        }
    }

    double get() const noexcept { return level; }
    Stage currentStage() const noexcept { return stage; }
    bool finished() const noexcept { return stage == Stage::done; }

    /** The level will not move until the next tick or event. */
    bool stationary() const noexcept { return (stage == Stage::sustain && sustainSteps == 0) || stage == Stage::done; }

private:
    void beginAttack() noexcept
    {
        stage = Stage::attack;
        from = level;
        segment.begin (times.attack, curves.attack);
    }

    void beginHold() noexcept
    {
        if (times.hold > 0.0)
        {
            stage = Stage::hold;
            segment.begin (times.hold, 0.0);
        }
        else
        {
            beginDecay();
        }
    }

    // Sustain at 1 makes the decay a no-op: the level stays exactly 1.
    void beginDecay() noexcept
    {
        if (sustain >= 1.0 && sustainSteps == 0)
        {
            stage = Stage::sustain;
            return;
        }

        stage = Stage::decay;
        segment.begin (times.decay, curves.decay);
    }

    Segment segment;
    Times times;
    Curves curves;
    Stage stage = Stage::done;
    double level = 0.0, from = 0.0;
    double sustain = 1.0, sustainTarget = 1.0, sustainStep = 0.0;
    int sustainSteps = 0;
};

} // namespace agate::voice
