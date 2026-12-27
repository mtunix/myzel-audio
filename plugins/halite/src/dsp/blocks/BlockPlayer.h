#pragma once

#include "common/dsp/Fades.h"
#include "dsp/blocks/Blocks.h"
#include "dsp/detector/Detector.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace halite::dsp::blocks
{

using myzel::dsp::Crossfade;
using myzel::dsp::GainSmoother;

/** What the audio thread plays from, made from a Song on the message thread and never changed afterwards. */
struct Plan
{
    std::vector<Block> blocks;
    std::vector<Stretch> stretches;
    Detection detection = Detection::voice;     // the unit the blocks' levels are in
    Options options;
};

/**
    Rewrites the Ess reductions of the detector's hops with the blocks' (NOTES.md, Where it acts). Off, or with
    nothing to play, it leaves every frame as it is.
*/
class BlockPlayer
{
public:
    BlockPlayer() = default;
    ~BlockPlayer();
    BlockPlayer (const BlockPlayer&) = delete;
    BlockPlayer& operator= (const BlockPlayer&) = delete;

    /** Not real-time safe. The plan stays. */
    void prepare (double sampleRate);

    /** One thread at a time (the message thread): hands over a plan; the audio thread crossfades to it. */
    void publish (std::unique_ptr<Plan>);
    /** The publishing thread, often: frees the plan the audio thread is done with; until then the next one waits. */
    void collect();

    /** Audio thread: the analysis starts at a new place (a transport start, a jump, a reset). The scan is trusted again. */
    void restart() noexcept;

    /** Audio thread, before a block (and before its restart(), if it has one): takes a waiting plan, and the block's settings. */
    void beginBlock (bool on, bool playing, const DetectorSettings&) noexcept;

    /** Audio thread: the input as it comes in, from song position `position` on, for the comparison with the scan. */
    void input (const float* const* channels, int numChannels, int numSamples, std::int64_t position) noexcept;

    /** Audio thread: one detector hop; `renderDelay` samples lie between the hop's end and the audio its value reaches (HaliteChain::renderDelay). */
    void hop (DetectorFrame&, int renderDelay) noexcept;

    /** Any thread: the blocks play here (0 the live detector … 1 the blocks). */
    float following() const noexcept { return followNow.load (std::memory_order_relaxed); }
    /** Any thread: the last plan published has not reached the audio thread yet; hasChanged() still speaks of the one before. */
    bool isWaiting() const noexcept { return incoming.load (std::memory_order_acquire) != nullptr; }
    /** Any thread: the audio at the playhead is not what was scanned. */
    bool hasChanged() const noexcept { return changedNow.load (std::memory_order_relaxed); }

private:
    /** A plan as the audio thread reads it: what it would otherwise have to work out itself. */
    struct Ready
    {
        struct Known
        {
            std::uint64_t fingerprint = 0;      // of its place and columns: the same audio in another plan
            float tellingDb = 0.0f;             // a column under this says nothing about the audio
        };

        Plan plan;
        std::vector<Known> known;               // one per stretch
    };

    /** A block near the playhead: its depth, smoothed while Threshold or Range move. */
    struct Active
    {
        std::ptrdiff_t block = -1;
        bool used = false;
        GainSmoother depth;
    };

    /** One plan and the state of playing it. */
    struct Way
    {
        Ready* ready = nullptr;
        std::array<Active, 4> active;           // fades never reach past a neighbour: at most two at once
    };

    /** What a way makes of one hop: how far the blocks replace the live detector, and their depth. */
    struct Cut
    {
        double share = 0.0, depth = 0.0;
    };

    /** A finished 5 ms column of the input. */
    struct Heard
    {
        std::int64_t column = 0, end = 0;       // end: the song position after its last sample
        float peakDb = 0.0f;
    };

    static constexpr int compareColumns = 64;
    static constexpr std::size_t heardSlots = 64;

    Cut cutAt (Way&, double sample) noexcept;
    void retire() noexcept;
    void takePlan() noexcept;
    void forgetComparison() noexcept;
    void compareUpTo (std::int64_t position) noexcept;
    void compare (const Heard&) noexcept;
    std::int64_t firstSampleOf (std::int64_t column) const noexcept;

    double sampleRate = 48000.0, hopRate = 1500.0;

    std::atomic<Ready*> incoming { nullptr }, outgoing { nullptr };
    std::atomic<float> followNow { 0.0f };
    std::atomic<bool> changedNow { false };

    // The audio thread's own.
    Way way, wayBefore;
    bool planFading = false;
    Crossfade planFade;                         // from wayBefore to way
    Crossfade presence;                         // from the live detector to the blocks
    bool onNow = false, playingNow = false;
    float thresholdDb = 0.0f, thresholdAbsDb = 0.0f, rangeDb = 0.0f;

    std::array<Heard, heardSlots> heard;        // columns a chunk finished, until the hop they end in is read
    std::size_t heardFirst = 0, heardCount = 0;
    std::int64_t nextInput = 0, column = 0, columnEnd = 0;
    float columnPeak = 0.0f;
    bool listening = false, columnWhole = false;

    std::ptrdiff_t stretch = -1;                // of way's plan: the one the comparison is in
    std::array<float, compareColumns> differences {};
    int numDifferences = 0, nextDifference = 0;
    float gainDb = 0.0f;                        // the input over the scan
    bool changed = false;
};

} // namespace halite::dsp::blocks
