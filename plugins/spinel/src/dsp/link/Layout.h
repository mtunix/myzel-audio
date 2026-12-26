#pragma once

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

namespace spinel::link
{

/**
    The shared segment every Spinel of one user maps (NOTES.md, The segment). Plain data and lock-free
    atomics only; zero-filled memory is its empty state.
*/
inline constexpr int numLeads = 16;
inline constexpr int numDoubles = 64;
inline constexpr int ringBits = 18;
inline constexpr std::int64_t ringFrames = std::int64_t { 1 } << ringBits;
inline constexpr int nameBytes = 128;

/** Bumped with any change below; part of the segment's name, so two layouts never share one. */
inline constexpr int layoutVersion = 2;

enum class SlotState : std::uint64_t { free = 0, claiming = 1, active = 2 };

/** Who holds a slot: state and process ID in one word, so a claim compares both at once. */
struct Owner
{
    std::atomic<std::uint64_t> claim;
    std::atomic<std::uint64_t> start;       // the process's start time, 0 if unknown
};

struct Name
{
    std::atomic<std::uint32_t> sequence;    // seqlock: odd while written
    char text[nameBytes];                   // UTF-8, zero-terminated
};

/** Mono audio by song position. A frame's tag says whose and which position it is, so a reader never
    takes another take's audio for the one it asks for. */
struct Ring
{
    std::atomic<std::uint64_t> tags[ringFrames];
    std::atomic<float> data[ringFrames];

    static std::uint64_t tagFor (std::uint32_t epoch, std::int64_t position) noexcept
    {
        return (std::uint64_t { epoch & 0xffffu } << 48) | (static_cast<std::uint64_t> (position) & 0xffffffffffffull);
    }

    void write (std::uint32_t epoch, std::int64_t position, float value) noexcept
    {
        const auto i = position & (ringFrames - 1);
        tags[i].store (0, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        data[i].store (value, std::memory_order_relaxed);
        tags[i].store (tagFor (epoch, position), std::memory_order_release);
    }

    bool read (std::uint32_t epoch, std::int64_t position, float& value) const noexcept
    {
        const auto i = position & (ringFrames - 1);
        const auto want = tagFor (epoch, position);
        if (tags[i].load (std::memory_order_acquire) != want)
            return false;
        value = data[i].load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        return tags[i].load (std::memory_order_relaxed) == want;
    }
};

struct LeadSlot
{
    Owner owner;
    std::atomic<std::uint64_t> linkId;
    std::atomic<std::uint64_t> rateBits;    // its sample rate, a double's bits; 0 before prepareToPlay
    std::atomic<std::int64_t> lastWriteNs;  // steady clock of its last block while the song played
    std::atomic<std::uint32_t> epoch;       // audio of another epoch is stale; never 0 in its low 16 bits
    std::atomic<std::uint32_t> learnCount;  // Learn all pressed: bumped, with learnWanted set first
    std::atomic<std::uint32_t> learnWanted; // 1 start, 0 stop
    Name name;
    alignas (64) Ring ring;
};

/**
    A lead's wish for one double's Tightness, as the one word it travels in: never read half-written, and it names
    who asks whom, so a double ignores what was meant for the slot's last owner or comes from a lead it does not
    follow (NOTES.md, Asking for a Tightness).
*/
struct TightnessRequest
{
    std::uint32_t address = 0;
    std::uint16_t count = 0;    // 15 bits: tells a request from the same one before it
    bool held = false;          // the lead's gesture goes on
    float percent = 0.0f;       // in tenths, the parameter's own step

    static std::uint32_t addressFor (std::uint64_t doubleId, std::uint64_t leadId) noexcept
    {
        const auto mixed = (doubleId ^ std::rotl (leadId * 0x9e3779b97f4a7c15ull, 31)) * 0xbf58476d1ce4e5b9ull;
        return static_cast<std::uint32_t> (mixed >> 32);
    }

    /** Never 0, which is no request. */
    std::uint64_t pack() const noexcept
    {
        const auto tenths = static_cast<std::uint64_t> (std::lround (std::fmin (std::fmax (percent, 0.0f), 100.0f) * 10.0f));
        return (std::uint64_t { address } << 32) | (std::uint64_t { count & 0x7fffu } << 17) | (std::uint64_t { held } << 16) | (tenths + 1);
    }
    static TightnessRequest unpack (std::uint64_t word) noexcept
    {
        return { static_cast<std::uint32_t> (word >> 32), static_cast<std::uint16_t> ((word >> 17) & 0x7fffu), ((word >> 16) & 1u) != 0,
                 static_cast<float> ((word & 0xffffu) - 1) / 10.0f };
    }
};

struct DoubleSlot
{
    Owner owner;
    std::atomic<std::uint64_t> id;          // random, of this owner alone; 0 while the slot changes hands
    std::atomic<std::uint64_t> leadId;      // the lead it follows, 0 for none
    std::atomic<std::uint32_t> status;      // learn::Status
    std::atomic<std::uint32_t> toCheck;     // matches the user should listen to
    std::atomic<float> tightness;           // percent
    std::atomic<std::uint64_t> asked;       // a lead's TightnessRequest, 0 for none
    std::atomic<std::uint64_t> answered;    // the last one the double has dealt with, set after tightness
    Name name;
};

struct Segment
{
    std::atomic<std::uint64_t> magic;
    DoubleSlot doubles[numDoubles];
    LeadSlot leads[numLeads];
};

inline constexpr std::uint64_t segmentMagic = 0x4d797a6c53706e31ull; // "MyzlSpn1"

static_assert (std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free,
               "the segment is shared between processes: its atomics must be lock-free");

} // namespace spinel::link
