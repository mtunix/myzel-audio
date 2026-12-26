#include "dsp/stream/Loader.h"

#include <algorithm>
#include <cmath>
#include <thread>

namespace agate::stream
{

namespace
{
    double nowMs() noexcept { return juce::Time::getMillisecondCounterHiRes(); }

    constexpr int largestJobFrames = 65536;     // two chunks of a 96 kHz ring

    /** Reads the stream fields between two equal, even generations; false while the audio thread writes them. */
    bool readStream (const StreamRing& ring, std::uint32_t& generation, std::int64_t& stop, int& direction, const SampleData*& sample) noexcept
    {
        const auto before = ring.generation.load (std::memory_order_acquire);
        if ((before & 1u) != 0)
            return false;

        stop = ring.stopFrame.load (std::memory_order_relaxed);
        direction = ring.direction.load (std::memory_order_relaxed);
        sample = ring.sample.load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        generation = ring.generation.load (std::memory_order_relaxed);
        return generation == before;
    }

    bool streams (const StreamRing& ring, std::uint32_t generation) noexcept
    {
        return ring.state.load (std::memory_order_acquire) == StreamRing::State::active
            && ring.generation.load (std::memory_order_acquire) == generation;
    }
} // namespace

std::int64_t ringFramesFor (double fileRate) noexcept
{
    // A header's rate is only a number: past 768 kHz the ring stops growing with it (NOTES.md, Rings).
    const auto needed = 0.6 * fileRate;
    std::int64_t f = 8192;
    while (f < largestRingFrames && (double) f < needed)
        f *= 2;
    return f;
}

int defaultWorkerCount() noexcept
{
    return std::clamp ((int) std::thread::hardware_concurrency() / 4, 2, 4);
}

//==============================================================================
FileEntry::FileEntry (SampleSource s, std::shared_ptr<ReaderSource> r) : source (std::move (s)), readers (std::move (r)) {}

std::unique_ptr<FrameReader> FileEntry::takeReader()
{
    {
        const std::lock_guard<std::mutex> guard (lock);
        if (! cache.empty())
        {
            auto reader = std::move (cache.back().reader);
            cache.pop_back();
            return reader;
        }
    }

    ++openCount;
    return readers != nullptr ? readers->open (source) : nullptr;
}

void FileEntry::returnReader (std::unique_ptr<FrameReader> reader, int maxCached)
{
    if (reader == nullptr)
        return;

    std::unique_ptr<FrameReader> dropped;
    const std::lock_guard<std::mutex> guard (lock);
    cache.push_back ({ std::move (reader), nowMs() });
    if ((int) cache.size() > maxCached)
    {
        dropped = std::move (cache.front().reader);
        cache.erase (cache.begin());
    }
}

void FileEntry::pruneReaders (double olderThanMs)
{
    std::vector<Cached> dropped;
    const std::lock_guard<std::mutex> guard (lock);
    for (auto it = cache.begin(); it != cache.end();)
    {
        if (it->lastUse < olderThanMs)
        {
            dropped.push_back (std::move (*it));
            it = cache.erase (it);
        }
        else
        {
            ++it;
        }
    }
}

int FileEntry::cachedReaders() const
{
    const std::lock_guard<std::mutex> guard (lock);
    return (int) cache.size();
}

//==============================================================================
std::vector<FrameRange> mergeRanges (std::vector<FrameRange> ranges, std::int64_t frames, std::int64_t mergeGap)
{
    for (auto& r : ranges)
    {
        r.first = std::clamp<std::int64_t> (r.first, 0, frames);
        r.end = std::clamp<std::int64_t> (r.end, 0, frames);
    }

    ranges.erase (std::remove_if (ranges.begin(), ranges.end(), [] (const FrameRange& r) { return r.end <= r.first; }), ranges.end());
    std::sort (ranges.begin(), ranges.end(), [] (const FrameRange& a, const FrameRange& b) { return a.first < b.first; });

    std::vector<FrameRange> merged;
    for (const auto& r : ranges)
    {
        if (! merged.empty() && r.first - merged.back().end < mergeGap)
            merged.back().end = std::max (merged.back().end, r.end);
        else
            merged.push_back (r);
    }

    while ((int) merged.size() > maxRegions)
    {
        size_t nearest = 0;
        for (size_t i = 1; i + 1 < merged.size(); ++i)
            if (merged[i + 1].first - merged[i].end < merged[nearest + 1].first - merged[nearest].end)
                nearest = i;

        merged[nearest].end = std::max (merged[nearest].end, merged[nearest + 1].end);
        merged.erase (merged.begin() + (std::ptrdiff_t) nearest + 1);
    }

    return merged;
}

//==============================================================================
LoadTask::LoadTask (std::shared_ptr<SampleData> d, std::vector<FrameRange> p, bool whole, std::int64_t wholeUpTo, Done onDone)
    : data (std::move (d)), plan (std::move (p)), wholeFile (whole), wholeFileUpTo (wholeUpTo), done (std::move (onDone))
{
}

bool LoadTask::step (const LoaderOptions& options, PlaneDecoder& decoder)
{
    auto* file = fileOf (*data);
    auto* storage = static_cast<SampleStorage*> (data->storage.get());

    // Nobody but this task holds the version any more (an edit replaced it): stop decoding.
    if (data.use_count() == 1)
    {
        finish (options, "abandoned");
        return true;
    }

    if (! laidOut)
    {
        reader = file != nullptr ? file->takeReader() : nullptr;
        if (reader == nullptr)
        {
            finish (options, "cannot open the file");
            return true;
        }

        if (! (reader->sampleRate > 0.0) || reader->lengthInFrames < 0 || reader->numChannels <= 0)
        {
            finish (options, "the file has no audio");
            return true;
        }

        const auto frames = reader->lengthInFrames;
        const auto channels = storedChannels (reader->numChannels);
        const auto chunk = chunkFramesFor (ringFramesFor (reader->sampleRate));
        const auto whole = wholeFile || frames <= wholeFileUpTo;
        const auto regions = mergeRanges (whole ? std::vector<FrameRange> { { 0, frames } } : plan, frames, chunk);

        std::int64_t floats = 0;
        for (const auto& r : regions)
            floats += (r.end - r.first + 2 * padFrames) * channels * 2;

        // Written in full by the steps below, so every page is touched before `ready`.
        storage->planes.assign ((size_t) floats, 0.0f);

        auto* at = storage->planes.data();
        data->numRegions = (int) regions.size();
        for (size_t i = 0; i < regions.size(); ++i)
        {
            auto& laid = data->regions[i];
            laid.first = regions[i].first;
            laid.count = regions[i].end - regions[i].first;
            const auto length = laid.count + 2 * padFrames;
            for (int c = 0; c < channels; ++c)
            {
                laid.even[(size_t) c] = at + padFrames;
                laid.odd[(size_t) c] = at + length + padFrames;
                at += 2 * length;
            }

            // A mono file stays mono; channel 1 reads channel 0 for a caller that asks anyway.
            if (channels == 1)
            {
                laid.even[1] = laid.even[0];
                laid.odd[1] = laid.odd[0];
            }
        }

        data->fileRate = reader->sampleRate;
        data->channels = channels;
        data->frames = frames;
        data->wholeFile = regions.size() == 1 && regions[0].first == 0 && regions[0].end == frames;
        data->residentBytes = floats * (std::int64_t) sizeof (float);

        laidOut = true;
        region = 0;
        carry.reset();
        if (regions.empty())
        {
            finish (options, {});
            return true;
        }

        cursor = data->regions[0].first - padFrames;
        return false;
    }

    const auto& r = data->regions[(size_t) region];
    const auto end = r.readableEnd();
    const auto n = (int) std::min<std::int64_t> (decoder.capacity(), end - cursor);

    if (! decoder.decode (*reader, data->channels, cursor, n, 1, carry))
    {
        // A reader that failed is not cached again.
        reader.reset();
        finish (options, "a read failed");
        return true;
    }

    for (int c = 0; c < data->channels; ++c)
    {
        auto* e = const_cast<float*> (r.even[(size_t) c]) + (cursor - r.first);
        auto* o = const_cast<float*> (r.odd[(size_t) c]) + (cursor - r.first);
        std::copy_n (decoder.even (c), n, e);
        std::copy_n (decoder.odd (c), n, o);
    }

    cursor += n;
    if (cursor < end)
        return false;

    if (++region == data->numRegions)
    {
        finish (options, {});
        return true;
    }

    cursor = data->regions[(size_t) region].readableFirst();
    return false;
}

void LoadTask::finish (const LoaderOptions& options, juce::String error)
{
    if (auto* file = fileOf (*data); file != nullptr && reader != nullptr)
        file->returnReader (std::move (reader), options.maxReadersPerFile);

    if (error.isEmpty())
        data->ready.store (true, std::memory_order_release);

    if (done)
        done (data, error);
}

//==============================================================================
RingPool::RingPool (std::shared_ptr<Loader> owner, int numRings, std::int64_t ringFrames)
    : loader (std::move (owner)), frames (ringFrames), numSlots (std::max (0, numRings)), slots (std::make_unique<Slot[]> ((size_t) numSlots))
{
    jassert (frames > ringGuardFrames && (frames & (frames - 1)) == 0);

    const auto perPlane = (size_t) (frames + ringGuardFrames);
    memory.assign (perPlane * 4 * (size_t) numSlots, 0.0f);

    auto* at = memory.data();
    for (int i = 0; i < numSlots; ++i)
    {
        auto& ring = slots[(size_t) i].ring;
        ring.frames = frames;
        for (size_t c = 0; c < 2; ++c)
        {
            ring.even[c] = at;
            ring.odd[c] = at + perPlane;
            at += 2 * perPlane;
        }
    }

    loader->addPool (*this);
}

RingPool::~RingPool()
{
    loader->removePool (*this);
}

StreamRing* RingPool::acquire() noexcept
{
    for (int k = 0; k < numSlots; ++k)
    {
        const auto i = (nextHint + k) % numSlots;
        auto& ring = slots[(size_t) i].ring;
        if (ring.state.load (std::memory_order_acquire) == StreamRing::State::free)
        {
            nextHint = (i + 1) % numSlots;
            return &ring;
        }
    }

    // None free: take back a ring this thread stopped and the loader has not freed yet. With no job in
    // flight nothing writes it, and no job is issued for a stopped ring; the exchange settles a race
    // with the dispatcher, which frees stopped rings the same way (NOTES.md, Rings, Reclaim).
    for (int k = 0; k < numSlots; ++k)
    {
        const auto i = (nextHint + k) % numSlots;
        auto& slot = slots[(size_t) i];
        auto expected = StreamRing::State::stopping;
        if (! slot.busy.load (std::memory_order_acquire)
            && slot.ring.state.compare_exchange_strong (expected, StreamRing::State::free, std::memory_order_acq_rel))
        {
            nextHint = (i + 1) % numSlots;
            return &slot.ring;
        }
    }

    return nullptr;
}

bool RingPool::allFree() const noexcept
{
    for (int i = 0; i < numSlots; ++i)
        if (slots[(size_t) i].ring.state.load (std::memory_order_acquire) != StreamRing::State::free)
            return false;

    return true;
}

//==============================================================================
class Loader::Worker final : public juce::Thread
{
public:
    Worker (Loader& l, int index) : juce::Thread ("Agate loader " + juce::String (index + 1)), owner (l), decoder (l.decoderFrames()) {}

