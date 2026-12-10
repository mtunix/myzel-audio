#pragma once

#include "dsp/Modes.h"

#include <vector>

namespace galena::dsp::clip
{

/** The antialiasing per factor (NOTES.md, The recommended scheme, Settled 30). */
enum class Scheme
{
    bare,       // Off: y = x below the knee, c · g (x / c) above
    first,      // 2×: C8, then first-order ADAA
    second      // 4× and up: C5, then second-order ADAA
};

constexpr Scheme schemeFor (int factorIndex) noexcept
{
    return factorIndex == 0 ? Scheme::bare : (factorIndex == 1 ? Scheme::first : Scheme::second);
}

/** The curve stage's own delay in oversampled samples: pre-filter and the ADAA's linear part. */
constexpr int curveDelayOversampled (int factorIndex) noexcept
{
    return factorIndex == 0 ? 0 : (factorIndex == 1 ? 4 : 3);
}

/** Which curve plays: `to`, or while a mode switch fades, `from` crossfaded into `to`. */
struct CurveBlend
{
    Mode to = Mode::soft, from = Mode::soft;
    const float* weights = nullptr;     // fading only: `to`'s weight per host sample, n + 1 values, [0] the one before the block
    bool fading = false;
};

/** Working memory one stage uses during process() and no longer: shared by every stage of a chain. */
struct StageScratch
{
    void allocate (int maxOversampledSamples);

    std::vector<float> padded, from;
    std::vector<double> filtered;
};

/** Where in its host sample an oversampled sample reads the Ceiling (CurveStage::setCeilingPhase). */
struct CeilingPhase
{
    double value = 0.0;
    bool interpolated = false;
};

/**
    The curve at one oversampling factor, one channel (NOTES.md, The recommended scheme, A moving
    Ceiling): an optional pad of whole oversampled samples, the pre-filter, the curve with its
    antialiasing, each sample's average taken of the curve at that sample's Ceiling. Its only state is
    the input's history, so a mode switch needs no warm-up. Writes the scheme's linear part L beside
    the output when asked (Delta: L − y is exactly 0 below the knee).
*/
class CurveStage
{
public:
    static constexpr int maxPad = 31;   // oversampled samples: a pad of M or more is taken at the host rate

    /** Not real-time safe. */
    void prepare (int factorIndex);

    /** Oversampled samples of delay in front of the pre-filter, 0 … maxPad. Not real-time safe. */
    void setPad (int oversampledSamples);

    /**
        Oversampled sample m of host sample j then reads c at j + p + m/M, p in (−1, 0], on the straight
        line between neighbouring host samples (NOTES.md, Ceiling automation), so it moves with the
        audio and not in steps of a host sample; process() then reads ceiling[−1] … ceiling[n].
        Without it, c[j] is held over the M samples. Ignored at Off.
    */
    void setCeilingPhase (double p) noexcept;

    void reset() noexcept;

    /**
        n host samples' worth (n · M oversampled samples) of `x`, replaced by the curve's output;
        `ceiling` holds c per host sample (see setCeilingPhase). `linearPart`, if not null, receives L
        per oversampled sample.
    */
    void process (float* x, const float* ceiling, int n, const CurveBlend&, float* linearPart, StageScratch&) noexcept;

    int factor() const noexcept { return oversampling; }

private:
    void runCurve (Mode, const float* in, const double* filtered, const float* ceiling, int n, float* y, float* linearPart) const noexcept;

    int factorIndex = 0, oversampling = 1, taps = 0, pad = 0, history = 0;
    CeilingPhase phase;
    std::vector<float> held;            // the last `history` input samples
    double filteredHeld[2] {};          // the last pre-filtered samples (ADAA's previous x̃)
};

} // namespace galena::dsp::clip
