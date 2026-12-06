#pragma once

#include "common/dsp/Interpolators.h"
#include "common/dsp/Oversampler2x.h"
#include "dsp/common/Modulation.h"
#include "dsp/machines/Machine.h"

#include <limits>
#include <numbers>

namespace mulberry::dsp
{

using myzel::dsp::MirroredRing;
using myzel::dsp::WindowedSinc;

/**
    Clean: ideal memory. Windowed-sinc reads, a record stage that writes the sample as recorded
    and adds its limiting (a tanh ceiling, computed at 8x, linear phase) a few samples later, a
    sine/random chorus as Wobble.

    Param A (Glide): how a Time change happens. 0 jumps by crossfading two read heads (40 ms, no
    pitch), 1 glides like a tape transport; in between, that share of the change jumps and the
    rest glides.
    Param B (Reverse): the output reads play the memory backwards, window by window (each read's
    window is its own delay), blended with the forward reads at equal power. The feedback reads
    stay forward, so the loop is untouched. 0 bypasses it exactly.

    See NOTES.md.
*/
class CleanMachine final : public EchoMachine
{
public:
    explicit CleanMachine (uint32_t seed = 1) : randomSeed (seed) {}

    void prepare (double sampleRate, SlotMemory& memory) override;
    void reset() noexcept override;
    void process (LoopContext& loop, const std::array<ReadList, 2>& reads,
                  const MachineSettings& settings, int numSamples) noexcept override;
    double predictedPassGain (double hz, const MachineSettings& settings) const noexcept override;
    float currentTimeMs (int line) const noexcept override;

    static constexpr float limit = 3.0f;            // record-level ceiling (+9.5 dBFS)
    static constexpr float safetyCeiling = 5.0f;    // bounds what the band-limited residual leaves (never at playing level)
    static constexpr float crossfadeMs = 40.0f;
    static constexpr float wobbleHz = 0.8f;         // x Wobble Rate
    static constexpr float wobbleDeviation = 0.001f;// peak pitch deviation at nominal Wobble
    static constexpr float wobbleRandom = 0.25f;    // nominal share of the random part
    static constexpr float noiseDb = -100.0f;       // nominal floor (RMS)
    static constexpr float seamMs = 20.0f;          // reversed windows crossfade over this (at most half a window)
    static constexpr double reverseGlideMs = 8.0, reverseAccelMs = 2.0;   // B's glide: critically damped, about 25 ms to settle
    static constexpr double gridToleranceSamples = 1.0;   // a host position further off than this is a jump

    /** sin (x pi / 2) for x in [0, 1], within 4e-6 and exactly 1 at 1: the seams' gains without a libm call per read. */
    static float quarterSine (float x) noexcept
    {
        constexpr auto taylor = [] (double a)
        {
            const auto a2 = a * a;
            return a * (1.0 + a2 * (-1.0 / 6.0 + a2 * (1.0 / 120.0 + a2 * (-1.0 / 5040.0 + a2 * (1.0 / 362880.0)))));
        };
        constexpr auto norm = (float) (1.0 / taylor (std::numbers::pi / 2.0));
        const auto a = x * std::numbers::pi_v<float> * 0.5f, a2 = a * a;
        return norm * a * (1.0f + a2 * (-1.0f / 6.0f + a2 * (1.0f / 120.0f + a2 * (-1.0f / 5040.0f + a2 * (1.0f / 362880.0f)))));
    }

    /** The record stage's transfer: a tanh scaled to the limit. */
    static double clip (double x) noexcept
    {
        const auto e = std::exp (-2.0 * std::abs (x) / (double) limit);
        return std::copysign ((double) limit * (1.0 - e) / (1.0 + e), x);
    }

    /**
        The record stage's limiting, added after the fact: the residual clip(x) - x computed at
        8x through linear-phase half-bands, so it lines up exactly with the sample it belongs to
        (latency host samples ago). The written sample itself is never filtered.
    */
    class Limiter
    {
    public:
        void reset() noexcept
        {
            outer.reset();
            mid.reset();
            inner.reset();
            align = 0.0;
        }

