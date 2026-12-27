#pragma once

#include "dsp/link/Layout.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace calcite::link
{

/** A live Tap as Switch lists it. */
struct TapInfo
{
    std::uint64_t linkId = 0;
    std::string name;
    bool sameProcess = false;
    int slot = 0;            // its place in the segment, the same while it lives, whatever its link ID
    bool hasPlayed = false;  // it has sent a block
};

/** Every live Tap with a link ID, in slot order. Message thread. */
std::vector<TapInfo> listTaps();

/** What one read found. */
struct ReadResult
{
    int found = 0;            // frames the ring held for these positions
    bool linked = false;      // a live slot holds the chosen Tap
    bool rateMismatch = false;
    bool tapBehind = false;   // the Tap runs but had not reached some of these positions yet (dsp/NOTES.md, Tap late)
};

/**
    Switch's reader of one Tap (dsp/NOTES.md, Reading). choose() is the message thread's; read() the
    audio thread's, which finds the Tap's slot by its link ID at every block.
*/
class SwitchEndpoint
{
public:
    /** Allocates the copy of what the Tap has sent ahead (dsp/NOTES.md, Loops as long as the ring). Not while read() runs. */
    void prepare (double sampleRate);

    /** The Tap to read, by link ID; 0 for none (also for a Tap whose process is gone). */
    void choose (std::uint64_t linkId) noexcept { chosen.store (linkId, std::memory_order_release); }
    std::uint64_t chosenLinkId() const noexcept { return chosen.load (std::memory_order_acquire); }

    /** Reads numSamples frames of the Tap with that link ID, for the timeline position (transport
        playing) or in stream order, into left and right; silence where the ring holds nothing for
        them. The caller passes the chosen ID, or the one it is still fading out. */
    ReadResult read (std::uint64_t linkId, float* left, float* right, int numSamples, std::optional<std::int64_t> timelinePosition, double sampleRate) noexcept;

    /** The steady clock of that Tap's last block, 0 for none. Any thread. */
    static std::int64_t lastTapWriteNs (std::uint64_t linkId) noexcept;

    /** Asks that Tap to report this latency too; to be repeated a few times a second while it holds
        (dsp/NOTES.md, A host that runs a track ahead by its latency). Any thread. */
    static void requestDelay (std::uint64_t linkId, int samples) noexcept;

private:
    std::atomic<std::uint64_t> chosen { 0 };

    std::uint64_t streamLinkId = 0;
    std::uint32_t streamEpoch = 0;
    std::int64_t cursor = 0;
    bool cursorValid = false;

    /** Frames read before their turn, for a Tap that overwrites them in the ring before it: one contiguous stretch. */
    struct Ahead
    {
        std::vector<float> left, right;     // by position modulo their length, a power of two
        std::int64_t from = 0, until = 0;   // the stretch held, but no more than the length back from its end
        std::int64_t next = 0;              // where the next read goes on unless the play position jumped
        std::uint64_t linkId = 0;
        std::uint32_t epoch = 0;

        std::int64_t size() const noexcept { return static_cast<std::int64_t> (left.size()); }
        size_t index (std::int64_t position) const noexcept { return static_cast<size_t> (position & (size() - 1)); }
        bool holds (std::int64_t position) const noexcept { return position >= from && position < until && until - position <= size(); }
    };
    void readAhead (const Slot&, std::int64_t position, int numSamples) noexcept;

    Ahead ahead;
};

} // namespace calcite::link
