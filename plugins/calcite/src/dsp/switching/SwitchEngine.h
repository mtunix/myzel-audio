#pragma once

#include "dsp/link/SwitchEndpoint.h"
#include "dsp/loudness/LoudnessMeter.h"

#include <atomic>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace calcite::switching
{

struct Settings
{
    bool listen = false;     // Reference
    bool match = true;
    float trimDb = 0.0f;
    bool bypass = false;
    bool offline = false;    // the host renders: the mix passes (PLAN.md, Render safety)
    std::optional<std::int64_t> position; // the playhead, while the transport plays
    int delay = 0;           // Any track: the mix and the reference this many samples late (PLAN.md, Placement)
};

/** What the audio thread last saw, for the status line and the read-outs. */
struct Readouts
{
    std::atomic<float> mixLufs { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<float> refLufs { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<float> matchDb { 0.0f };        // the match as tracked, applied or not (Match off still shows it)
    std::atomic<bool> linked { false };
    std::atomic<bool> rateMismatch { false };
    std::atomic<bool> rendering { false };
    std::atomic<std::int64_t> lastFoundNs { 0 };  // steady clock of the last block that found reference samples
    std::atomic<std::int64_t> lastBehindNs { 0 }; // … and of the last one that ran ahead of a running Tap
    std::atomic<std::uint64_t> playingLinkId { 0 };
};

/**
    Switch's signal path (dsp/NOTES.md, Switch): the reference read from its Tap, both loudness
    meters, the match gain and Trim, a short fade when the Tap changes, and the 20 ms equal-power
    crossfade between mix and reference. On Mix, settled, the input is left untouched.
*/
class SwitchEngine
{
public:
    /** maximumDelay: the largest Settings::delay to come (Any track's), allocated here. */
    void prepare (double sampleRate, int maximumBlockSize, int numChannels, int maximumDelay = 0);
    void reset();

    /** The Tap to play, by link ID (0 for none). Any thread; picked up at the next block. */
    void choose (std::uint64_t linkId) noexcept { endpoint.choose (linkId); }
    std::uint64_t chosenLinkId() const noexcept { return endpoint.chosenLinkId(); }

    void process (float* const* channels, int numChannels, int numSamples, const Settings& settings) noexcept;

    const Readouts& readouts() const noexcept { return published; }

    static constexpr double crossfadeSeconds = 0.02;
    static constexpr double sourceFadeSeconds = 0.01;
    static constexpr double matchWindowSeconds = 30.0;
    static constexpr double matchTimeConstant = 0.5;   // 98 % of a change in 2 s
    static constexpr float matchMinDb = -24.0f, matchMaxDb = 6.0f;
    static constexpr double behindSeconds = 0.25;

private:
    void processChunk (float* const* channels, int numChannels, int numSamples, const Settings& settings) noexcept;
    void updateMatch (int numSamples, bool snap) noexcept;
    void delayMix (float* const* channels, int numChannels, int numSamples) noexcept;
    void applyDelayFade (float* const* channels, int numChannels, int numSamples, float target) noexcept;

    double rate = 48000.0;
    int maxBlock = 0;
    link::SwitchEndpoint endpoint;
    loudness::LoudnessMeter mixMeter, refMeter;
    std::vector<float> refLeft, refRight;

    std::uint64_t playing = 0;      // the Tap being read; trails the chosen one by the source fade
    float sourceFade = 1.0f;        // 0 … 1, linear; the gain follows it on a raised cosine
    float sourceStep = 0.0f;

    float crossfade = 0.0f;         // 0 mix … 1 reference, linear; the angle follows it on a raised cosine
    float crossfadeStep = 0.0f;

    std::optional<float> matchDb;    // the smoothed match, updated once a block
    float blockStartMatchDb = 0.0f;  // where the last block's line ended
    float matchWeight = 1.0f;        // Match off … on, linear; the gain follows it on a raised cosine

    int behindSamples = 0;            // how long every block has found its Tap behind
    int behindThreshold = 0;          // … before the status says Tap late (dsp/NOTES.md, Tap late)

    std::vector<float> delayLine[2];  // the mix's last samples, always written, so a new delay has its history
    int delayWrite = 0;
    int delay = -1;                   // in use; -1 before the first block, which takes its delay at once
    float delayGain = 1.0f;           // dips to 0 and back when the delay changes, linear; the gain follows it on a raised cosine

    float trimGain = 1.0f, trimStart = 1.0f, trimTarget = 1.0f;
    int trimRampLeft = 0, trimRampLength = 0;

    Readouts published;
};

} // namespace calcite::switching
