#pragma once

#include "dsp/Modes.h"

#include <memory>

namespace galena::dsp::clip
{

/**
    The resampler of one factor and filter (NOTES.md, The recommended oversampler, Settled 32), two
    channels, blocks of up to `maxBlock` host samples. Linear: Galena's own half-band FIRs
    (HalfBand.h), stage 1 transition 0.045, inner stages 0.25. Minimum: JUCE's polyphase IIR, stage 1
    0.045, stage n 0.9 · (0.5 − 0.4535 / 2ⁿ⁻¹), all at −110 dB, integer latency off. up() fills the
    oversampled buffers, down() reads them: writing a buffer and calling down() alone decimates
    anything (Delta's decimator).
*/
class Resampler
{
public:
    virtual ~Resampler() = default;

    /** n ≤ maxBlock host samples per channel into top(), n · factor() samples each. */
    virtual void up (const float* const* in, int numChannels, int n) noexcept = 0;

    /** n · factor() samples of top() per channel down to n host samples in `out`. */
    virtual void down (float* const* out, int numChannels, int n) noexcept = 0;

    /** The oversampled buffer of a channel; it stays where it is for the resampler's life. */
    virtual float* top (int channel) noexcept = 0;

    /** Up and down together, host samples. */
    virtual double latency() const noexcept = 0;

    virtual void reset() noexcept = 0;

    virtual int factor() const noexcept = 0;
};

/** Not real-time safe. */
std::unique_ptr<Resampler> makeResampler (OversamplingFilter, int factorIndex, int maxBlock);

/** Stage n's (1 = host ↔ 2×) normalised transition width. */
float transitionWidth (OversamplingFilter, int stage) noexcept;

/** Minimum phase's stop band per stage (JUCE's design). */
inline constexpr float stopBandDb = -110.0f;

} // namespace galena::dsp::clip
