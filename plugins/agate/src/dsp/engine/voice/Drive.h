#pragma once

#include "dsp/engine/voice/VoiceFilter.h"

#include "common/dsp/Oversampler2x.h"

#include <array>

// The drive stage before both filters (../NOTES.md, Drive): y = tanh (d·x)/tanh d, d = 63·u², at 2×
// through myzel::dsp::Oversampler2x around a first-order ADAA tanh. Double precision.

namespace agate::voice
{

/** d for a drive amount u in 0…1. */
inline double driveFactor (double u) noexcept { return 63.0 * u * u; }

/** The static curve, for tests and the reference. */
double driveCurve (double x, double d) noexcept;

/** log cosh v, accurate to the last bits near 0 (where the ADAA's differences live) and for large |v|. */
double logCosh (double v) noexcept;

/**
    First-order ADAA of tanh (d·x)/tanh d: y[n] = (G(x[n]) − G(x[n−1]))/(x[n] − x[n−1]),
    G(x) = log cosh (d·x)/(d·tanh d), and the curve at the midpoint when |Δx| < 10⁻⁵. When d moves,
    G(x[n−1]) is taken again at the new d, so every output is the mean of one curve over the step.
*/
class AntiderivativeTanh
{
public:
    void reset() noexcept
    {
        previous = previousG = 0.0;
        previousD = -1.0;
    }

    double process (double x, double d) noexcept;

private:
    void setDrive (double d) noexcept;

    double previous = 0.0, previousG = 0.0, previousD = -1.0;
    double tanhD = 1.0, normalise = 1.0;
};

class Drive
{
public:
    void reset() noexcept;

    /** In place, n samples of one channel; d holds the drive factor per sample (> 0). */
    void process (double* x, int n, int channel, const double* d) noexcept;

    /**
        Runs n samples of a channel's recent input through the stage at d and drops the output. The
        half-bands ring near the host's Nyquist when they start from zero on a sounding signal
        (−26 dB of it after 32 samples); a stage switched on mid-note starts warm instead.
    */
    void warm (const float* x, int n, int channel, double d) noexcept;

    /** The low-frequency delay of the driven path against the dry one, in host samples. */
    double latencySamples() const noexcept;

private:
    std::array<myzel::dsp::Oversampler2x, maxChannels> oversamplers;
    std::array<AntiderivativeTanh, maxChannels> shapers;
};

} // namespace agate::voice
