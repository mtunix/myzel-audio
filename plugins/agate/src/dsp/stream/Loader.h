#pragma once

#include "dsp/stream/FrameReader.h"
#include "dsp/stream/PlaneDecoder.h"
#include "dsp/stream/SampleData.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

// The loader pool (NOTES.md, Loader pool): a dispatcher that wakes every millisecond and hands
// jobs, most urgent first, to 2–4 workers, one worker per file at a time. Jobs fill the rings of
// every registered RingPool and decode new SampleData versions. Nothing here runs on the audio
// thread: the audio thread only flips ring states, which the dispatcher reads on its next wake.

namespace agate::stream
{

class Loader;

/** What a 768 kHz file needs: 8 MiB per stereo ring with both planes. */
inline constexpr std::int64_t largestRingFrames = 524288;

/** The smallest power of two holding 0.6 s at this file rate, at most largestRingFrames (NOTES.md, Rings: 32 768 up to 48 kHz). */
std::int64_t ringFramesFor (double fileRate) noexcept;

/** C: one read job, a quarter ring; also the gap below which resident regions merge. */
inline std::int64_t chunkFramesFor (std::int64_t ringFrames) noexcept { return ringFrames / 4; }

/** At most one job per worker is in flight, so spareRings rings cover the ones a job still holds (Stream.h). */
inline constexpr int maxLoaderWorkers = spareRings;

/** clamp (hardware threads / 4, 2, 4). */
int defaultWorkerCount() noexcept;

//==============================================================================
struct LoaderOptions
{
    int workers = defaultWorkerCount();    // 1…maxLoaderWorkers
    bool threaded = true;               // false: no threads; service() runs a dispatch round and its jobs on the caller
    double readerExpiryMs = 10000.0;
    int maxReadersPerFile = 8;
    int loadStepFrames = 65536;         // a load yields to streaming jobs between steps
    std::int64_t maxJobChunks = 2;      // a job reads up to this many chunks when the ring has room
};

//==============================================================================
/** One file as the loader sees it: how to open it and its cache of open readers. Shared by its SampleData versions. */
class FileEntry
{
public:
    FileEntry (SampleSource, std::shared_ptr<ReaderSource>);

    const SampleSource source;
    const std::shared_ptr<ReaderSource> readers;

    /** Loader threads: a cached reader, or a newly opened one (nullptr if the file cannot be opened). */
    std::unique_ptr<FrameReader> takeReader();
    void returnReader (std::unique_ptr<FrameReader>, int maxCached);

    /** Drops cached readers idle since before `olderThanMs` (Time::getMillisecondCounterHiRes). */
    void pruneReaders (double olderThanMs);

    int cachedReaders() const;
    int opens() const noexcept { return openCount.load(); }

    std::atomic<bool> busy { false };   // a worker is on this file (dispatcher sets, worker clears)

private:
    struct Cached
    {
        std::unique_ptr<FrameReader> reader;
        double lastUse = 0.0;
    };

    mutable std::mutex lock;
    std::vector<Cached> cache;
    std::atomic<int> openCount { 0 };
};

/** What a SampleData's `storage` holds: its planes and the file it streams from. */
struct SampleStorage
{
    std::shared_ptr<FileEntry> file;
    std::vector<float> planes;          // every region's E and O planes, padded, in one block
};

inline FileEntry* fileOf (const SampleData& data) noexcept
{
    auto* storage = static_cast<SampleStorage*> (data.storage.get());
    return storage != nullptr ? storage->file.get() : nullptr;
}

/** The file of a SampleData made by this area; a ring's slot holds it so the SampleData may go first. */
inline std::shared_ptr<FileEntry> sharedFileOf (const SampleData& data) noexcept
{
    auto* storage = static_cast<SampleStorage*> (data.storage.get());
    return storage != nullptr ? storage->file : nullptr;
}

//==============================================================================
/** A new SampleData version being decoded: its regions from the plan, then the planes chunk by chunk. */
class LoadTask
{
public:
    using Done = std::function<void (std::shared_ptr<SampleData>, juce::String error)>;

    /** A file of at most wholeFileUpTo frames loads whole (NOTES.md, Resident regions). */
    LoadTask (std::shared_ptr<SampleData>, std::vector<FrameRange> plan, bool wholeFile, std::int64_t wholeFileUpTo, Done);

    const std::shared_ptr<SampleData> data;

private:
    friend class Loader;

    /** One step on a worker: open and lay out, or decode up to the decoder's capacity. True when the task is over. */
    bool step (const LoaderOptions&, PlaneDecoder&);
    void finish (const LoaderOptions&, juce::String error);

    std::vector<FrameRange> plan;
    bool wholeFile = false;
    std::int64_t wholeFileUpTo = 0;
    Done done;

    std::unique_ptr<FrameReader> reader;
    DecodeCarry carry;
    bool laidOut = false;
    int region = 0;
    std::int64_t cursor = 0;
    std::atomic<bool> busy { false };
};

/** Resident ranges of one file: clamped to [0, frames), closer than mergeGap merged, at most maxRegions. */
std::vector<FrameRange> mergeRanges (std::vector<FrameRange>, std::int64_t frames, std::int64_t mergeGap);

//==============================================================================
/**
    The rings of one engine snapshot (NOTES.md, Rings): numRings stereo rings of F frames plus the
    guard, both planes, allocated and written once here so every page is resident. Registered with
    the loader for its whole life; destroyed on the message thread without waiting: rings a job still
    holds pass to the loader, which frees them when it returns.
*/
class RingPool
{
public:
    RingPool (std::shared_ptr<Loader>, int numRings, std::int64_t ringFrames);
    ~RingPool();

