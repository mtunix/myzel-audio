#pragma once

#include "common/dsp/RecordRing.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace basalt::dsp
{

/**
    One column of the display (NOTES.md here): DisplayFeed::columnSamples() host samples. Input,
    output and their powers per audio channel (mono repeats channel 0); the key and the reductions
    are the louder detector channel's.
*/
struct DisplayColumn
{
    std::array<float, 2> inPeak {}, inPower {};     // the latency-aligned input: largest |sample|, mean square
    std::array<float, 2> outPeak {}, outPower {};   // what the plugin sends
    float keyPeak = 0.0f, keyPower = 0.0f;          // what the detectors hear, after the key EQ and the stereo matrix
    float reductionDb = 0.0f, liftDb = 0.0f;        // the largest applied, both ≥ 0
};

/** One sample of the key before the key EQ, for its spectrum. */
struct KeySample
{
    std::array<float, 2> value {};
};

/** 21.8 s at 48 kHz (32-sample columns), the same at any rate: the column length scales. */
using ColumnRing = myzel::dsp::RecordRing<DisplayColumn, 1 << 15, 2048>;
using KeyRing = myzel::dsp::RecordRing<KeySample, 1 << 16, 1 << 13>;

/**
    What the editor reads from the audio thread: a column per columnSamples() of audio, and the
    raw key while an editor asks for its spectrum. BasaltChain owns and writes it; readers on any
    thread use only the const accessors. The rings are allocated once, at construction.
*/
class DisplayFeed
{
public:
    /** Not real-time safe. A new rate restarts the columns at 0 and bumps epoch(). */
    void prepare (double sampleRate, int numChannels) noexcept;

    /**
        Audio thread: n samples. `input` and `output` have `numChannels` channels, the key and the
        reductions (dB, a lift negative) `detectorChannels`.
    */
    void write (const float* const* input, const float* const* output, int numChannels,
                const double* const* key, const double* const* reductions, int detectorChannels, int n) noexcept;

    /** Audio thread: the key before the key EQ. Kept only while keyWanted(). */
    void writeKey (const double* const* key, int numChannels, int n) noexcept;

    bool keyWanted() const noexcept { return wanted.load (std::memory_order_relaxed); }

    /** The editor's Key EQ panel, open or shut. */
    void setKeyWanted (bool shouldWrite) noexcept { wanted.store (shouldWrite, std::memory_order_relaxed); }

    double sampleRate() const noexcept { return rate.load (std::memory_order_relaxed); }
    int columnSamples() const noexcept { return columnLength.load (std::memory_order_relaxed); }

    /** 1 or 2 audio channels. */
    int channels() const noexcept { return channelCount.load (std::memory_order_relaxed); }

    /** Bumped when the columns restart at a new sample rate. */
    std::uint32_t epoch() const noexcept { return restarts.load (std::memory_order_acquire); }

    const ColumnRing& columns() const noexcept { return ring; }
    const KeyRing& keySamples() const noexcept { return keys; }

    static int columnSamplesFor (double sampleRate) noexcept;

private:
    ColumnRing ring;
    KeyRing keys;
    std::atomic<double> rate { 0.0 };
    std::atomic<int> columnLength { 32 }, channelCount { 2 };
    std::atomic<std::uint32_t> restarts { 0 };
    std::atomic<bool> wanted { false };

    // Four running peaks and sums, a sample's its place in the column: they overlap in the CPU, where
    // one would wait for the last, and the result does not depend on the block size.
    struct Level
    {
        std::array<float, 4> peaks {}, sums {};

        template <typename Sample>
        void add (const Sample* x, int count, int position) noexcept;
        float peak() const noexcept;
        float power (int length) const noexcept;
    };

    // The writer's own.
    int length = 32, fill = 0;
    std::array<Level, 2> inLevel, outLevel, keyLevel;
    double most = 0.0, least = 0.0;     // reductions
};

} // namespace basalt::dsp