    bool isIdle() const noexcept { return ! hasJob.load (std::memory_order_acquire); }

    void give (Job j)
    {
        job = std::move (j);
        hasJob.store (true, std::memory_order_release);
        notify();
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            if (! hasJob.load (std::memory_order_acquire))
            {
                wait (100);
                continue;
            }

            owner.run (job, decoder);
            job = {};
            hasJob.store (false, std::memory_order_release);
            owner.wake();
        }
    }

private:
    Loader& owner;
    PlaneDecoder decoder;
    Job job;
    std::atomic<bool> hasJob { false };
};

class Loader::Dispatcher final : public juce::Thread
{
public:
    explicit Dispatcher (Loader& l) : juce::Thread ("Agate loader dispatcher"), owner (l) {}

    void run() override
    {
        std::vector<Job> jobs;
        std::vector<Worker*> idle;
        jobs.reserve (owner.workers.size());
        idle.reserve (owner.workers.size());

        while (! threadShouldExit())
        {
            {
                const std::lock_guard<std::mutex> guard (owner.lock);
                idle.clear();
                for (auto& w : owner.workers)
                    if (w->isIdle())
                        idle.push_back (w.get());

                jobs.clear();
                owner.dispatch ((int) idle.size(), jobs);
                for (size_t i = 0; i < jobs.size(); ++i)
                    idle[i]->give (std::move (jobs[i]));

                owner.collectRetired (freed);
            }

            freed.clear();

            // A timed wait: the audio thread never signals (NOTES.md, Loader pool); workers do when they finish.
            wait (1);
        }
    }

private:
    Loader& owner;
    std::vector<RetiredRings> freed;
};

