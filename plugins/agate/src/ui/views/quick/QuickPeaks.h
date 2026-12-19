#pragma once

#include "dsp/stream/Stream.h"

#include <juce_core/juce_core.h>

#include <memory>
#include <vector>

namespace agate::ui
{

/**
    The Quick view's picture of its sound (src/ui/DESIGN.md, Quick, Rendering): the file's peaks and RMS in buckets of a
    few frames, read on a thread of its own, so the message thread never reads audio. One request at a time; a newer
    request abandons the older. The message thread polls for the result once per frame.
*/
class QuickPeaks final : private juce::Thread
{
public:
    /** Peaks over the stored channels together (the louder side), each bucket `bucketFrames` long. */
    struct Summary
    {
        juce::String key;                       // what was asked for (sample, file, container, fingerprint)
        std::int64_t frames = 0;
        double rate = 0.0;
        int bucketFrames = 1;
        std::vector<float> low, high, rms;      // per bucket: the lowest and highest sample, the RMS
        juce::String error;                     // the file could not be read; the buckets are empty

        /** The lowest, highest and RMS level over frames [from, to), from the buckets they touch. */
        void range (std::int64_t from, std::int64_t to, float& lowOut, float& highOut, float& rmsOut) const noexcept;
    };

    QuickPeaks();
    ~QuickPeaks() override;

    /** Message thread: reads this source unless it is the one held or being read; an empty key forgets the sound. */
    void request (const juce::String& key, const stream::SampleSource&);

    /** Message thread: takes a finished reading; true when the summary changed since the last poll. */
    bool poll();

    /** The latest reading (none before the first finishes, or after an empty request). */
    const Summary* summary() const noexcept { return held.get(); }

    /** Message thread: whether a reading is under way. */
    bool reading() const;

    /** A bucket length for a sound: at least 16 frames, at most 2^18 buckets (3 MB for a 300 s take at 96 kHz). */
    static int bucketFor (std::int64_t frames) noexcept;

    /** The summary of audio already in memory (the self-test checks the reader against it). */
    static Summary summarise (const float* const* channels, int numChannels, std::int64_t frames, double rate);

private:
    void run() override;

    mutable juce::CriticalSection lock;     // the message thread and the reader thread only, never the audio thread
    juce::String wantedKey, readingKey;
    stream::SampleSource wanted;
    bool hasWork = false;
    std::shared_ptr<Summary> finished;
    std::shared_ptr<const Summary> held;
    std::atomic<int> generation { 0 };

    JUCE_DECLARE_NON_COPYABLE (QuickPeaks)
};

} // namespace agate::ui
