#pragma once

#include "dsp/Modes.h"

#include <juce_dsp/juce_dsp.h>

#include <memory>

namespace galena::dsp::clip
{

/**
    The resampler of one factor and filter (NOTES.md, The recommended oversampler, Settled 32):
    JUCE's half-band cascade with every stage specified here, not by its constructor. Linear: FIR,
    stage 1 transition 0.045 at −110 dB, inner stages 0.25 at −110 dB. Minimum: IIR, stage 1 0.045,
    stage n 0.9 · (0.5 − 0.4535 / 2ⁿ⁻¹), all at −110 dB. Up and down alike; integer latency off.
    Two channels, blocks of up to `maxBlock` host samples. Not real-time safe.
*/
std::unique_ptr<juce::dsp::Oversampling<float>> makeResampler (OversamplingFilter, int factorIndex, int maxBlock);

/** Stage n's (1 = host ↔ 2×) normalised transition width. */
float transitionWidth (OversamplingFilter, int stage) noexcept;

inline constexpr float stopBandDb = -110.0f;

} // namespace galena::dsp::clip