//==============================================================================
Loader::Loader (LoaderOptions o) : opts (o)
{
    opts.workers = std::clamp (opts.workers, 1, maxLoaderWorkers);
    candidates.reserve (512);

    if (! opts.threaded)
    {
        serviceDecoder = std::make_unique<PlaneDecoder> (decoderFrames());
        return;
    }

    for (int i = 0; i < opts.workers; ++i)
        workers.push_back (std::make_unique<Worker> (*this, i));

    dispatcher = std::make_unique<Dispatcher> (*this);

    for (auto& w : workers)
        w->startThread (juce::Thread::Priority::high);
    dispatcher->startThread (juce::Thread::Priority::high);
}

Loader::~Loader()
{
    if (dispatcher != nullptr)
        dispatcher->stopThread (10000);

    for (auto& w : workers)
        w->signalThreadShouldExit();
    for (auto& w : workers)
    {
        w->notify();
        w->stopThread (10000);
    }
}

int Loader::decoderFrames() const noexcept
{
    return std::max (opts.loadStepFrames, largestJobFrames);
}

void Loader::wake() noexcept
{
    if (dispatcher != nullptr)
        dispatcher->notify();
}

void Loader::addPool (RingPool& pool)
{
    const std::lock_guard<std::mutex> guard (lock);
    pools.push_back (&pool);
}

