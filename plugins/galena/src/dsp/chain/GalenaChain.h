#pragma once

#include "dsp/Modes.h"
#include "dsp/chain/Fades.h"

namespace galena::dsp
{

/** Plain-value snapshot of every control the chain reads, taken once per block. */
struct ChainSettings
{
    float ceilingDb = 0.0f;
    Mode mode = Mode::soft;
    bool autoGain = true;
    float outputDb = 0.0f;
    bool delta = false;
    bool bypass = false;
    OversamplingSettings oversampling;
    bool offline = false;           // the host renders (isNonRealtime): Render's factor, else Live's
};

/**
    The Galena signal path (PLAN.md, Signal flow). M0: the input through Output and Bypass, latency
    0. The clip, Auto Gain, Delta and the oversampling arrive in M1; until then Ceiling, Mode, Auto
    Gain, Delta and the oversampling state are read but change nothing.

    With Output at exactly 0 dB and Bypass settled the output is the input, bit for bit: the
    samples are never touched.
*/
class GalenaChain
{
public:
    /** Not real-time safe. */
    void prepare (double sampleRate, int maximumBlockSize, int numChannels);

    void reset() noexcept;

    /** Mono (one channel) or stereo (two), any block length, in place. */
    void process (float* const* channels, int numChannels, int numSamples, const ChainSettings&) noexcept;

    /** What the host is told: constant per filter (PLAN.md, Latency); 0 until M1 builds the oversampling. */
    static int latencySamples (OversamplingFilter, double sampleRate) noexcept;

    /** Output's linear gain: exactly 1 at 0 dB, never 10^(0/20) computed. */
    static float gainFor (float db) noexcept;

    static constexpr double bypassSeconds = 0.02;
    static constexpr double outputPoleMs = 3.0;     // each of Output's two poles: 99 % of a step in 19.9 ms (PLAN.md: 20 ms)

private:
    bool primed = false;
    Crossfade bypassFade;
    GainSmoother outputGain;
};

} // namespace galena::dsp
