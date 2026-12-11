#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace galena::dsp
{

/**
    One column of the scope and the meters (src/dsp/feed/NOTES.md): ScopeFeed::columnSamples() host
    samples of audio as it leaves the plugin. Linear amplitudes; max and min are signed (the
    positive and negative peaks), per channel (mono repeats channel 0).
*/
struct ScopeColumn
{
    std::array<float, 2> inputMax {}, inputMin {};    // the latency-aligned input times Input: what the Ceiling clips
    std::array<float, 2> keptMax {}, keptMin {};      // after the safety clip times Input, before Auto Gain and Output
    std::array<float, 2> keptRms {};                  // RMS of the kept signal over the column
    std::array<float, 2> outputPeak {};               // the largest |sample| the plugin sent (Output, Delta, Bypass)
    std::array<float, 2> outputRms {};                // RMS of what the plugin sent
    float ceiling = 1.0f;                             // the Ceiling c at the column's last sample (smoothed, delayed with the audio)

    static constexpr int numFields = 15;
};

/**
    The column ring: one writer (the audio thread) that never waits, any number of readers (Halite's
    HopHistory pattern). The writer announces each column before writing it; a reader drops what the
    writer reached while it copied. Column numbers count from the feed's start and go back to 0 only
    when the feed restarts at a new sample rate (ScopeFeed::epoch).
*/
class ColumnRing
{
public:
    /** 21.8 s at 48 kHz (32-sample columns), the same at any rate (the column length scales). */
    static constexpr int capacity = 1 << 15;

    ColumnRing() : fields (std::make_unique<std::atomic<float>[]> ((size_t) capacity * ScopeColumn::numFields)) {}

    /** Writer only: back to column 0. */
    void restart() noexcept
    {
        next = 0;
        reserved.store (0, std::memory_order_relaxed);
        written.store (0, std::memory_order_release);
    }

    /** Writer only: appends column number count(). */
    void push (const ScopeColumn& c) noexcept
    {
        reserved.store (next + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        auto* f = fields.get() + (size_t) (next & mask) * ScopeColumn::numFields;
        for (size_t ch = 0; ch < 2; ++ch)
        {
            f[0].store (c.inputMax[ch], std::memory_order_relaxed);
            f[1].store (c.inputMin[ch], std::memory_order_relaxed);
            f[2].store (c.keptMax[ch], std::memory_order_relaxed);
            f[3].store (c.keptMin[ch], std::memory_order_relaxed);
            f[4].store (c.keptRms[ch], std::memory_order_relaxed);
            f[5].store (c.outputPeak[ch], std::memory_order_relaxed);
            f[6].store (c.outputRms[ch], std::memory_order_relaxed);
            f += 7;
        }
        f[0].store (c.ceiling, std::memory_order_relaxed);
        written.store (++next, std::memory_order_release);
    }

    /** Columns written so far: the next column's number. */
    std::int64_t count() const noexcept { return written.load (std::memory_order_acquire); }

    /**
        Reader: copies columns from `cursor` on (oldest first, at most maxColumns) and moves the cursor
        past them; returns how many it copied. A cursor older than what the ring holds moves up to the
        oldest held; columns the writer reached during the copy are dropped from the front.
    */
    int read (std::int64_t& cursor, ScopeColumn* out, int maxColumns) const noexcept
    {
        const auto end = count();
        cursor = std::clamp (cursor, std::max<std::int64_t> (0, end - keep), end);
        const auto n = (int) std::min<std::int64_t> (end - cursor, maxColumns);

        for (int i = 0; i < n; ++i)
        {
            const auto* f = fields.get() + (size_t) ((cursor + i) & mask) * ScopeColumn::numFields;
            auto& c = out[i];
            for (size_t ch = 0; ch < 2; ++ch)
            {
                c.inputMax[ch] = f[0].load (std::memory_order_relaxed);
                c.inputMin[ch] = f[1].load (std::memory_order_relaxed);
                c.keptMax[ch] = f[2].load (std::memory_order_relaxed);
                c.keptMin[ch] = f[3].load (std::memory_order_relaxed);
                c.keptRms[ch] = f[4].load (std::memory_order_relaxed);
                c.outputPeak[ch] = f[5].load (std::memory_order_relaxed);
                c.outputRms[ch] = f[6].load (std::memory_order_relaxed);
                f += 7;
            }
            c.ceiling = f[0].load (std::memory_order_relaxed);
        }
        std::atomic_thread_fence (std::memory_order_acquire);

        const auto lost = (int) std::clamp<std::int64_t> (reserved.load (std::memory_order_relaxed) - capacity - cursor, 0, n);
        if (lost > 0)
            std::copy (out + lost, out + n, out);
        cursor += n;
        return n - lost;
    }

    /** The oldest column a reader can count on. */
    std::int64_t oldest() const noexcept { return std::max<std::int64_t> (0, count() - keep); }

private:
    static constexpr std::int64_t mask = capacity - 1;
    static constexpr std::int64_t keep = capacity - 2048;

    std::unique_ptr<std::atomic<float>[]> fields;
    std::int64_t next = 0;                      // the writer's own
    std::atomic<std::int64_t> written { 0 }, reserved { 0 };
};

/**
    What the editor's scope and meters read from the audio thread (src/dsp/feed/NOTES.md, PLAN.md
    UI): a column per columnSamples() of audio leaving the plugin with the input, the kept signal and
    the output, and the smoothed Ceiling now. GalenaChain owns and writes it; readers on any thread
    use only the const accessors. The ring is allocated once, at construction.
*/
class ScopeFeed
{
public:
    ScopeFeed() = default;

    /** Not real-time safe (allocates nothing). A new rate restarts the columns at 0 and bumps epoch(). */
    void prepare (double sampleRate, int numChannels) noexcept;

    /**
        Audio thread: n samples leaving the chain. `input`: the latency-aligned raw input as the clip
        received it; `kept`: after the safety clip, before the gain after it; `output`: what the plugin
        sends; one or two channels each. Per sample, `ceiling`: the Ceiling c, `inputGain`: Input's g,
        both as the audio was clipped with them. Input and kept are stored times g, so the columns
        read on the scale of c (NOTES.md, Columns).
    */
    void write (const float* const* input, const float* const* kept, const float* const* output, const float* ceiling,
                const float* inputGain, int numChannels, int n) noexcept;

    /** Audio thread, once per block: the smoothed Ceiling at the block's end, not delayed (the knob's value as it glides). */
    void setCeiling (float linear) noexcept { ceilingNow.store (linear, std::memory_order_relaxed); }

    //==============================================================================
    double sampleRate() const noexcept { return rate.load (std::memory_order_relaxed); }

    /** Host samples per column: 32 up to 50 kHz, 64 to 100 kHz, 128 to 200 kHz, … */
    int columnSamples() const noexcept { return columnLength.load (std::memory_order_relaxed); }

    /** 1 or 2: channels the plugin runs (a mono column repeats channel 0 in channel 1). */
    int channels() const noexcept { return channelCount.load (std::memory_order_relaxed); }

    /** Bumped when the feed restarts at a new sample rate: column numbers start again from 0. */
    std::uint32_t epoch() const noexcept { return restarts.load (std::memory_order_acquire); }

    const ColumnRing& columns() const noexcept { return ring; }

    /** The smoothed Ceiling now, linear (not delayed: the columns carry the delayed one). */
    float ceiling() const noexcept { return ceilingNow.load (std::memory_order_relaxed); }

    /** A column's clip reduction for the Clip meter: 20 log₁₀ (input peak / kept peak), the larger channel, ≥ 0 dB, at most 60 dB. */
    static float clipDb (const ScopeColumn&) noexcept;

    static int columnSamplesFor (double sampleRate) noexcept;

private:
    void close() noexcept;

    ColumnRing ring;
    std::atomic<double> rate { 0.0 };
    std::atomic<int> columnLength { 32 }, channelCount { 2 };
    std::atomic<std::uint32_t> restarts { 0 };
    std::atomic<float> ceilingNow { 1.0f };

    // The writer's own.
    int length = 32, fill = 0;
    std::array<float, 2> inputMax {}, inputMin {}, keptMax {}, keptMin {}, outputPeak {};
    std::array<double, 2> keptSquares {}, outputSquares {};
    float lastCeiling = 1.0f;
};

} // namespace galena::dsp
