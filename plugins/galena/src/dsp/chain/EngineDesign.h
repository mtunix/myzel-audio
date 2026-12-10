#pragma once

#include "dsp/Modes.h"
#include "dsp/chain/Engine.h"

namespace galena::dsp::design
{

/** The oversampled rate stays at or under 1.6 MHz (Settled 27): 32× to 48 kHz, 16× to 96, 8× at 192. */
inline constexpr double maxOversampledRate = 1.6e6;

/** The largest factor index the rate allows (0, Off, above 800 kHz). */
int maxFactorIndex (double sampleRate) noexcept;

/** The factor index in effect for a requested one at this rate: the menus show it. */
int effectiveFactorIndex (int requested, double sampleRate) noexcept;

/**
    D(M), host samples, the delay of an engine without its pad (NOTES.md, Latency): Linear, the
    resampler's latency plus the curve stage's (exact, a multiple of 1/M); Minimum, the group delay at
    100 Hz of the engine's impulse response. 0 at Off. Computed from built engines, once per process;
    the first call builds them (not real-time safe).
*/
double engineDelay (OversamplingFilter, int factorIndex, double sampleRate);

/** T: the largest D(M) over the factors the rate allows, rounded up (NOTES.md, Latency): Linear 94 / 93 / 91, Minimum 7. */
int latencySamples (OversamplingFilter, double sampleRate);

/** Host samples an engine runs from reset before its output is the steady one: its impulse response's tail under −100 dB. */
int warmUpSamples (OversamplingFilter, int factorIndex);

/** The pads and the Ceiling's delay that put an engine at T (NOTES.md, Latency, Ceiling automation). */
EnginePlan planFor (OversamplingFilter, int factorIndex, double sampleRate);

/** The engine's impulse response without pads, host samples (tests). */
const std::vector<double>& impulseResponse (OversamplingFilter, int factorIndex);

/** Group delay of an impulse response at a frequency, samples. */
double groupDelay (const std::vector<double>& impulse, double frequency, double sampleRate) noexcept;

inline constexpr double delayFrequency = 100.0;     // where Minimum's delay is taken

} // namespace galena::dsp::design
