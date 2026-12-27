#pragma once

#include "dsp/edit/Render.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace spinel::play
{

/** What the audio thread plays from: every region's joins in samples of the song, and its levels to
    recognise the double by. Made by a worker, never changed afterwards. */
struct LivePlan
{
    struct Stretch
    {
        std::int64_t start = 0;                 // song position of frame 0
        std::vector<std::uint8_t> levels;       // dBFS + 100 every 5 ms
    };

    int latency = 0;
    edit::Plan splices;
    std::vector<Stretch> stretches;
};

/**
    A double's audio path (NOTES.md): a delay of the plan's latency that reads a little ahead or behind
    where the plan says so. Plays the input unshifted, equally delayed, wherever there is no plan, what
    the plan needs was not played (just after a start, a jump or a loop's end), or the double is no
    longer the recording that was learned.
*/
class Player
{
public:
    Player() = default;
    ~Player();
    Player (const Player&) = delete;
    Player& operator= (const Player&) = delete;

    /** Allocates for the largest latency (samples) and drops the plan for an empty one of `latency`. */
    void prepare (double sampleRate, int numChannels, int largestLatency, int latency);
    /** Silence in the past, as after prepare(), but keeps the plan. */
    void reset() noexcept;

    /** Hands over a new plan. One thread at a time; the audio thread crossfades to it. */
    void publish (std::unique_ptr<LivePlan> plan);
    /** Frees the plan the audio thread is done with; until then the next one waits. The publishing thread, often. */
    void collect() { delete outgoing.exchange (nullptr, std::memory_order_acq_rel); }

    /** One block in place; the song position while the transport plays. Audio thread. */
    void process (float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position, bool bypassed) noexcept;

    /** The double sounds unlike what was learned here. Any thread. */
    bool hasChanged() const noexcept { return changedNow.load (std::memory_order_relaxed); }
    /** The shift playing now, in samples: how late the double is being corrected for. Any thread. */
    int currentShift() const noexcept { return shiftNow.load (std::memory_order_relaxed); }

private:
    /** Input that came in one piece, song and stream running together. */
    struct Run
    {
        std::int64_t streamStart = 0, streamEnd = 0, song = 0;
        bool playing = false;
    };

    struct Reading
    {
        std::int64_t before = 0, after = 0;     // stream positions
        edit::FadeGains gains {};
        bool aligned = false;                   // the plan can be followed here
        int shift = 0;
    };

    void startRun (std::int64_t song, bool playing) noexcept;
    const Run* runAt (std::int64_t stream) const noexcept;
    Reading readingAt (const LivePlan& plan, std::int64_t stream, std::size_t& hint) const noexcept;
    void compareWithLearned (const float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position) noexcept;
    bool changedAt (std::int64_t stream) const noexcept;

    double sampleRate = 48000.0;
    std::vector<std::vector<float>> history;
    std::int64_t mask = 0, stream = 0;

    std::array<Run, 16> runs {};
    int newestRun = 0;

    std::atomic<LivePlan*> incoming { nullptr }, outgoing { nullptr };
    LivePlan* plan = nullptr;
    LivePlan* previous = nullptr;               // fading out
    std::size_t planHint = 0, previousHint = 0;
    float planMix = 1.0f;                       // from `previous` (0) to `plan` (1)
    float followMix = 0.0f, previousFollowMix = 0.0f;   // unshifted (0) to the plan (1), for each
    float followStep = 0.0f, planStep = 0.0f;

    // The comparison: energy per hop of the current stretch's frames, and what it says, per 5 ms of stream.
    const LivePlan::Stretch* stretch = nullptr;
    std::int64_t frame = 0, frameEnd = 0;
    double energy = 0.0, previousEnergy = 0.0;
    int energySamples = 0, previousEnergySamples = 0;
    float gain = 0.0f, mismatch = 0.0f;
    bool gainKnown = false, changed = false;
    std::vector<std::uint8_t> changedFlags;
    int flagHop = 240;

    std::atomic<bool> changedNow { false };
    std::atomic<int> shiftNow { 0 };
};

} // namespace spinel::play
