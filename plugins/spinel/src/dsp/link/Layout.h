#pragma once

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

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
inline constexpr int layoutVersion = 3;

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

/** Mono audio by song position. A frame's tag says whose it is, which position and when it was written, so a reader
    never takes another take's audio for the one it asks for (NOTES.md, The ring's tags). */
struct Ring
{
    std::atomic<std::uint64_t> tags[ringFrames];
    std::atomic<float> data[ringFrames];

    /** The steady clock in quarters of a second, near enough; comes round after five hours. */
    using Tick = std::uint16_t;
    static Tick tickFor (std::int64_t ns) noexcept { return static_cast<Tick> (static_cast<std::uint64_t> (ns) >> tickBits); }
    static constexpr int tickBits = 28;

    static std::uint64_t tagFor (std::uint32_t epoch, std::int64_t position) noexcept
    {
        return (std::uint64_t { epoch & epochMask } << 52) | (static_cast<std::uint64_t> (position) & 0xfffffffffull);
    }
    static constexpr std::uint32_t epochMask = 0xfff;

    void write (std::uint32_t epoch, Tick now, std::int64_t position, float value) noexcept
    {
        const auto i = position & (ringFrames - 1);
        tags[i].store (0, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        data[i].store (value, std::memory_order_relaxed);
        tags[i].store (tagFor (epoch, position) | (std::uint64_t { now } << 36), std::memory_order_release);
    }

    /** False if the frame is not there, or was written before `notBefore`. */
    bool read (std::uint32_t epoch, std::int64_t position, float& value, std::optional<Tick> notBefore = {}) const noexcept
    {
        const auto i = position & (ringFrames - 1);
        const auto tag = tags[i].load (std::memory_order_acquire);
        if ((tag & ~tickMask) != tagFor (epoch, position) || (notBefore && static_cast<std::int16_t> (tickOf (tag) - *notBefore) < 0))
            return false;
        value = data[i].load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        return tags[i].load (std::memory_order_relaxed) == tag;
    }

    std::optional<Tick> writtenAt (std::uint32_t epoch, std::int64_t position) const noexcept
    {
        const auto tag = tags[position & (ringFrames - 1)].load (std::memory_order_acquire);
        return (tag & ~tickMask) == tagFor (epoch, position) ? std::optional (tickOf (tag)) : std::nullopt;
    }

private:
    static constexpr std::uint64_t tickMask = 0xffffull << 36;
    static Tick tickOf (std::uint64_t tag) noexcept { return static_cast<Tick> (tag >> 36); }
};

struct LeadSlot
{
    Owner owner;
    std::atomic<std::uint64_t> linkId;
    std::atomic<std::uint64_t> rateBits;    // its sample rate, a double's bits; 0 before prepareToPlay
    std::atomic<std::int64_t> lastWriteNs;  // steady clock of its last block while the song played
    std::atomic<std::uint32_t> epoch;       // audio of another epoch is stale; never 0 in its low 12 bits
    std::atomic<std::uint32_t> learnCount;  // Learn all pressed: bumped, with learnWanted set first
    std::atomic<std::uint32_t> learnWanted; // 1 start, 0 stop
    std::atomic<std::uint32_t> bypassed;    // its doubles play as recorded
    std::atomic<std::uint64_t> handOver;    // a double that wants to be the lead in its place: a random word, 0 for none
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

/** Parts of the song in one word: from the first one's start to the last one's end, and how many. 0 is none. */
struct Parts
{
    double from = 0.0, to = 0.0;    // seconds, kept in tenths
    int count = 0;

    std::uint64_t pack() const noexcept
    {
        const auto tenths = [] (double s) { return static_cast<std::uint64_t> (std::fmin (std::fmax (s * 10.0 + 0.5, 0.0), 0xffffff)); };
        return count <= 0 ? 0 : (tenths (from) << 40) | (tenths (to) << 16) | static_cast<std::uint64_t> (count < 0xffff ? count : 0xffff);
    }
    static Parts unpack (std::uint64_t word) noexcept
    {
        return { static_cast<double> (word >> 40) / 10.0, static_cast<double> ((word >> 16) & 0xffffff) / 10.0, static_cast<int> (word & 0xffff) };
    }
};

enum DoubleFlags : std::uint32_t
{
    playsAsRecorded = 1,    // bypassed, here or by the lead
    hearsNoLead = 2,        // while it listens
    hearsNoDouble = 4
};

struct DoubleSlot
{
    Owner owner;
    std::atomic<std::uint64_t> id;          // random, of this owner alone; 0 while the slot changes hands
    std::atomic<std::uint64_t> leadId;      // the lead it follows, 0 for none
    std::atomic<std::uint32_t> status;      // learn::Status
    std::atomic<std::uint32_t> toCheck;     // matches the user should listen to
    std::atomic<std::uint32_t> flags;       // DoubleFlags
    std::atomic<std::uint64_t> learned;     // Parts of the song it knows,
    std::atomic<std::uint64_t> changed;     // and those where its status, changed or leadChanged, comes from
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
