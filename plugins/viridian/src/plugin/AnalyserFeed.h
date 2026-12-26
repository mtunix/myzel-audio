#pragma once

#include "plugin/Measured.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace viridian
{

/**
    The curve window's samples from the audio thread: the last `capacity` of the input and of the
    output, a pair's mean or half its difference, in two rings. The writer never waits and does nothing while
    nobody looks; a reader that is overtaken gets a few newer samples among its own, which a
    spectrum does not show.
*/
class AnalyserFeed
{
public:
    static constexpr std::size_t capacity = 1u << 14;

    enum Signal
    {
        pre,
        post,
        numSignals
    };

    /** The editor's: open editors count themselves in and out. */
    void addReader() noexcept { readers.fetch_add (1, std::memory_order_relaxed); }
    void removeReader() noexcept { readers.fetch_sub (1, std::memory_order_relaxed); }
    bool isWatched() const noexcept { return readers.load (std::memory_order_relaxed) > 0; }

    /** Audio thread: `pre` before the chain runs, `post` after it with the same count, then advance(). */
    void write (Signal s, const float* const* channels, int numChannels, int numSamples, bool side = false) noexcept
    {
        if (numChannels <= 0)
            return;
        const auto at = position.load (std::memory_order_relaxed);
        const auto right = side ? -0.5f : 0.5f;
        for (int i = 0; i < numSamples; ++i)
        {
            const auto x = numChannels > 1 ? 0.5f * measured (channels[0][i]) + right * measured (channels[1][i]) : measured (channels[0][i]);
            rings[(std::size_t) s][(std::size_t) (at + (std::uint64_t) i) % capacity].store (x, std::memory_order_relaxed);
        }
    }

    void advance (int numSamples) noexcept
    {
        position.store (position.load (std::memory_order_relaxed) + (std::uint64_t) numSamples, std::memory_order_release);
    }

    /** Samples written so far. */
    std::uint64_t written() const noexcept { return position.load (std::memory_order_acquire); }

    /** The latest n samples (n <= capacity), oldest first. */
    void readLatest (Signal s, float* out, std::size_t n) const noexcept
    {
        const auto end = written();
        for (std::size_t i = 0; i < n; ++i)
            out[i] = rings[(std::size_t) s][(std::size_t) (end + capacity - n + i) % capacity].load (std::memory_order_relaxed);
    }

private:
    std::array<std::array<std::atomic<float>, capacity>, (std::size_t) numSignals> rings {};
    std::atomic<std::uint64_t> position { 0 };
    std::atomic<int> readers { 0 };
};

} // namespace viridian