void Loader::removePool (RingPool& pool)
{
    const std::lock_guard<std::mutex> guard (lock);
    pools.erase (std::remove (pools.begin(), pools.end(), &pool), pools.end());

    // Unregistered, no new job can start on it. A job still in flight (a read may block for long) keeps
    // the rings: the loader frees them once it returns, so the message thread never waits on I/O.
    if (std::any_of (pool.slots.get(), pool.slots.get() + pool.numSlots, [] (const RingPool::Slot& s) { return s.busy.load (std::memory_order_acquire); }))
    {
        retired.push_back ({ std::move (pool.slots), pool.numSlots, std::move (pool.memory) });
        return;
    }

    for (int i = 0; i < pool.numSlots; ++i)
        releaseReader (pool.slots[(size_t) i]);
}

void Loader::collectRetired (std::vector<RetiredRings>& out)
{
    for (auto it = retired.begin(); it != retired.end();)
    {
        if (std::any_of (it->slots.get(), it->slots.get() + it->numSlots, [] (const RingPool::Slot& s) { return s.busy.load (std::memory_order_acquire); }))
        {
            ++it;
            continue;
        }

        for (int i = 0; i < it->numSlots; ++i)
            releaseReader (it->slots[(size_t) i]);

        out.push_back (std::move (*it));
        it = retired.erase (it);
    }
}

