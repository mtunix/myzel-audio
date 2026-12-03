#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

// What the player sees of a sample (NOTES.md, What the player sees; ../player/NOTES.md, The 2×
// source): an immutable SampleData of padded resident regions in two planes, the per-voice ring a
// streaming voice reads beside them, and SampleView, the one read interface. The layout is the
// protocol between the loader (writer) and the voices (readers), so it is header-only here:
// INTERFACES.md.

namespace agate::stream
{

/** Real neighbouring frames on each side of every region and ring window, both planes. */
inline constexpr int padFrames = 400;

/** A ring's mirrored guard: any window of up to maxWindowFrames frames is contiguous. */
inline constexpr int ringGuardFrames = 1024;
inline constexpr int maxWindowFrames = 2 * padFrames + 1;
inline constexpr int maxRegions = 8;

static_assert (std::atomic<std::int64_t>::is_always_lock_free);
static_assert (std::atomic<float>::is_always_lock_free);

/**
    A resident run of frames. even[c][i - first] is file frame i of channel c (plane E, the file to
    the bit); odd[c][i - first] is the 2× source's sample at i + ½ (plane O). Both are valid for i in
    [first − padFrames, first + count + padFrames), zeros beyond the file's ends.
*/
struct Region
{
    std::int64_t first = 0, count = 0;
    std::array<const float*, 2> even {}, odd {};

    std::int64_t readableFirst() const noexcept { return first - padFrames; }
    std::int64_t readableEnd() const noexcept { return first + count + padFrames; }
};

/**
    One version of one file's frames. Immutable once `ready`; shared by the snapshots and voices that
    use it (std::shared_ptr) and destroyed on the message thread only. A version never changes: new
    resident ranges make a new SampleData (NOTES.md, Resident regions).
*/
class SampleData
{
public:
    double fileRate = 0.0;
    int channels = 0;                       // 1 or 2; a mono file stays mono
    std::int64_t frames = 0;                // file frames
    std::array<Region, maxRegions> regions {};
    int numRegions = 0;
    bool wholeFile = false;                 // one region covers [0, frames): nothing streams

    std::uint64_t fileId = 0;               // equal for every version of one file (the store's key)
    std::int64_t residentBytes = 0;         // both planes and the padding: the memory read-out

    std::atomic<bool> ready { false };      // stored with release after every region is written

    /** The stream area's: the planes' memory and the loader-side state (file, format, readers). */
    std::shared_ptr<void> storage;

    bool isReady() const noexcept { return ready.load (std::memory_order_acquire); }
};

//==============================================================================
/**
    A voice's stream ring (NOTES.md, Rings). Memory and the pool are the stream area's; the fields
    are the protocol. File frame f lives in slot f & (frames − 1) of both planes, and the loader
    writes slot s also at frames + s when s < ringGuardFrames. [lo, hi) is valid; the loader moves
    the leading edge (hi forward, lo in reverse) and the voice the trailing one, each with release.
*/
class StreamRing
{
public:
    enum class State : std::uint8_t
    {
        free,               // the loader has acknowledged the stop; only the audio thread takes it
        active,
        stopping            // the voice ended; the loader frees it
    };

    std::array<float*, 2> even {}, odd {};  // frames + ringGuardFrames floats each
    std::int64_t frames = 0;                // F, a power of two

    // The stream, written by the audio thread inside a sequence count (`generation` odd while it
    // writes, +2 per start or restart). Forward it fills [firstFrame, stopFrame); in reverse
    // [stopFrame, firstFrame), downwards. A start or restart also sets lo = hi = firstFrame; the
    // loader publishes its edge by compare-exchange, so a chunk still in flight for the old stream
    // is dropped (unless it starts exactly where the new one does, and then holds its frames).
    std::atomic<const SampleData*> sample { nullptr };
    std::atomic<std::int64_t> firstFrame { 0 }, stopFrame { 0 };
    std::atomic<int> direction { 1 };

    std::atomic<std::int64_t> lo { 0 }, hi { 0 };
    std::atomic<State> state { State::free };
    std::atomic<std::uint32_t> generation { 0 };
    std::atomic<std::uint32_t> failedGeneration { 1 };  // the loader's: the generation whose reads failed (never odd when valid)
    std::atomic<float> rate { 0.0f };               // file frames per second consumed now, per tick (relaxed)
    std::atomic<std::int64_t> readFrame { 0 };      // the voice's position, from keep(): how long the frames ahead last (relaxed)

    std::int64_t slotOf (std::int64_t frame) const noexcept { return frame & (frames - 1); }

    /** The file failed under this stream: no more data will come (the voice fades as an underrun). */
    bool failed() const noexcept
    {
        return failedGeneration.load (std::memory_order_acquire) == generation.load (std::memory_order_relaxed);
    }
};

//==============================================================================
/** A contiguous run of both planes: plane E of channel c holds file frame f at even[c][f − origin], for f in [first, end). */
struct FrameRun
{
    std::array<const float*, 2> even {}, odd {};
    std::int64_t origin = 0;
    std::int64_t first = 0, end = 0;

    bool contains (std::int64_t f) const noexcept { return f >= first && f < end; }
    const float* evenAt (int channel, std::int64_t f) const noexcept { return even[(size_t) channel] + (f - origin); }
    const float* oddAt (int channel, std::int64_t f) const noexcept { return odd[(size_t) channel] + (f - origin); }
};

/**
    The player's only way to the frames (NOTES.md, What the player sees): the resident regions of
    its SampleData, then its ring when it streams. Audio thread; no allocation, no lock.
*/
class SampleView
{
public:
    SampleView() = default;
    SampleView (const SampleData* sampleData, StreamRing* streamRing) noexcept : data (sampleData), ring (streamRing) {}