        /**
            The residuals of two lines for the samples recorded `latency` samples ago (the lines
            are independent, so the processor overlaps them).
        */
        static void processPair (Limiter& a, Limiter& b, double xa, double xb, double& ra, double& rb) noexcept
        {
            std::array<double, 2> twiceA, twiceB;
            a.outer.upsample (xa, twiceA[0], twiceA[1]);
            b.outer.upsample (xb, twiceB[0], twiceB[1]);
            for (size_t i = 0; i < 2; ++i)
            {
                std::array<double, 2> fourA, fourB;
                a.mid.upsample (twiceA[i], fourA[0], fourA[1]);
                b.mid.upsample (twiceB[i], fourB[0], fourB[1]);
                for (size_t j = 0; j < 2; ++j)
                {
                    fourA[j] = a.eightTimes (fourA[j]);
                    fourB[j] = b.eightTimes (fourB[j]);
                }
                twiceA[i] = a.mid.downsample (fourA[0], fourA[1]);
                twiceB[i] = b.mid.downsample (fourB[0], fourB[1]);
            }
            ra = a.outer.downsample (twiceA[0], twiceA[1]);
            rb = b.outer.downsample (twiceB[0], twiceB[1]);
        }

        static constexpr int latency = 39;   // 28.5 + 8.25 + 2.125 + 0.125

    private:
        double eightTimes (double q) noexcept
        {
            double u0, u1;
            inner.upsample (q, u0, u1);
            // One 8x sample of delay makes the whole latency a whole number of host samples.
            const auto delayed = align;
            align = clip (u1) - u1;
            return inner.downsample (delayed, clip (u0) - u0);
        }

        myzel::dsp::LinearPhaseHalfBand<14> outer { 90.0 };
        myzel::dsp::LinearPhaseHalfBand<8> mid { 95.0 };
        myzel::dsp::LinearPhaseHalfBand<4> inner { 90.0 };
        double align = 0.0;
    };

private:
    /** A line's time: a glided part and a jumped part (crossfaded), as Glide splits a change. */
    struct LineTime
    {
        InertialGlide glide;    // samples
        double jumpNow = 0.0, jumpTarget = 0.0, jumpFrom = 0.0;
        float fade = 1.0f, fadeStep = 0.0f;
        double lastTarget = 0.0;
        bool fading() const noexcept { return fade < 1.0f; }
    };

    /**
        The window clock of the reversed reads at one fraction of a line's Time (reads at the same
        fraction share it). A read at delay offset + 2 (t - start) runs backwards one sample per
        sample over the window; at its end the next window starts and the old read runs on through
        the seam. See NOTES.md, Reverse.
    */
    struct Window
    {
        float fraction = 0.0f;
        bool used = false, referenced = false;
        bool relock = false;                    // re-align to the grid at the next sample no seam runs
        double start = 0.0, end = 0.0;          // clock (samples); the length is latched at the start
        double startBeat = 0.0, lengthBeats = 0.0;  // on the host's grid (lengthBeats 0: free running)
        double oldStart = 0.0;                  // the previous window, running on through the seam
        float seam = 1.0f, seamStep = 0.0f;     // seam progress, 1 = none running
        double oldDelay = 0.0;                  // the old read's delay this sample, during a seam (before the read's offset)
        float newGain = 1.0f, oldGain = 0.0f;
        double lead = 0.0;                      // the smallest offset of the reads on it (samples)
        int due = 0;                            // sample of this sub-block from which it may end
    };