void Loader::submit (std::shared_ptr<LoadTask> task)
{
    {
        const std::lock_guard<std::mutex> guard (lock);
        loads.push_back (std::move (task));
    }
    wake();
}

void Loader::registerFile (const std::shared_ptr<FileEntry>& file)
{
    const std::lock_guard<std::mutex> guard (lock);
    files.push_back (file);
}

bool Loader::idle() const
{
    const std::lock_guard<std::mutex> guard (lock);
    return loads.empty() && inFlight.load() == 0;
}

void Loader::waitForRound()
{
    // Rounds run under the lock, and so does every read of a ring's SampleData (prepareSlot).
    const std::lock_guard<std::mutex> guard (lock);
}

bool Loader::service()
{
    jassert (! opts.threaded);

    std::vector<Job> jobs;
    std::vector<RetiredRings> freed;
    {
        const std::lock_guard<std::mutex> guard (lock);
        dispatch (opts.workers, jobs);
        collectRetired (freed);
    }

    for (auto& job : jobs)
        run (job, *serviceDecoder);

    return ! jobs.empty();
}

void Loader::serviceUntilIdle (int maxRounds)
{
    for (int i = 0; i < maxRounds && service(); ++i)
    {
    }
}

void Loader::pruneReaders (double now)
{
    files.erase (std::remove_if (files.begin(), files.end(), [] (const auto& f) { return f.expired(); }), files.end());
    for (auto& f : files)
        if (auto file = f.lock())
            file->pruneReaders (now - opts.readerExpiryMs);
}

void Loader::releaseReader (RingPool::Slot& slot)
{
    if (slot.reader != nullptr && slot.file != nullptr)
        slot.file->returnReader (std::move (slot.reader), opts.maxReadersPerFile);
    slot.reader.reset();
}

bool Loader::prepareSlot (RingPool::Slot& slot, std::uint32_t generation)
{
    std::uint32_t seen = 0;
    std::int64_t stop = 0;
    int direction = 1;
    const SampleData* sample = nullptr;
    if (! readStream (slot.ring, seen, stop, direction, sample) || seen != generation)
        return false;

    // The last read of the SampleData: the engine may free it once the ring is free (NOTES.md, Rings).
    auto file = sample != nullptr ? sharedFileOf (*sample) : nullptr;
    if (file != slot.file)
        releaseReader (slot);

    slot.knownGeneration = generation;
    slot.stop = stop;
    slot.direction = direction >= 0 ? 1 : -1;

    // The leading edge, not firstFrame: a chunk of the old stream that started exactly there was kept.
    slot.cursor = slot.direction > 0 ? slot.ring.hi.load (std::memory_order_acquire) : slot.ring.lo.load (std::memory_order_acquire);
    slot.channels = sample != nullptr ? sample->channels : 0;
    slot.file = std::move (file);
    slot.carry.reset();

    if (slot.file == nullptr || slot.channels <= 0)
        slot.ring.failedGeneration.store (generation, std::memory_order_release);

    return true;
}