    const SampleData* sample() const noexcept { return data; }
    StreamRing* streamRing() const noexcept { return ring; }

    /**
        The contiguous run that holds frame f: a region (its padding included) first, else the ring.
        Asked with the lowest frame a kernel reads, a ring run covers at least min (ringGuardFrames,
        what is available) frames from there. False when f is not readable now.
    */
    bool find (std::int64_t f, FrameRun& run) const noexcept
    {
        if (data == nullptr)
            return false;

        for (int i = 0; i < data->numRegions; ++i)
        {
            const auto& r = data->regions[(size_t) i];
            if (f >= r.readableFirst() && f < r.readableEnd())
            {
                run = { r.even, r.odd, r.first, r.readableFirst(), r.readableEnd() };
                return true;
            }
        }

        return findInRing (f, run);
    }

    /**
        A run that holds the whole window [first, end), end − first ≤ maxWindowFrames: a region if
        one holds it, else the ring. find() answers for one frame and prefers a region, which may end
        inside a window that the ring holds whole (the stream starts padFrames inside the head).
    */
    bool findWindow (std::int64_t first, std::int64_t end, FrameRun& run) const noexcept
    {
        if (data == nullptr)
            return false;

        for (int i = 0; i < data->numRegions; ++i)
        {
            const auto& r = data->regions[(size_t) i];
            if (first >= r.readableFirst() && end <= r.readableEnd())
            {
                run = { r.even, r.odd, r.first, r.readableFirst(), r.readableEnd() };
                return true;
            }
        }

        return findInRing (first, run) && end <= run.end;
    }

    /**
        How many frames from f on are readable, regions and ring chained, whatever their memory
        layout: forward [f, f + n), backward (f − n, f]. The player subtracts its kernel's reach.
    */
    std::int64_t availableFrom (std::int64_t f, int direction) const noexcept
    {
        if (data == nullptr)
            return 0;

        std::array<std::int64_t, maxRegions + 1> firsts {}, ends {};
        int n = 0;
        for (int i = 0; i < data->numRegions; ++i, ++n)
        {
            firsts[(size_t) n] = data->regions[(size_t) i].readableFirst();
            ends[(size_t) n] = data->regions[(size_t) i].readableEnd();
        }

        if (ring != nullptr && ring->state.load (std::memory_order_acquire) == StreamRing::State::active)
        {
            firsts[(size_t) n] = ring->lo.load (std::memory_order_acquire);
            ends[(size_t) n] = ring->hi.load (std::memory_order_acquire);
            ++n;
        }

        if (direction >= 0)
        {
            auto e = f;
            for (bool grew = true; grew;)
            {
                grew = false;
                for (int i = 0; i < n; ++i)
                    if (e >= firsts[(size_t) i] && e < ends[(size_t) i])
                    {
                        e = ends[(size_t) i];
                        grew = true;
                    }
            }
            return e - f;
        }

        auto b = f + 1;
        for (bool grew = true; grew;)
        {
            grew = false;
            for (int i = 0; i < n; ++i)
                if (b - 1 >= firsts[(size_t) i] && b - 1 < ends[(size_t) i])
                {
                    b = firsts[(size_t) i];
                    grew = true;
                }
        }
        return f + 1 - b;
    }

    /** The voice's stream failed (a read error): what is not here now never comes. */
    bool streamFailed() const noexcept
    {
        return ring != nullptr && ring->state.load (std::memory_order_acquire) == StreamRing::State::active && ring->failed();
    }

    /**
        The voice still needs [first, end), its position padFrames inside it: moves its ring's trailing
        edge (lo forward, hi in reverse), never the leading one, and tells the loader where it reads.
    */
    void keep (std::int64_t first, std::int64_t end) noexcept
    {
        if (ring == nullptr || ring->state.load (std::memory_order_acquire) != StreamRing::State::active)
            return;

        const auto forward = ring->direction.load (std::memory_order_relaxed) >= 0;
        ring->readFrame.store (forward ? first + padFrames : end - padFrames - 1, std::memory_order_relaxed);

        if (forward)
        {
            if (first > ring->lo.load (std::memory_order_relaxed))
                ring->lo.store (std::min (first, ring->hi.load (std::memory_order_acquire)), std::memory_order_release);
        }
        else if (end < ring->hi.load (std::memory_order_relaxed))
        {
            ring->hi.store (std::max (end, ring->lo.load (std::memory_order_acquire)), std::memory_order_release);
        }
    }

private:
    const SampleData* data = nullptr;
    StreamRing* ring = nullptr;

    bool findInRing (std::int64_t f, FrameRun& run) const noexcept
    {
        if (ring == nullptr || ring->state.load (std::memory_order_acquire) != StreamRing::State::active)
            return false;

        const auto lo = ring->lo.load (std::memory_order_acquire);
        const auto hi = ring->hi.load (std::memory_order_acquire);
        if (f < lo || f >= hi)
            return false;

        const auto base = f - ring->slotOf (f);
        run.even = { ring->even[0], ring->even[1] };
        run.odd = { ring->odd[0], ring->odd[1] };
        run.origin = base;
        run.first = std::max (lo, base);
        run.end = std::min (hi, base + ring->frames + ringGuardFrames);
        return true;
    }
};

} // namespace agate::stream
