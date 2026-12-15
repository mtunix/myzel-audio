#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>

namespace myzel::dsp
{

/**
    A ring of display records from the audio thread: one writer that never waits, any number of
    readers. The writer announces each record before writing it, and a reader drops from the front
    what the writer reached while it copied. Record numbers count from restart(). A Record holds
    floats only; it is stored as atomic floats, allocated once at construction.

    `capacity` is a power of two; readers are offered the newest `capacity − margin` records, the
    margin standing between a reader's copy and the writer.
*/
template <typename Record, int capacityRecords, int marginRecords>
class RecordRing
{
public:
    static_assert (std::is_trivially_copyable_v<Record>);
    static_assert (sizeof (Record) % sizeof (float) == 0 && alignof (Record) == alignof (float), "a Record holds floats only");
    static_assert (capacityRecords > 0 && (capacityRecords & (capacityRecords - 1)) == 0);
    static_assert (marginRecords > 0 && marginRecords < capacityRecords);

    static constexpr int capacity = capacityRecords;
    static constexpr int margin = marginRecords;
    static constexpr size_t numFields = sizeof (Record) / sizeof (float);

    /** Allocates, once. */
    RecordRing() : fields (std::make_unique<std::atomic<float>[]> ((size_t) capacity * numFields)) {}

    /** Writer only: back to record 0. */
    void restart() noexcept
    {
        next = 0;
        reserved.store (0, std::memory_order_relaxed);
        written.store (0, std::memory_order_release);
    }

    /** Writer only: appends record number count(). */
    void push (const Record& r) noexcept
    {
        float values[numFields];
        std::memcpy (values, &r, sizeof (Record));

        reserved.store (next + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        auto* f = fields.get() + (size_t) (next & mask) * numFields;
        for (size_t i = 0; i < numFields; ++i)
            f[i].store (values[i], std::memory_order_relaxed);
        written.store (++next, std::memory_order_release);
    }

    /** Records written so far: the next record's number. */
    std::int64_t count() const noexcept { return written.load (std::memory_order_acquire); }

    /**
        Reader: copies records from `cursor` on (oldest first, at most maxRecords) and moves the
        cursor past them; the n records returned are the n before the new cursor. A cursor older
        than what the ring holds moves up to oldest(), and records the writer reached during the
        copy are dropped from the front; a cursor past count() reads nothing.
    */
    int read (std::int64_t& cursor, Record* out, int maxRecords) const noexcept
    {
        const auto end = count();
        cursor = std::clamp (cursor, std::max<std::int64_t> (0, end - keep), end);
        const auto n = (int) std::min<std::int64_t> (end - cursor, maxRecords);

        float values[numFields];
        for (int i = 0; i < n; ++i)
        {
            const auto* f = fields.get() + (size_t) ((cursor + i) & mask) * numFields;
            for (size_t k = 0; k < numFields; ++k)
                values[k] = f[k].load (std::memory_order_relaxed);
            std::memcpy (out + i, values, sizeof (Record));
        }
        std::atomic_thread_fence (std::memory_order_acquire);

        const auto lost = (int) std::clamp<std::int64_t> (reserved.load (std::memory_order_relaxed) - capacity - cursor, 0, n);
        if (lost > 0)
            std::copy (out + lost, out + n, out);
        cursor += n;
        return n - lost;
    }

    /** The oldest record a reader can count on: the ring holds `margin` more. */
    std::int64_t oldest() const noexcept { return std::max<std::int64_t> (0, count() - keep); }

private:
    static constexpr std::int64_t mask = capacity - 1;
    static constexpr std::int64_t keep = capacity - margin;

    std::unique_ptr<std::atomic<float>[]> fields;
    std::int64_t next = 0;                      // the writer's own
    std::atomic<std::int64_t> written { 0 }, reserved { 0 };
};

} // namespace myzel::dsp