    static bool sameWindow (const Window& a, const Window& b) noexcept
    {
        const auto eq = [] (double x, double y) { return ! (x < y) && ! (x > y); };
        return eq (a.fraction, b.fraction) && a.used == b.used && a.referenced == b.referenced && a.relock == b.relock
            && eq (a.start, b.start) && eq (a.end, b.end) && eq (a.startBeat, b.startBeat) && eq (a.lengthBeats, b.lengthBeats)
            && eq (a.oldStart, b.oldStart) && eq (a.seam, b.seam) && eq (a.seamStep, b.seamStep) && eq (a.oldDelay, b.oldDelay) && eq (a.newGain, b.newGain) && eq (a.oldGain, b.oldGain) && eq (a.lead, b.lead)
            && a.due == b.due;
    }

    /** The host's beat grid at one sample: valid only with SYNC on and a playing transport. */
    struct Grid
    {
        bool sync = false;
        double ppq = 0.0;               // quarter notes at this sample
        double samplesPerBeat = 0.0;
    };

    void updateTime (LineTime& t, double targetSamples, float glide, bool snap) noexcept;
    double windowLength (float fraction, size_t line) const noexcept;
    int dueIn (double end) const noexcept { return (int) std::clamp (std::ceil (end - clock), 0.0, (double) std::numeric_limits<int>::max()); }
    void placeWindow (Window& w, double t, double length, const Grid& grid, bool atNow) const noexcept;
    void nextWindow (Window& w, double t, double length, const Grid& grid) const noexcept;
    /** The forward reads of one sample: both lines' positions and their Glide crossfade. */
    struct Heads
    {
        std::array<double, 2> now, then;
        std::array<float, 2> gainNow, gainThen;
        std::array<bool, 2> fading;
    };

    void advanceWindows (const Grid& grid, int k) noexcept;
    void readEntry (const std::array<ReadList, 2>& reads, const Heads& heads, size_t l, int i, int k, float forwardGain, float reverseGain,
                    double msScale, double feedbackOffset, std::array<float, numBuses>& bus) const noexcept;
    void readReversed (const std::array<ReadList, 2>& reads, const Heads& heads, int k, float forwardGain, float reverseGain,
                       double msScale, double feedbackOffset, bool oneTransport, std::array<float, numBuses>& bus) const noexcept;
    void assignWindows (const std::array<ReadList, 2>& reads, const Grid& grid, bool jumped, double msScale, bool oneTransport) noexcept;

    uint32_t randomSeed;
    double fs = 48000.0;
    std::array<MirroredRing, 2> rings;
    std::array<LineTime, 2> times;
    std::array<Limiter, 2> limiters;
    bool snapNext = true;

    // Wobble (one transport unless Dual)
    std::array<myzel::dsp::SineLfo, 2> lfo;
    std::array<myzel::dsp::SmoothRandom, 2> drift;
    std::array<float, 2> modNow {}, modStep {};
    float dualMix = 0.0f;

    std::array<WhiteNoise, 2> noise;

    // Reverse
    static constexpr int maxWindows = ReadList::maxReads;
    std::array<std::array<Window, maxWindows>, 2> windows {};
    std::array<std::array<int8_t, ReadList::maxReads>, 2> windowOf {};     // per read entry, -1: not reversed
    std::array<std::array<int8_t, maxWindows>, 2> activeWindows {};
    std::array<int, 2> activeCount {};
    std::array<std::array<int8_t, maxWindows>, 2> busy {};      // per line: the windows whose seam runs
    std::array<int, 2> nextDue {}, seaming {};                  // per line: the first window end of the sub-block, busy's count
    double clock = 0.0;             // samples since the slot started: the free-running windows' origin
    double seamSamples = 960.0, shortestWindow = 48.0, longestWindow = 1.0;
    InertialGlide reverse;          // B: no step and no kink, so neither its start nor its end clicks
    bool wasReversing = false;
    bool mirrored = false;          // this sub-block line 1's windows are line 0's (assignWindows)
    bool gridLocked = false;
    double gridPpq = 0.0, gridSamplesPerBeat = 0.0;
    int gridBlock = 0;
};

} // namespace mulberry::dsp