    int size() const noexcept { return numSlots; }
    std::int64_t ringFrames() const noexcept { return frames; }
    StreamRing& ring (int i) noexcept { return slots[(size_t) i].ring; }

    /** Audio thread: a free ring, else a stopped one no job holds; nullptr when neither exists. */
    StreamRing* acquire() noexcept;

    /** True once every ring is free (the loader has acknowledged every stop). */
    bool allFree() const noexcept;

    std::int64_t memoryBytes() const noexcept { return (std::int64_t) memory.size() * (std::int64_t) sizeof (float); }

private:
    friend class Loader;

    struct Slot
    {
        StreamRing ring;

        // The loader's side, touched by the dispatcher only while `busy` is false, by a worker only while it is true.
        // knownGeneration starts odd, which no published generation is.
        std::atomic<bool> busy { false };
        std::uint32_t knownGeneration = 1;
        std::int64_t cursor = 0, stop = 0;
        int direction = 1;
        std::shared_ptr<FileEntry> file;
        int channels = 0;
        std::unique_ptr<FrameReader> reader;
        DecodeCarry carry;
    };

    std::shared_ptr<Loader> loader;
    std::int64_t frames = 0;
    int numSlots = 0;
    std::unique_ptr<Slot[]> slots;
    std::vector<float> memory;
    int nextHint = 0;                   // audio thread only
};

/** Measured by the loader for AgateMeasure and the tests; any thread. */
struct LoaderStats
{
    std::atomic<std::uint64_t> streamJobs { 0 }, streamFrames { 0 }, loadSteps { 0 };
    std::atomic<std::uint64_t> readFailures { 0 }, abandonedJobs { 0 };
    std::atomic<double> busyMs { 0.0 };                 // summed over workers: the loader's CPU, sleeps in readers included
    std::atomic<double> worstSecondsToEmpty { 1.0e9 };  // over streaming rings with a published rate, at dispatch

    void resetWorst() noexcept { worstSecondsToEmpty.store (1.0e9); }
};

class Loader
{
public:
    explicit Loader (LoaderOptions = {});
    ~Loader();

    const LoaderOptions& options() const noexcept { return opts; }
    LoaderStats& stats() noexcept { return statistics; }

    /** Message thread (RingPool's constructor and destructor). */
    void addPool (RingPool&);
    void removePool (RingPool&);

    /** Any thread but the audio thread. */
    void submit (std::shared_ptr<LoadTask>);
    void registerFile (const std::shared_ptr<FileEntry>&);

    /** Unthreaded loaders only: one dispatch round with its jobs run here. False when there was nothing to do. */
    bool service();

    /** Unthreaded: service() until nothing is left to do or maxRounds have run. */
    void serviceUntilIdle (int maxRounds = 100000);

    /** Wakes the dispatcher now (loader threads and the message thread; never the audio thread). */
    void wake() noexcept;

    /** True when no load is pending and no job is in flight. */
    bool idle() const;

    /** Returns once the dispatch round in progress, if any, has ended (StreamPort::syncWithLoader). */
    void waitForRound();

private:
    friend class LoadTask;
    class Worker;
    class Dispatcher;

    struct Job
    {
        RingPool::Slot* slot = nullptr;
        std::shared_ptr<LoadTask> load;
        std::shared_ptr<FileEntry> file;     // owned: the slot and the SampleData may let go of it first
        std::int64_t first = 0;
        int frames = 0;
        std::uint32_t generation = 0;
    };

    /** The rings of a destroyed pool that a job still held (removePool); freed once no job does. */
    struct RetiredRings
    {
        std::unique_ptr<RingPool::Slot[]> slots;
        int numSlots = 0;
        std::vector<float> memory;
    };

    struct Candidate
    {
        double secondsToEmpty = 0.0;
        RingPool::Slot* slot = nullptr;
        std::int64_t first = 0;
        int frames = 0;
    };

    /** Under `lock`: ring transitions, then jobs for up to `capacity` workers; returns them. */
    void dispatch (int capacity, std::vector<Job>& out);
    bool prepareSlot (RingPool::Slot&, std::uint32_t generation);
    void releaseReader (RingPool::Slot&);
    void run (Job&, PlaneDecoder&);
    void runStream (Job&, PlaneDecoder&);
    void collectRetired (std::vector<RetiredRings>& out);       // under `lock`
    void pruneReaders (double nowMs);
    int decoderFrames() const noexcept;

    LoaderOptions opts;
    LoaderStats statistics;

    mutable std::mutex lock;
    std::vector<RingPool*> pools;
    std::vector<RetiredRings> retired;
    std::vector<std::shared_ptr<LoadTask>> loads;
    std::vector<std::weak_ptr<FileEntry>> files;
    std::vector<Candidate> candidates;
    std::atomic<int> inFlight { 0 };
    double lastPruneMs = 0.0;

    std::unique_ptr<PlaneDecoder> serviceDecoder;     // unthreaded: the caller's
    std::vector<std::unique_ptr<Worker>> workers;
    std::unique_ptr<Dispatcher> dispatcher;
};

/** The process-wide loader every StreamPort and the shared store use; created with the first user. */
std::shared_ptr<Loader> sharedLoader();

/** A port on a given loader (tests and AgateMeasure); makeStreamPort() uses the shared one. */
std::unique_ptr<StreamPort> makeStreamPort (std::shared_ptr<Loader>);

/** Where a stream from playFrom runs (NOTES.md, Rings, Start and Stop): [first, stop) forward, [stop, first) in reverse. */
struct StreamSpan
{
    std::int64_t first = 0, stop = 0;
};

StreamSpan streamSpan (const SampleData&, std::int64_t playFrom, int direction) noexcept;

} // namespace agate::stream
