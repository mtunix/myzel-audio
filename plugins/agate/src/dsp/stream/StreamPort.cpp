#include "dsp/stream/Loader.h"
#include "dsp/stream/Realtime.h"

#include <algorithm>
#include <thread>

namespace agate::stream
{

StreamSpan streamSpan (const SampleData& data, std::int64_t playFrom, int direction) noexcept
{
    const Region* home = nullptr;
    for (int i = 0; i < data.numRegions; ++i)
    {
        const auto& r = data.regions[(size_t) i];
        if (playFrom >= r.first && playFrom < r.first + r.count)
            home = &r;
    }

    // Each end overlaps the resident run beside it by 2P, so a window crossing over finds one whole run.
    StreamSpan span;
    if (direction >= 0)
    {
        const auto homeEnd = home != nullptr ? home->first + home->count : playFrom;
        span.first = homeEnd - padFrames;
        span.stop = data.frames + padFrames;
        for (int i = 0; i < data.numRegions; ++i)
            if (const auto& r = data.regions[(size_t) i]; r.first >= homeEnd)
                span.stop = std::min (span.stop, r.first + padFrames);
        span.stop = std::max (span.stop, span.first);
    }
    else
    {
        const auto homeFirst = home != nullptr ? home->first : playFrom + 1;
        span.first = homeFirst + padFrames;
        span.stop = -padFrames;
        for (int i = 0; i < data.numRegions; ++i)
            if (const auto& r = data.regions[(size_t) i]; r.first + r.count <= homeFirst)
                span.stop = std::max (span.stop, r.first + r.count - padFrames);
        span.stop = std::min (span.stop, span.first);
    }

    return span;
}

namespace
{
    /** The audio thread's side of a start or restart: the stream fields inside the generation's sequence count. */
    void writeStream (StreamRing& ring, const SampleData& data, std::int64_t playFrom, int direction) noexcept
    {
        const auto span = streamSpan (data, playFrom, direction);
        const auto generation = ring.generation.load (std::memory_order_relaxed);

        ring.generation.store (generation + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);

        ring.sample.store (&data, std::memory_order_relaxed);
        ring.firstFrame.store (span.first, std::memory_order_relaxed);
        ring.stopFrame.store (span.stop, std::memory_order_relaxed);
        ring.direction.store (direction >= 0 ? 1 : -1, std::memory_order_relaxed);
        ring.lo.store (span.first, std::memory_order_relaxed);
        ring.hi.store (span.first, std::memory_order_relaxed);
        ring.rate.store (0.0f, std::memory_order_relaxed);
        ring.readFrame.store (playFrom, std::memory_order_relaxed);

        ring.generation.store (generation + 2, std::memory_order_release);
    }

    class Port final : public StreamPort
    {
    public:
        explicit Port (std::shared_ptr<Loader> l) : loader (std::move (l)) {}

        std::shared_ptr<RingPool> makeRingPool (int numRings, double highestFileRate) override
        {
            if (numRings <= 0)
                return {};

            const auto frames = ringFramesFor (highestFileRate);
            if (auto pool = lastPool.lock(); pool != nullptr && pool->size() == numRings && pool->ringFrames() == frames)
                return pool;

            auto pool = std::make_shared<RingPool> (loader, numRings, frames);
            lastPool = pool;
            return pool;
        }

        std::int64_t memoryBytes (const RingPool& pool) const override { return pool.memoryBytes(); }

        bool allRingsFree (const RingPool& pool) const override { return pool.allFree(); }

        void syncWithLoader() override { loader->waitForRound(); }

        StreamRing* startStream (RingPool& pool, const SampleData& data, std::int64_t playFrom, int direction) noexcept AGATE_NONBLOCKING override
        {
            auto* ring = pool.acquire();
            if (ring == nullptr)
                return nullptr;

            writeStream (*ring, data, playFrom, direction);
            ring->state.store (StreamRing::State::active, std::memory_order_release);
            return ring;
        }

        void restartStream (StreamRing& ring, std::int64_t playFrom, int direction) noexcept AGATE_NONBLOCKING override
        {
            const auto* data = ring.sample.load (std::memory_order_relaxed);
            if (data != nullptr && ring.state.load (std::memory_order_relaxed) == StreamRing::State::active)
                writeStream (ring, *data, playFrom, direction);
        }

        void stopStream (StreamRing& ring) noexcept AGATE_NONBLOCKING override
        {
            if (ring.state.load (std::memory_order_relaxed) == StreamRing::State::active)
                ring.state.store (StreamRing::State::stopping, std::memory_order_release);
        }

        bool waitForData (const SampleView& view, std::int64_t frame, int direction, std::int64_t count) noexcept override
        {
            // The kernel reads up to padFrames past the position the engine asks from; a ring holds
            // at most half its frames ahead of a voice that keeps padFrames behind it.
            auto* ring = view.streamRing();
            count += padFrames;
            if (ring != nullptr)
                count = std::min (count, ring->frames / 2);

            for (;;)
            {
                if (view.availableFrom (frame, direction) >= count)
                    return true;

                if (ring == nullptr || ring->state.load (std::memory_order_acquire) != StreamRing::State::active || ring->failed())
                    return false;

                // The stream is complete: what is missing lies beyond it, and the player ends there.
                const auto stop = ring->stopFrame.load (std::memory_order_relaxed);
                if (ring->direction.load (std::memory_order_relaxed) > 0 ? ring->hi.load (std::memory_order_acquire) >= stop
                                                                           : ring->lo.load (std::memory_order_acquire) <= stop)
                    return true;

                std::this_thread::sleep_for (std::chrono::milliseconds (1));
            }
        }

    private:
        std::shared_ptr<Loader> loader;
        std::weak_ptr<RingPool> lastPool;       // weak: when no snapshot streams any more, its rings are freed
    };
} // namespace

std::unique_ptr<StreamPort> makeStreamPort (std::shared_ptr<Loader> loader) { return std::make_unique<Port> (std::move (loader)); }

std::unique_ptr<StreamPort> makeStreamPort() { return makeStreamPort (sharedLoader()); }

} // namespace agate::stream