void Loader::dispatch (int capacity, std::vector<Job>& out)
{
    const auto now = nowMs();
    if (now - lastPruneMs > 1000.0)
    {
        pruneReaders (now);
        lastPruneMs = now;
    }

    candidates.clear();
    for (auto* pool : pools)
    {
        const auto ringFrames = pool->frames;
        const auto chunk = chunkFramesFor (ringFrames);
        const auto largest = std::min<std::int64_t> (chunk * std::max<std::int64_t> (1, opts.maxJobChunks), decoderFrames());

        for (int i = 0; i < pool->numSlots; ++i)
        {
            auto& slot = pool->slots[(size_t) i];
            auto& ring = slot.ring;
            if (slot.busy.load (std::memory_order_acquire))
                continue;

            const auto state = ring.state.load (std::memory_order_acquire);
            if (state == StreamRing::State::free)
                continue;

            if (state == StreamRing::State::stopping)
            {
                releaseReader (slot);
                slot.file.reset();
                slot.knownGeneration = 1;

                // The audio thread may have taken it back meanwhile (RingPool::acquire); it is then its stream.
                auto expected = StreamRing::State::stopping;
                ring.state.compare_exchange_strong (expected, StreamRing::State::free, std::memory_order_acq_rel);
                continue;
            }

            const auto generation = ring.generation.load (std::memory_order_acquire);
            if (generation != slot.knownGeneration && ! prepareSlot (slot, generation))
                continue;

            if (ring.failed())
                continue;

            const auto remaining = slot.direction > 0 ? slot.stop - slot.cursor : slot.cursor - slot.stop;
            if (remaining <= 0)
            {
                releaseReader (slot);
                continue;
            }

            const auto lo = ring.lo.load (std::memory_order_acquire);
            const auto hi = ring.hi.load (std::memory_order_acquire);
            const auto held = std::clamp<std::int64_t> (hi - lo, 0, ringFrames);
            const auto space = ringFrames - held;

            // Ahead of the voice: the rest of its head (the stream starts inside it) and the ring.
            const auto rate = (double) ring.rate.load (std::memory_order_relaxed);
            const auto reading = ring.readFrame.load (std::memory_order_relaxed);
            const auto ahead = std::max<std::int64_t> (0, slot.direction > 0 ? hi - reading : reading - lo);
            const auto secondsToEmpty = rate > 0.0 ? (double) ahead / rate : 0.0;
            if (rate > 0.0 && secondsToEmpty < statistics.worstSecondsToEmpty.load (std::memory_order_relaxed))
                statistics.worstSecondsToEmpty.store (secondsToEmpty, std::memory_order_relaxed);

            std::int64_t frames = 0;
            if (remaining <= chunk)
                frames = space >= remaining ? remaining : 0;
            else
                frames = std::min ({ space / chunk * chunk, largest, remaining });

            if (frames <= 0)
                continue;

            const auto first = slot.direction > 0 ? slot.cursor : slot.cursor - frames;
            candidates.push_back ({ secondsToEmpty, &slot, first, (int) frames });
        }
    }

    std::stable_sort (candidates.begin(), candidates.end(), [] (const Candidate& a, const Candidate& b) { return a.secondsToEmpty < b.secondsToEmpty; });

    for (const auto& c : candidates)
    {
        if ((int) out.size() >= capacity)
            break;

        const auto& file = c.slot->file;
        if (file->busy.load (std::memory_order_acquire))
            continue;

        file->busy.store (true, std::memory_order_relaxed);
        c.slot->busy.store (true, std::memory_order_relaxed);
        ++inFlight;
        out.push_back ({ c.slot, nullptr, file, c.first, c.frames, c.slot->knownGeneration });
    }

    for (const auto& load : loads)
    {
        if ((int) out.size() >= capacity)
            break;

        auto file = sharedFileOf (*load->data);
        if (load->busy.load (std::memory_order_acquire) || file == nullptr || file->busy.load (std::memory_order_acquire))
            continue;

        file->busy.store (true, std::memory_order_relaxed);
        load->busy.store (true, std::memory_order_relaxed);
        ++inFlight;
        out.push_back ({ nullptr, load, file, 0, 0, 0 });
    }
}

