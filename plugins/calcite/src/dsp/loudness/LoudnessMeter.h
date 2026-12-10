#pragma once

#include <array>
#include <optional>
#include <vector>

namespace calcite::loudness
{

/** A biquad in direct form I, double precision. */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

/** BS.1770's two K-weighting stages at any rate (dsp/NOTES.md, Loudness). */
Biquad kShelf (double sampleRate);
Biquad kHighPass (double sampleRate);

/**
    BS.1770 gated loudness over a sliding window of the last non-silent blocks (dsp/NOTES.md,
    Loudness): 400 ms blocks every 100 ms; a block under the absolute gate (−70 LUFS) does not enter
    the window, so a pause keeps the reading instead of draining it. Allocates in prepare() only.
*/
class LoudnessMeter
{
public:
    /** windowSeconds: how much non-silent signal the reading covers (30 s in Switch). */
    void prepare (double sampleRate, double windowSeconds);
    void reset();

    /** One or two channels; true when a 100 ms hop completed in this block. */
    bool process (const float* const* channels, int numChannels, int numSamples) noexcept;

    /** The gated integrated loudness of the window in LUFS, nullopt before a block passed the gate. */
    std::optional<double> integrated() const noexcept { return reading; }

    static constexpr double absoluteGate = -70.0;
    static constexpr double relativeGate = -10.0;

private:
    struct State
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };

    static double run (const Biquad& f, State& s, double x) noexcept;
    void completeHop() noexcept;
    void recompute() noexcept;

    Biquad shelf, highPass;
    std::array<std::array<State, 2>, 2> states {}; // [channel][stage]
    int hopLength = 4800;
    int hopFill = 0;
    double hopSum = 0;
    std::array<double, 4> hops {};                 // the last four hops' sums of squares
    int hopsSeen = 0;

    std::vector<double> window;                    // block mean squares, a ring
    int windowNext = 0;
    int windowCount = 0;
    std::optional<double> reading;
};

double toLufs (double meanSquare) noexcept;

} // namespace calcite::loudness
