#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace calcite::link
{

/**
    The shared segment every Tap and Switch of one user maps (dsp/NOTES.md, The segment). Plain
    data and lock-free atomics only: it is mapped by processes that may run other builds of the same
    layout, and zero-filled memory is its empty state.
*/
inline constexpr int numSlots = 16;
inline constexpr int ringBits = 18;
inline constexpr std::int64_t ringFrames = std::int64_t { 1 } << ringBits;
inline constexpr int nameBytes = 256;

/** Bumped with any change below; part of the segment's name, so two layouts never share one. */
inline constexpr int layoutVersion = 4;

enum class SlotState : std::uint64_t { free = 0, claiming = 1, active = 2 };

/** The slot's state and its owner's process ID in one word, so a claim compares both at once. */
inline std::uint64_t packClaim (SlotState state, std::uint64_t processId) noexcept
{
    return (processId << 2) | static_cast<std::uint64_t> (state);
}

inline SlotState stateOf (std::uint64_t claim) noexcept { return static_cast<SlotState> (claim & 3u); }
inline std::uint64_t ownerOf (std::uint64_t claim) noexcept { return claim >> 2; }

struct Slot
{
    std::atomic<std::uint64_t> claim;      // packClaim (state, owner)
    std::atomic<std::uint64_t> ownerStart; // the owner process's start time (processStartTime), 0 if unknown
    std::atomic<std::uint32_t> epoch;      // bumped at every claim and prepare: ring data of another epoch is stale
    std::atomic<std::uint64_t> linkId;     // the Tap's link ID as a number
    std::atomic<std::uint64_t> rateBits;   // the Tap's sample rate, a double's bits; 0 before prepareToPlay
    std::atomic<std::int64_t> freeHead;    // stream-order samples written so far (dsp/NOTES.md, Stopped)
    std::atomic<std::int64_t> lastWriteNs; // steady clock of the Tap's last block
    std::atomic<std::int64_t> lastReadNs;  // steady clock of any Switch's last read
    std::atomic<std::uint32_t> nameSeq;    // seqlock over name: odd while written
    char name[nameBytes];                  // UTF-8, zero-terminated
    std::atomic<std::uint64_t> delayRequest; // packDelayRequest; in what was padding, so older builds of the layout still fit

    alignas (64) std::atomic<std::uint64_t> tags[ringFrames]; // per frame, see makeTag
    float data[ringFrames][2];
};

static_assert (offsetof (Slot, tags) == 384, "a field moved: older builds of this layout would read another one");

/** What a Switch on Any track asks of its Tap: to report this many samples of latency. The time of asking keeps it alive. */
inline constexpr int delayRequestBits = 24;

inline std::uint64_t packDelayRequest (std::int64_t nowNs, int samples) noexcept
{
    return (static_cast<std::uint64_t> (nowNs / 1'000'000) << delayRequestBits) | static_cast<std::uint64_t> (samples);
}

inline int requestedDelay (std::uint64_t request) noexcept { return static_cast<int> (request & ((1u << delayRequestBits) - 1)); }
inline std::int64_t requestedAtMs (std::uint64_t request) noexcept { return static_cast<std::int64_t> (request >> delayRequestBits); }

struct Segment
{
    std::atomic<std::uint64_t> magic;
    Slot slots[numSlots];
};

inline constexpr std::uint64_t segmentMagic = 0x4d797a6c436c6331ull; // "MyzlClc1"

static_assert (std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<std::int64_t>::is_always_lock_free
                   && std::atomic<std::uint32_t>::is_always_lock_free,
               "the segment is shared between processes: its atomics must be lock-free");

/** Timeline positions and stream counts share the ring; the mode bit keeps them apart. */
enum class Clock : std::uint64_t { timeline = 0, stream = 1 };

/**
    A frame's tag: 16 bits of epoch (never 0, so a zeroed tag matches nothing), the clock, 25 bits of
    write generation and the position's bits 18 to 39 (its low 18 are the frame's index in the ring).
    Two positions 2^40 samples apart (66 days at 192 kHz) alias. The generation changes with every
    block Tap writes, so a frame rewritten while a Switch reads it never shows the same tag on both
    sides of the read (dsp/NOTES.md, The ring).
*/
inline constexpr int tagPositionBits = 40;
inline constexpr int tagGenerationShift = tagPositionBits - ringBits;
inline constexpr std::uint64_t tagGenerationMask = ((std::uint64_t { 1 } << 25) - 1) << tagGenerationShift;
inline constexpr std::uint64_t tagPositionMask = (std::uint64_t { 1 } << tagGenerationShift) - 1;

inline std::uint64_t makeTag (std::uint32_t epoch, Clock clock, std::int64_t position, std::uint32_t generation = 0) noexcept
{
    return (std::uint64_t { epoch & 0xffffu } << 48) | (static_cast<std::uint64_t> (clock) << 47)
         | ((std::uint64_t { generation } << tagGenerationShift) & tagGenerationMask)
         | ((static_cast<std::uint64_t> (position) >> ringBits) & tagPositionMask);
}

/** The position a tag stands for, from the frame's index in the ring and the tag's high bits. */
inline std::int64_t tagPosition (std::uint64_t tag, std::int64_t index) noexcept
{
    return static_cast<std::int64_t> (((tag & tagPositionMask) << ringBits) | static_cast<std::uint64_t> (index));
}

/** The epoch's low 16 bits as tags carry them, skipping 0. */
inline std::uint32_t nextEpoch (std::uint32_t epoch) noexcept
{
    auto next = epoch + 1;
    if ((next & 0xffffu) == 0)
        ++next;
    return next;
}

inline std::int64_t ringIndex (std::int64_t position) noexcept
{
    return position & (ringFrames - 1);
}

} // namespace calcite::link
