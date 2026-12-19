#pragma once

#include "dsp/stream/FrameReader.h"
#include "dsp/stream/Stream.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace agate::ui
{

/**
    A sample's levels for drawing (src/ui/DESIGN.md, Wave): per bin the lowest and highest sample over the stored
    channels and their mean square, at a base bin and coarser levels of four bins each, and where the mono mix first
    crosses zero in each base bin (snapping). Immutable once published.
*/
struct WavePeakData
{
    std::int64_t frames = 0;
    double rate = 0.0;
    int channels = 0, bits = 0;

    struct Level
    {
        int binFrames = 0;
        std::vector<float> lo, hi, ms;
    };
    std::vector<Level> levels;                  // levels[k].binFrames = levels[0].binFrames · 4^k
    std::vector<std::int16_t> crossing;         // per base bin: the offset of its first zero crossing, −1 none

    struct Column
    {
        float lo = 0.0f, hi = 0.0f, rms = 0.0f;
        bool any = false;
    };

    /** The levels over [from, to) from the coarsest level whose bin is no wider than the span. */
    Column column (std::int64_t from, std::int64_t to) const noexcept;

    /** The zero crossing nearest `frame` within `radius` frames; −1 none. */
    std::int64_t nearestCrossing (std::int64_t frame, std::int64_t radius) const noexcept;

    /** The first crossing after (direction > 0) or before `frame`, at most `limit` frames away; −1 none. */
    std::int64_t nextCrossing (std::int64_t frame, int direction, std::int64_t limit) const noexcept;

    /** Builds the coarser levels from level 0. */
    void buildLevels();
};

/** The mono mix of [start, start + mono.size()) of a sample, zeros outside the file. */
struct WaveExcerpt
{
    std::int64_t start = 0;
    double rate = 0.0;
    std::vector<float> mono;
};

/**
    The Wave view's audio, read off the message thread (src/ui/DESIGN.md, Wave, Peaks): one worker per process reads a
    sample through the stream's readers (plain files, packs, SoundFonts) into WavePeakData, keeps it in memory and in a
    peak file on disk (the user cache, keyed by the sample's fingerprint and container), and reads excerpts for the
    seam close-up and the close zoom. The message thread only asks and polls: a request returns what is ready, else
    queues the work and returns none; generation() moves when a result lands.
*/
class WavePeaks
{
public:
    WavePeaks();
    ~WavePeaks();

    /** The sample's levels, or none while they are read (queued on the first ask) or when the file failed. */
    std::shared_ptr<const WavePeakData> peaks (const stream::SampleSource&);

    /** Why the sample could not be read; empty while it is read or once it has been. */
    juce::String failure (const stream::SampleSource&) const;

    /** An excerpt; `slot` names the caller's use (the seam's two sides, the close zoom): a newer request for a slot
        replaces the one still queued for it. */
    std::shared_ptr<const WaveExcerpt> excerpt (const stream::SampleSource&, std::int64_t start, int length, int slot);

    /** Moves whenever a result lands (the view repaints on a change). */
    std::uint64_t generation() const noexcept { return results.load (std::memory_order_acquire); }

    /** The peak files' folder (the snapshot tool's scratch cache); the user cache by default. */
    void setFolder (const juce::File&);
    juce::File folder() const;

    struct Counters
    {
        int audioReads = 0;             // samples or excerpts decoded
        int peakFileReads = 0, peakFileWrites = 0;
        int onMessageThread = 0;        // disk work found on the message thread: always 0 (the self-test)
    };
    Counters counters() const;

    /** Tests: waits until the queue is empty and the worker idle; false on timeout. */
    bool waitUntilIdle (int milliseconds) const;

    /** Tests: forgets the memory tier, so the next ask reads the peak file. */
    void forgetMemoryForTest();

    static constexpr std::int64_t maxFolderBytes = 64 * 1024 * 1024;
    static constexpr std::int64_t maxMemoryBytes = 48 * 1024 * 1024;   // the memory tier, least recently asked goes first
    static constexpr std::uint32_t failureRetryMs = 10000;              // a failed file is tried again after this

    /** Tests: the memory tier's size and entries. */
    std::int64_t memoryBytesForTest() const;
    size_t memoryEntriesForTest() const;

    /** Tests: puts levels in the memory tier as a read would. */
    void storeForTest (const juce::String& key, std::shared_ptr<const WavePeakData>);

private:
    struct Job
    {
        stream::SampleSource source;
        juce::String key;
        bool isExcerpt = false;
        std::int64_t start = 0;
        int length = 0, slot = -1;
    };

    class Worker;

    static juce::String keyOf (const stream::SampleSource&);
    static juce::String excerptKey (const juce::String& key, std::int64_t start, int length);
    void run (const Job&);
    std::shared_ptr<WavePeakData> readPeaks (const Job&, juce::String& why);
    std::shared_ptr<WaveExcerpt> readExcerpt (const Job&);
    juce::File peakFileOf (const stream::SampleSource&) const;
    std::shared_ptr<WavePeakData> loadPeakFile (const juce::File&);
    void savePeakFile (const juce::File&, const WavePeakData&);
    void trimFolder();
    void noteDiskWork();

    mutable std::mutex lock;
    std::deque<Job> queue;
    void storePeaks (const juce::String& key, std::shared_ptr<const WavePeakData>);   // under the lock
    static std::int64_t bytesOf (const WavePeakData&);

    std::map<juce::String, std::shared_ptr<const WavePeakData>> peakResults;
    std::deque<juce::String> peakOrder;         // least recently asked first
    std::int64_t peakBytes = 0;
    std::map<juce::String, std::pair<juce::String, std::uint32_t>> failures;   // why, and when
    std::map<juce::String, std::shared_ptr<const WaveExcerpt>> excerpts;
    std::deque<juce::String> excerptOrder;
    std::map<juce::String, bool> queued;        // keys queued or running
    juce::File peakFolder;
    bool busy = false;
    Counters stats;
    std::atomic<std::uint64_t> results { 0 };
    std::shared_ptr<stream::ReaderSource> readers;
    std::unique_ptr<Worker> worker;

    JUCE_DECLARE_NON_COPYABLE (WavePeaks)
};

} // namespace agate::ui