void Loader::run (Job& job, PlaneDecoder& decoder)
{
    const auto started = nowMs();

    auto finished = false;
    if (job.load != nullptr)
    {
        ++statistics.loadSteps;
        finished = job.load->step (opts, decoder);
    }
    else
    {
        runStream (job, decoder);
    }

    statistics.busyMs.fetch_add (nowMs() - started, std::memory_order_relaxed);
    job.file->busy.store (false, std::memory_order_release);

    // Last: once its slot is free the dispatcher may let go of the ring, and its pool may be destroyed.
    if (job.load != nullptr)
    {
        if (finished)
        {
            const std::lock_guard<std::mutex> guard (lock);
            loads.erase (std::remove (loads.begin(), loads.end(), job.load), loads.end());
        }
        job.load->busy.store (false, std::memory_order_release);
    }
    else
    {
        job.slot->busy.store (false, std::memory_order_release);
    }

    --inFlight;
}

void Loader::runStream (Job& job, PlaneDecoder& decoder)
{
    auto& slot = *job.slot;
    auto& ring = slot.ring;

    if (! streams (ring, job.generation))
    {
        ++statistics.abandonedJobs;
        return;
    }

    if (slot.reader == nullptr)
        slot.reader = slot.file->takeReader();

    if (slot.reader == nullptr || ! decoder.decode (*slot.reader, slot.channels, job.first, job.frames, slot.direction, slot.carry))
    {
        // A failed reader is dropped, not cached; the voice fades on what it has.
        slot.reader.reset();
        ++statistics.readFailures;
        ring.failedGeneration.store (job.generation, std::memory_order_release);
        return;
    }

    if (! streams (ring, job.generation))
    {
        ++statistics.abandonedJobs;
        return;
    }

    const auto ringFrames = ring.frames;
    const auto firstSlot = ring.slotOf (job.first);
    const auto beforeWrap = (int) std::min<std::int64_t> (job.frames, ringFrames - firstSlot);

    auto copy = [&] (const float* from, float* plane)
    {
        std::copy_n (from, beforeWrap, plane + firstSlot);
        std::copy_n (from + beforeWrap, job.frames - beforeWrap, plane);

        // The mirrored guard: slots below G also live at F + slot, so every window up to G is contiguous.
        if (firstSlot < ringGuardFrames)
            std::copy_n (from, std::min<std::int64_t> (beforeWrap, ringGuardFrames - firstSlot), plane + ringFrames + firstSlot);
        if (beforeWrap < job.frames)
            std::copy_n (from + beforeWrap, std::min (job.frames - beforeWrap, ringGuardFrames), plane + ringFrames);
    };

    for (int c = 0; c < slot.channels; ++c)
    {
        copy (decoder.even (c), ring.even[(size_t) c]);
        copy (decoder.odd (c), ring.odd[(size_t) c]);
    }

    // Publish only on the stream it was read for: a restart moved the edge, and the exchange fails.
    auto published = false;
    if (slot.direction > 0)
    {
        auto expected = job.first;
        published = ring.hi.compare_exchange_strong (expected, job.first + job.frames, std::memory_order_release, std::memory_order_relaxed);
    }
    else
    {
        auto expected = job.first + job.frames;
        published = ring.lo.compare_exchange_strong (expected, job.first, std::memory_order_release, std::memory_order_relaxed);
    }

    if (! published || ring.generation.load (std::memory_order_acquire) != job.generation)
    {
        ++statistics.abandonedJobs;
        return;
    }

    slot.cursor = slot.direction > 0 ? job.first + job.frames : job.first;
    ++statistics.streamJobs;
    statistics.streamFrames += (std::uint64_t) job.frames;

    if (slot.cursor == slot.stop)
        releaseReader (slot);
}

//==============================================================================
std::shared_ptr<Loader> sharedLoader()
{
    static std::mutex lock;
    static std::weak_ptr<Loader> shared;

    const std::lock_guard<std::mutex> guard (lock);
    auto loader = shared.lock();
    if (loader == nullptr)
    {
        loader = std::make_shared<Loader>();
        shared = loader;
    }
    return loader;
}

} // namespace agate::stream
