#pragma once

#include "dsp/link/SwitchEndpoint.h"
#include "dsp/loudness/LoudnessMeter.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace calcite::switching
{

/** Reference slots beside Mix, at most one per Tap the segment holds (PLAN.md, Calcite Switch; issue #63). */
inline constexpr int numReferences = link::numSlots;

struct Settings
{
    bool listen = false;     // a reference, the one `reference` names
    int reference = 0;       // 0 … numReferences − 1
    bool match = true;
    std::array<float, numReferences> trimDb {};
    bool bypass = false;
    bool offline = false;    // the host renders: the mix passes (PLAN.md, Render safety)
    std::optional<std::int64_t> position; // the playhead, while the transport plays
    int delay = 0;           // Any track: the mix and the reference this many samples late (PLAN.md, Placement)
};

/** One reference slot as the audio thread last saw it. */
struct ReferenceReadouts
{
    std::atomic<float> lufs { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<float> matchDb { std::numeric_limits<float>::quiet_NaN() }; // the match as tracked, applied or not; NaN until measured
    std::atomic<bool> linked { false };
    std::atomic<bool> rateMismatch { false };
    std::atomic<std::int64_t> lastFoundNs { 0 };  // steady clock of the last block that found reference samples
    std::atomic<std::int64_t> lastBehindNs { 0 }; // … and of the last one that ran ahead of a running Tap
    std::atomic<std::uint64_t> playingLinkId { 0 };
};

/** What the audio thread last saw, for the status line and the read-outs. */
struct Readouts
{
    std::atomic<float> mixLufs { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<bool> rendering { false };
    std::array<ReferenceReadouts, numReferences> references;
};

/**
    Switch's signal path (dsp/NOTES.md, Switch): every slot's reference read from its Tap and
    metered, whichever is heard, each with its own match gain and Trim and a short fade when its Tap
    changes, and the 20 ms equal-power crossfade between any two of Mix and the slots. On Mix,
    settled, the input is left untouched.
*/
class SwitchEngine
{
public:
    /** maximumDelay: the largest Settings::delay to come (Any track's), allocated here. */
    void prepare (double sampleRate, int maximumBlockSize, int numChannels, int maximumDelay = 0);
    void reset();

    /** The Tap a slot plays, by link ID (0 for none). Any thread; picked up at the next block. */
    void choose (int reference, std::uint64_t linkId) noexcept { slots[(size_t) reference].endpoint.choose (linkId); }
    std::uint64_t chosenLinkId (int reference) const noexcept { return slots[(size_t) reference].endpoint.chosenLinkId(); }

    void process (float* const* channels, int numChannels, int numSamples, const Settings& settings) noexcept;

    const Readouts& readouts() const noexcept { return published; }

    static constexpr double crossfadeSeconds = 0.02;
    static constexpr double sourceFadeSeconds = 0.01;
    static constexpr double matchWindowSeconds = 30.0;
    static constexpr double matchTimeConstant = 0.5;   // 98 % of a change in 2 s
    static constexpr float matchMinDb = -24.0f, matchMaxDb = 6.0f;
    static constexpr double behindSeconds = 0.25;

private:
    struct Slot
    {
        link::SwitchEndpoint endpoint;
        loudness::LoudnessMeter meter;
        std::vector<float> left, right;

        std::uint64_t playing = 0;      // the Tap being read; trails the chosen one by the source fade
        float sourceFade = 1.0f;        // 0 … 1, linear; the gain follows it on a raised cosine
        float level = 0.0f;             // 0 … 1 heard, linear; the gain follows it on a raised cosine

        std::optional<float> matchDb;   // the smoothed match, updated once a block
        float blockStartMatchDb = 0.0f; // where the last block's line ended

        float trimGain = 1.0f, trimStart = 1.0f, trimTarget = 1.0f;
        int trimRampLeft = 0, trimRampLength = 0;

        int behindSamples = 0;          // how long every block has found its Tap behind
    };

    void processChunk (float* const* channels, int numChannels, int numSamples, const Settings& settings) noexcept;
    void readSlot (Slot&, ReferenceReadouts&, int numChannels, int n, bool inaudible) noexcept;
    void updateMatch (Slot&, std::optional<double> mix, int numSamples, bool snap) noexcept;
    void delayPositions (std::optional<std::int64_t> position, int numSamples) noexcept;
    void delayMix (float* const* channels, int numChannels, int numSamples) noexcept;
    void applyDelayFade (float* const* channels, int numChannels, int numSamples, float target) noexcept;

    double rate = 48000.0;
    int maxBlock = 0;
    loudness::LoudnessMeter mixMeter;
    std::array<Slot, numReferences> slots;

    float mixLevel = 1.0f;          // 0 … 1 heard, linear; the gain follows it on a raised cosine
    int fadeTarget = -1;            // what the crossfade runs to (-1 Mix); a new choice waits until it lands
    float crossfadeStep = 0.0f;
    float sourceStep = 0.0f;
    float matchWeight = 1.0f;       // Match off … on, linear; the gain follows it on a raised cosine

    int behindThreshold = 0;          // … before the status says Tap late (dsp/NOTES.md, Tap late)

    std::vector<float> delayLine[2];  // the mix's last samples, always written, so a new delay has its history
    std::vector<std::int64_t> positionLine;   // each of those samples' play position, `stopped` without one
    int delayWrite = 0;                       // both lines'
    int delay = -1;                   // in use; -1 before the first block, which takes its delay at once
    float delayGain = 1.0f;           // dips to 0 and back when the delay changes, linear; the gain follows it on a raised cosine

    /** Samples of this block whose reference is read in one go: from a position on, or in stream order. */
    struct ReadRun
    {
        std::optional<std::int64_t> position;
        int length = 0;
    };
    static constexpr auto stopped = std::numeric_limits<std::int64_t>::min();
    std::vector<ReadRun> runs;
    int numRuns = 0;

    Readouts published;
};

} // namespace calcite::switching
