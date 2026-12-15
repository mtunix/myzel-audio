#pragma once

#include "common/dsp/RecordRing.h"

#include <array>
#include <atomic>
#include <cstdint>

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
};

/**
    The column ring (common/dsp/RecordRing.h): 21.8 s at 48 kHz (32-sample columns), the same at any
    rate (the column length scales). Column numbers count from the feed's start and go back to 0 only
    when the feed restarts at a new sample rate (ScopeFeed::epoch).
*/
using ColumnRing = myzel::dsp::RecordRing<ScopeColumn, 1 << 15, 2048>;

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
