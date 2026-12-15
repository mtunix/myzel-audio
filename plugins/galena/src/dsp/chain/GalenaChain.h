#pragma once

#include "common/dsp/Fades.h"
#include "dsp/Modes.h"
#include "dsp/chain/Engine.h"
#include "dsp/chain/SafetyClipProbe.h"
#include "dsp/clip/CurveStage.h"
#include "dsp/feed/ScopeFeed.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace galena::dsp
{

using myzel::dsp::Crossfade;
using myzel::dsp::GainSmoother;

/** Plain-value snapshot of every control the chain reads, taken once per block. */
struct ChainSettings
{
    float inputDb = 0.0f;
    float ceilingDb = 0.0f;
    Mode mode = Mode::soft;
    bool autoGain = true;
    float outputDb = 0.0f;
    bool delta = false;
    bool bypass = false;
    OversamplingSettings oversampling;
    bool offline = false;           // the host renders (isNonRealtime): Render's factor, else Live's
};

/** What the chain runs, for the editor and tests; written at the end of every block. Any thread. */
struct ChainStatus
{
    std::atomic<int> liveFactor { 2 };          // osLive's factor index in effect at this rate (the cap, Settled 27)
    std::atomic<int> renderFactor { 4 };        // osRender's
    std::atomic<int> runningFactor { 2 };       // the engine heard now (a switch's destination once it fades)
    std::atomic<int> enginesRun { 1 };          // the most engines the last block ran at once: 2 while one warms up or crossfades
    std::atomic<int> filter { 0 };              // the filter the audio runs with (a change switches while silent)
    std::atomic<int> latencySamples { 0 };      // that filter's T at this rate
};

/** A 5 Hz first-order TPT high-pass (common/dsp/Filters.h's DcBlocker) whose state can be set. */
class DcBlock
{
public:
    void prepare (double sampleRate, double cutoffHz = 5.0) noexcept;
    void reset (double state = 0.0) noexcept { s = state; }
    double state() const noexcept { return s; }

    double process (double x) noexcept
    {
        const auto v = (x - s) * gain;
        const auto lp = v + s;
        s = lp + v;
        return x - lp;
    }

private:
    double gain = 0.0, s = 0.0;
};

/**
    The Ceiling's and Input's glide (NOTES.md, Ceiling automation): a 20 ms multiplicative ramp, each
    value held on its target's side, then a 1 ms moving average; settled, exactly the target.
*/
class Glide
{
public:
    /** Not real-time safe: sizes the average's window. */
    void prepare (double sampleRate);

    void jumpTo (float value) noexcept;
    void setTarget (float value) noexcept { ramp.setTargetValue (value); }
    float next() noexcept;

    /** The ramp's last value, before the average: the control as it glides. */
    float current() const noexcept { return smoothed; }

private:
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> ramp;
    float smoothed = 1.0f;          // held on its target's side
    std::vector<float> window;      // the ramp's last values, a ring
    double sum = 0.0;
    size_t at = 0;
    int same = 0;                   // how many of the last values equal the newest
};

/**
    The Galena signal path (PLAN.md, Signal flow; src/dsp/clip/NOTES.md):

      in ─┬─ delay T ──────────────────────────────────────────────────────────────── Bypass dry
          └─ engine (pad, ↑OS, pre-filter, curve with ADAA, ↓OS) ─ DC block (Warm) ─ safety clip ─
             Auto Gain or Input ─ Output ─ Delta? ─ Bypass ─ latency fade ─ out
                └─ L − y ─ Delta's ↓OS ─ DC block (Warm) ─ + safety residue ─┘

    Input g and Ceiling c fold into one effective Ceiling c' = c / g on the raw input (clipping g·x
    at c is g times clipping x at c / g; PLAN.md Settled 108): the curve and the safety clip use c',
    and after them the gain is 1/c with Auto Gain on (−Ceiling − Input dB on the Input-scaled
    signal) or g with it off.

    One pre-allocated engine per factor and filter, every one padded to the same delay T; Live and
    Render and a factor change crossfade between engines after the incoming one has warmed up
    unheard; a mode switch crossfades two curves on the same history; a Filter change fades out,
    switches and fades in. The Ceiling and Input are smoothed at the host rate and delayed with the
    audio: c' to the curve by its engine's up path, c' to the safety clip and c and g to the gain
    after it by T. Below every knee
    at Off (Hard, Soft, Smooth) the output is the input delayed by T, bit for bit.
*/
class GalenaChain
{
public:
    GalenaChain();
    ~GalenaChain();

    /** Not real-time safe: builds the engines this rate allows that do not exist yet. */
    void prepare (double sampleRate, int maximumBlockSize, int numChannels);

    void reset() noexcept;

    /** Mono (one channel) or stereo (two), any block length, in place. */
    void process (float* const* channels, int numChannels, int numSamples, const ChainSettings&) noexcept;

    /** What the host is told: constant per filter and rate (PLAN.md, Latency). Not real-time safe on its first call. */
    static int latencySamples (OversamplingFilter, double sampleRate);

    /** Input's, Output's and the Ceiling's linear gain: exactly 1 at 0 dB, never 10^(0/20) computed. */
    static float gainFor (float db) noexcept;

    const ChainStatus& status() const noexcept { return chainStatus; }
    const ScopeFeed& feed() const noexcept { return scope; }

    /** Tests and GalenaMeasure: see SafetyClipProbe. */
    void setSafetyClipProbe (SafetyClipProbe* p) noexcept { probe = p; }

    static constexpr int maxChunk = 256;                // host samples per internal block
    static constexpr int historyLength = 128;           // host samples of input and Ceiling kept: T ≤ 94
    static constexpr double fadeSeconds = 0.02;         // Bypass, mode, Warm's blocker, engines, Delta, Auto Gain on/off
    static constexpr double latencyFadeSeconds = 0.01;  // a Filter change, each way
    static constexpr double ceilingSeconds = 0.02;      // the Ceiling's multiplicative smoother
    static constexpr double ceilingRoundSeconds = 0.001; // then a moving average, so its slope never steps
    static constexpr double outputPoleMs = 3.0;         // each of Output's two poles: 99 % of a step in 19.9 ms
    static constexpr float maxInput = 1000.0f;          // +60 dBFS: larger samples and ±inf are taken as this, NaN as 0

    /** The Ceiling's linear value for a dB value, on the Input-scaled signal. */
    static float ceilingFor (float db) noexcept;

    /** c' = c / g: the Ceiling on the raw input, what the curve and the safety clip compare against. */
    static float effectiveCeilingFor (float ceilingDb, float inputDb) noexcept;

    /** c / g, a float step down where the quotient's rounding would put g · c' over c (clip/NOTES.md, Input). */
    static float quotientCeiling (float c, float g) noexcept;

private:
    void decide (const ChainSettings&) noexcept;
    int untilNextEvent() const noexcept;
    void processChunk (float* const* io, int numChannels, int n, const ChainSettings&) noexcept;
    void prime (const ChainSettings&) noexcept;
    Engine& engineFor (OversamplingFilter, int factorIndex) noexcept;
    int requestedFactor (const ChainSettings&) const noexcept;
    void selectEngine (const ChainSettings&) noexcept;
    void promoteIncoming() noexcept;
    void shiftHistories (int n) noexcept;

    double sampleRate = 0.0;
    int channels = 2;
    bool prepared = false, primed = false;

    std::array<std::array<std::unique_ptr<Engine>, (size_t) numOversamplingFactors>, (size_t) numOversamplingFilters> engines;
    std::array<int, (size_t) numOversamplingFilters> latencies {};
    std::array<std::array<int, (size_t) numOversamplingFactors>, (size_t) numOversamplingFilters> warmUps {};

    Engine* active = nullptr;       // heard
    Engine* outgoing = nullptr;     // fading out after a switch
    Engine* incoming = nullptr;     // warming up, unheard, before it fades in
    int incomingWarm = 0, activeWarm = 0, deltaWarm = 0;
    Crossfade engineFade;           // towards `active`

    OversamplingFilter filter = OversamplingFilter::linear;     // the filter the audio runs with
    int latency = 0;
    Crossfade latencyLevel;

    Mode mode = Mode::soft, previousMode = Mode::soft;
    Crossfade modeFade, warmFade;
    float modeWeight = 1.0f;        // `mode`'s weight at the end of the last block

    bool deltaRunning = false;
    Crossfade deltaFade, autoGainFade, bypassFade;
    GainSmoother outputGain;
    Glide ceilingGlide, inputGlide;

    std::array<DcBlock, 2> blocker, deltaBlocker;

    // Histories: historyLength samples before the block, then the block.
    std::array<std::vector<float>, 2> input, dry;
    std::vector<float> ceilings, inputGains, clipCeilings;     // c, g and c' = c / g

    // Per block.
    clip::StageScratch scratch;
    std::array<std::vector<float>, 2> wet, wetOther, delta, deltaOther, before, after;
    std::vector<float> modeWeights, warmWeights, gains, deltaWeights, bypassWeights, levels, engineWeights;

    ScopeFeed scope;
    ChainStatus chainStatus;
    SafetyClipProbe* probe = nullptr;
};

} // namespace galena::dsp
