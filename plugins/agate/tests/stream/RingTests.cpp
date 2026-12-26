// Rings and views (../../src/dsp/stream/NOTES.md, Rings, What the player sees): the SPSC edges in both
// directions, the mirrored guard, the head-to-ring hand-over, streamed frames equal to resident ones,
// the generation and stop protocol, a full pool, and the audio side's calls never blocking.

#include "StreamHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdio>
#include <limits>
#include <random>

using namespace agate::stream;
using namespace agate::stream::testing;

namespace
{
    LoaderOptions unthreaded (int workers = 2)
    {
        LoaderOptions o;
        o.threaded = false;
        o.workers = workers;
        return o;
    }

    /** Every frame of the ring's valid run, both planes, against the reference; the number that differ. */
    long checkRing (const SampleView& view, const StreamRing& ring, const TestFile& file, int channels)
    {
        long bad = 0;
        const auto lo = ring.lo.load(), hi = ring.hi.load();
        for (auto f = lo; f < hi; ++f)
        {
            FrameRun run;
            if (! view.find (f, run))
            {
                ++bad;
                continue;
            }

            for (int c = 0; c < channels; ++c)
                if (! juce::exactlyEqual (*run.evenAt (c, f), referenceEven (file.reference, c, f))
                    || ! juce::exactlyEqual (*run.oddAt (c, f), referenceOdd (file.reference, c, f)))
                    ++bad;
        }
        return bad;
    }

    /** Every window of maxWindowFrames inside the ring's run is one contiguous run holding the right frames. */
    long checkWindows (const SampleView& view, const StreamRing& ring, const TestFile& file)
    {
        long bad = 0;
        const auto lo = ring.lo.load(), hi = ring.hi.load();
        for (auto a = lo; a + maxWindowFrames <= hi; ++a)
        {
            FrameRun run;
            if (! view.findWindow (a, a + maxWindowFrames, run) || run.first > a || run.end < a + maxWindowFrames)
            {
                ++bad;
                continue;
            }

            const auto last = a + maxWindowFrames - 1;
            if (! juce::exactlyEqual (*run.evenAt (1, last), referenceEven (file.reference, 1, last))
                || ! juce::exactlyEqual (*run.evenAt (0, a), referenceEven (file.reference, 0, a)))
                ++bad;
        }
        return bad;
    }
} // namespace

TEST_CASE ("Ring: the edges move forward and in reverse, every frame and every 801-frame window is the file's", "[ring][view]")
{
    const auto direction = GENERATE (1, -1);
    INFO ("direction " << direction);

    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("edges", 200000, 2, 21u));
    auto plan = headPlan (4096);
    if (direction < 0)
        plan.resident = { { 200000 - 4096, 200000 } };
    auto data = rig.load (file, plan);
    REQUIRE (data->isReady());

    auto& pool = rig.makePool (1);
    CHECK (pool.ringFrames() == 32768);
    const auto from = direction > 0 ? std::int64_t (0) : std::int64_t (199999);
    auto* ring = rig.port->startStream (pool, *data, from, direction);
    REQUIRE (ring != nullptr);
    CHECK (ring->firstFrame.load() == (direction > 0 ? 4096 - padFrames : 200000 - 4096 + padFrames));
    CHECK (ring->stopFrame.load() == (direction > 0 ? 200000 + padFrames : -padFrames));
    SampleView view (data.get(), ring);

    // The consumer walks the whole stream; every slot offset passes through the guard on the way.
    long bad = 0, badWindows = 0, steps = 0;
    auto pos = direction > 0 ? std::int64_t (4096) : std::int64_t (200000 - 4096 - 1);
    for (;;)
    {
        rig.loader->serviceUntilIdle();
        bad += checkRing (view, *ring, file, 2);
        badWindows += checkWindows (view, *ring, file);
        ++steps;

        CHECK (ring->hi.load() - ring->lo.load() <= ring->frames);

        if (direction > 0 ? ring->hi.load() >= 200000 + padFrames : ring->lo.load() <= -padFrames)
            break;

        pos += direction * 3001;
        view.keep (pos - padFrames, pos + padFrames + 1);
        REQUIRE (steps < 1000);
    }

    CHECK (bad == 0);
    CHECK (badWindows == 0);
    CHECK (rig.loader->stats().readFailures.load() == 0);
    rig.port->stopStream (*ring);
    rig.loader->serviceUntilIdle();
    CHECK (pool.allFree());
}

TEST_CASE ("View: the head hands over to the ring at every offset of their overlap", "[view]")
{
    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("handover", 100000, 2, 22u));
    constexpr std::int64_t head = 4096;
    auto data = rig.load (file, headPlan (head));
    REQUIRE (data->isReady());

    auto& pool = rig.makePool (1);
    auto* ring = rig.port->startStream (pool, *data, 0, 1);
    REQUIRE (ring != nullptr);
    rig.loader->serviceUntilIdle();
    SampleView view (data.get(), ring);

    // Every window that ends inside the head's padding or begins inside the ring, across the seam.
    long bad = 0;
    for (auto a = head - padFrames - maxWindowFrames; a <= head + padFrames; ++a)
    {
        FrameRun run;
        if (! view.findWindow (a, a + maxWindowFrames, run))
        {
            ++bad;
            continue;
        }

        for (auto f = a; f < a + maxWindowFrames; f += 50)
            if (! juce::exactlyEqual (*run.evenAt (0, f), referenceEven (file.reference, 0, f))
                || ! juce::exactlyEqual (*run.oddAt (1, f), referenceOdd (file.reference, 1, f)))
                ++bad;
    }
    CHECK (bad == 0);

    // availableFrom chains the head and the ring.
    CHECK (view.availableFrom (0, 1) == ring->hi.load());
}

TEST_CASE ("View: streamed frames equal the resident ones to the bit, both planes, in both directions", "[view][load]")
{
    const auto direction = GENERATE (1, -1);
    INFO ("direction " << direction);

    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("resident", 150000, 2, 23u));
    // The streamed version first: a whole one would hold its plan and be handed out instead.
    auto plan = headPlan (1000);
    if (direction < 0)
        plan.resident = { { 149000, 150000 } };
    auto streamed = rig.load (file, plan);
    REQUIRE (streamed->isReady());
    auto whole = rig.load (file, wholePlan());
    REQUIRE (whole->isReady());
    REQUIRE (streamed != whole);

    auto& pool = rig.makePool (1);
    auto* ring = rig.port->startStream (pool, *streamed, direction > 0 ? 0 : 149999, direction);
    REQUIRE (ring != nullptr);
    SampleView view (streamed.get(), ring);
    const auto& r = whole->regions[0];

    long bad = 0, compared = 0;
    std::int64_t done = direction > 0 ? ring->firstFrame.load() : ring->firstFrame.load() - 1;
    for (int step = 0; step < 1000; ++step)
    {
        rig.loader->serviceUntilIdle();
        const auto lo = ring->lo.load(), hi = ring->hi.load();
        for (; direction > 0 ? done < hi : done >= lo; done += direction)
        {
            FrameRun run;
            if (! view.find (done, run) || ! (done >= run.first && done < run.end))
            {
                ++bad;
                continue;
            }
            for (int c = 0; c < 2; ++c)
            {
                ++compared;
                if (std::memcmp (run.evenAt (c, done), r.even[(size_t) c] + (done - r.first), sizeof (float)) != 0
                    || std::memcmp (run.oddAt (c, done), r.odd[(size_t) c] + (done - r.first), sizeof (float)) != 0)
                    ++bad;
            }
        }

        if (direction > 0 ? hi >= 150000 + padFrames : lo <= -padFrames)
            break;
        view.keep (done - padFrames, done + padFrames + 1);
    }

    CHECK (bad == 0);
    CHECK (compared >= 2 * (150000 - 1000));
}

TEST_CASE ("Ring: the stream fields are published under the generation; a restart drops the chunk in flight", "[ring]")
{
    LoaderOptions options;
    options.workers = 2;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("generation", 300000, 2, 24u));
    auto data = rig.load (file, headPlan (4096));
    REQUIRE (data->isReady());

    auto& pool = rig.makePool (2);
    const auto reads = file.faults->reads.load();
    file.faults->hold();
    auto* ring = rig.port->startStream (pool, *data, 0, 1);
    REQUIRE (ring != nullptr);
    const auto g0 = ring->generation.load();
    CHECK ((g0 & 1u) == 0);

    // A job is now blocked inside a read for the first stream.
    for (int i = 0; i < 2000 && file.faults->reads.load() == reads; ++i)
        sleepMs (1.0);
    REQUIRE (file.faults->reads.load() > reads);

    rig.port->restartStream (*ring, 100000, 1);
    CHECK (ring->generation.load() == g0 + 2);
    CHECK (ring->lo.load() == 100000 - padFrames);
    CHECK (ring->hi.load() == 100000 - padFrames);

    file.faults->release();
    SampleView view (data.get(), ring);
    for (int i = 0; i < 5000 && ring->hi.load() < 100000 + 16000; ++i)
        sleepMs (1.0);

    CHECK (rig.loader->stats().abandonedJobs.load() >= 1);
    CHECK (ring->lo.load() == 100000 - padFrames);
    CHECK (ring->hi.load() > 100000);
    CHECK (checkRing (view, *ring, file, 2) == 0);

    rig.port->stopStream (*ring);
    for (int i = 0; i < 5000 && ! pool.allFree(); ++i)
        sleepMs (1.0);
    CHECK (pool.allFree());
}

TEST_CASE ("Ring: a stopped ring is never written again and goes free only after the loader lets go", "[ring][queues]")
{
    LoaderOptions options;
    options.workers = 2;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("stopped", 300000, 2, 25u));
    auto data = rig.load (file, headPlan (4096));
    REQUIRE (data->isReady());

    auto& pool = rig.makePool (1);
    auto* ring = rig.port->startStream (pool, *data, 0, 1);
    REQUIRE (ring != nullptr);
    for (int i = 0; i < 5000 && ring->hi.load() - ring->lo.load() < 16384; ++i)
        sleepMs (1.0);

    // Make room, block the next job inside its read, then stop the voice under it.
    const auto reads = file.faults->reads.load();
    file.faults->hold();
    SampleView (data.get(), ring).keep (ring->lo.load() + 20000, 0);
    for (int i = 0; i < 5000 && file.faults->reads.load() == reads; ++i)
        sleepMs (1.0);
    REQUIRE (file.faults->reads.load() > reads);

    rig.port->stopStream (*ring);
    CHECK (ring->state.load() == StreamRing::State::stopping);
    std::vector<float> before (ring->even[0], ring->even[0] + ring->frames + ringGuardFrames);
    const auto hiBefore = ring->hi.load();

    sleepMs (20.0);
    CHECK_FALSE (pool.allFree());     // the job still holds it

    file.faults->release();
    for (int i = 0; i < 5000 && ! pool.allFree(); ++i)
        sleepMs (1.0);
    CHECK (pool.allFree());
    CHECK (ring->hi.load() == hiBefore);
    CHECK (std::equal (before.begin(), before.end(), ring->even[0]));
    CHECK (rig.loader->stats().abandonedJobs.load() >= 1);
}

TEST_CASE ("Queues: start and stop never block or allocate; a full pool takes back stopped rings, then falls back to the head", "[queues][realtime]")
{
    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("pool", 100000, 1, 26u));
    auto data = rig.load (file, headPlan (4096));
    REQUIRE (data->isReady());
    auto& pool = rig.makePool (4);

    std::array<StreamRing*, 5> rings {};
    myzel::testing::CountAllocations starting;
    for (auto& r : rings)
        r = rig.port->startStream (pool, *data, 0, 1);
    starting.stop();
    CHECK (starting.count() == 0);
    CHECK (rings[3] != nullptr);
    CHECK (rings[4] == nullptr);
    CHECK_FALSE (rig.port->allRingsFree (pool));

    // A stopped ring the loader has not freed yet is taken back at once (no job holds it), as a new stream.
    myzel::testing::CountAllocations takingBack;
    for (int i = 0; i < 4; ++i)
        rig.port->stopStream (*rings[(size_t) i]);
    const auto back = rig.port->startStream (pool, *data, 60000, -1);
    takingBack.stop();
    CHECK (takingBack.count() == 0);
    REQUIRE (back != nullptr);
    CHECK (back->state.load() == StreamRing::State::active);
    CHECK (back->direction.load() == -1);
    CHECK_FALSE (rig.port->allRingsFree (pool));

    // The loader frees the three others and fills the one taken back for its new stream.
    rig.loader->service();
    CHECK (back->state.load() == StreamRing::State::active);
    int freeRings = 0;
    for (int i = 0; i < pool.size(); ++i)
        freeRings += pool.ring (i).state.load() == StreamRing::State::free ? 1 : 0;
    CHECK (freeRings == 3);
    rig.loader->serviceUntilIdle();
    SampleView view (data.get(), back);
    CHECK (view.availableFrom (60000, -1) > 0);

    rig.port->stopStream (*back);
    rig.loader->service();
    CHECK (rig.port->allRingsFree (pool));

    // Thousands of starts and stops between two loader rounds: nothing waits, nothing allocates, and a
    // stopped ring is reused at once.
    long started = 0, allocated = 0;
    for (int round = 0; round < 1000; ++round)
    {
        myzel::testing::CountAllocations counter;
        for (int i = 0; i < 6; ++i)
            if (auto* r = rig.port->startStream (pool, *data, 0, 1); r != nullptr)
            {
                ++started;
                rig.port->restartStream (*r, 50000, -1);
                rig.port->stopStream (*r);
            }
        counter.stop();
        allocated += counter.count();
        rig.loader->service();
    }
    CHECK (allocated == 0);
    CHECK (started == 6000);
    CHECK (rig.port->allRingsFree (pool));
}

TEST_CASE ("Ring: a voice racing the threaded loader never reads a frame that is not the file's", "[ring][stress]")
{
    LoaderOptions options;
    options.workers = 3;
    Rig rig (options);
    std::vector<std::shared_ptr<const SampleData>> data;
    for (int i = 0; i < 4; ++i)
    {
        auto& f = rig.add (makeTestFile ("stress" + juce::String (i), 400000, 2, 30u + (std::uint32_t) i));
        f.faults->jitterMs = 1.0;
        f.faults->shortFraction = i == 3 ? 0.3 : 1.0;
        SamplePlan plan;
        plan.resident = { { 0, 2048 }, { 200000, 202048 }, { 398000, 400000 } };
        data.push_back (rig.load (f, plan));
        REQUIRE (data.back()->isReady());
    }

    auto& pool = rig.makePool (12);

    struct Consumer
    {
        int file = 0, direction = 1;
        std::int64_t pos = 0;
        StreamRing* ring = nullptr;
    };

    std::mt19937 rng (77u);
    std::vector<Consumer> consumers (12);
    long frames = 0, bad = 0, restarts = 0;

    auto begin = [&] (Consumer& c)
    {
        c.file = (int) (rng() % 4);
        c.direction = (rng() & 1u) != 0 ? 1 : -1;
        const auto& d = *data[(size_t) c.file];
        const auto& region = d.regions[(size_t) (rng() % 3)];
        c.pos = region.first + (std::int64_t) (rng() % (std::uint32_t) region.count);
        c.ring = rig.port->startStream (pool, d, c.pos, c.direction);
    };

    for (auto& c : consumers)
        begin (c);

    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 3000.0;
    while (juce::Time::getMillisecondCounterHiRes() < deadline)
    {
        for (auto& c : consumers)
        {
            if (c.ring == nullptr)
            {
                begin (c);
                continue;
            }

            const auto& file = *rig.files[(size_t) c.file];
            SampleView view (data[(size_t) c.file].get(), c.ring);
            const auto avail = view.availableFrom (c.pos, c.direction);
            const auto step = std::min<std::int64_t> (avail - 1, 1 + (std::int64_t) (rng() % 700));

            if (step > 0)
            {
                const auto a = c.direction > 0 ? c.pos : c.pos - step + 1;
                FrameRun run;
                if (! view.findWindow (a, a + step, run))
                {
                    ++bad;
                }
                else
                {
                    for (auto f = a; f < a + step; ++f)
                    {
                        ++frames;
                        if (! juce::exactlyEqual (*run.evenAt (0, f), referenceEven (file.reference, 0, f))
                            || ! juce::exactlyEqual (*run.evenAt (1, f), referenceEven (file.reference, 1, f)))
                            ++bad;
                    }

                    if (! juce::exactlyEqual (*run.oddAt (1, a), referenceOdd (file.reference, 1, a)))
                        ++bad;
                }

                c.pos += c.direction * step;
                view.keep (c.pos - padFrames, c.pos + padFrames + 1);
            }

            const auto end = c.direction > 0 ? c.pos >= 400000 - 1 : c.pos <= 0;
            const auto roll = rng() % 1000u;
            if (end || roll < 3)
            {
                rig.port->stopStream (*c.ring);
                c.ring = nullptr;
            }
            else if (roll < 6)
            {
                // A play-to-end restart: from the end of a resident region, onwards.
                const auto& d = *data[(size_t) c.file];
                const auto& region = d.regions[(size_t) (rng() % 2)];
                c.direction = 1;
                c.pos = region.first + region.count - padFrames;
                rig.port->restartStream (*c.ring, c.pos, 1);
                ++restarts;
            }
        }
    }

    for (auto& c : consumers)
        if (c.ring != nullptr)
            rig.port->stopStream (*c.ring);
    for (int i = 0; i < 5000 && ! pool.allFree(); ++i)
        sleepMs (1.0);

    INFO (frames << " frames checked, " << restarts << " restarts, " << rig.loader->stats().streamJobs.load() << " jobs, "
                 << rig.loader->stats().abandonedJobs.load() << " abandoned");
    CHECK (frames > 1000000);
    CHECK (bad == 0);
    CHECK (pool.allFree());
    CHECK (rig.loader->stats().readFailures.load() == 0);
}

TEST_CASE ("Ring: a port hands its last pool out again while a snapshot holds it and it fits; an edit allocates no rings", "[ring]")
{
    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("reuse", 100000, 2, 31u));
    auto data = rig.load (file, headPlan (4096));
    REQUIRE (data->isReady());

    // Cap 64: 64 + 32 + 4 spare rings of 32 768 frames, both planes, stereo.
    constexpr int rings = 64 + 32 + spareRings;
    auto first = rig.port->makeRingPool (rings, 48000.0);
    REQUIRE (first != nullptr);
    const auto poolBytes = first->memoryBytes();
    CHECK (poolBytes == (long long) rings * 2 * 2 * (32768 + ringGuardFrames) * (long long) sizeof (float));
    CHECK (rig.port->memoryBytes (*first) == poolBytes);

    // A voice of the first snapshot streams while the next one is built.
    auto* ring = rig.port->startStream (*first, *data, 0, 1);
    REQUIRE (ring != nullptr);

    myzel::testing::CountAllocations rebuilding;
    auto second = rig.port->makeRingPool (rings, 48000.0);
    rebuilding.stop();
    CHECK (second == first);
    CHECK (rebuilding.bytes() == 0);
    std::printf ("Ring pool at cap 64: %.1f MiB per new pool; an edit that keeps cap and rate allocates %lld bytes for rings\n",
                 (double) poolBytes / 1048576.0, rebuilding.bytes());

    // The voice plays on in the shared pool, and a voice of the new snapshot takes another ring of it.
    auto* other = rig.port->startStream (*second, *data, 50000, 1);
    CHECK (other != nullptr);
    CHECK (other != ring);

    // A new cap or a faster file makes a new pool; the old one lives on while its snapshot does.
    auto bigger = rig.port->makeRingPool (128, 48000.0);
    CHECK (bigger != first);
    auto faster = rig.port->makeRingPool (128, 96000.0);
    CHECK (faster != bigger);
    CHECK (faster->ringFrames() == 65536);
    CHECK (rig.port->makeRingPool (128, 96000.0) == faster);

    // Once no snapshot holds it, the rings are freed and the next build allocates anew.
    const std::weak_ptr<RingPool> released = faster;
    faster.reset();
    CHECK (released.expired());
    auto again = rig.port->makeRingPool (128, 96000.0);
    CHECK (again != nullptr);

    rig.port->stopStream (*ring);
    rig.port->stopStream (*other);
    rig.loader->service();
    rig.port->syncWithLoader();
    CHECK (rig.port->allRingsFree (*second));
}

TEST_CASE ("Ring: a pool for slow files reports the memory it holds, at least 8192 frames a ring", "[ring]")
{
    Rig rig (unthreaded());
    constexpr int rings = 8;
    auto pool = rig.port->makeRingPool (rings, 6000.0);
    REQUIRE (pool != nullptr);
    CHECK (pool->ringFrames() == 8192);
    CHECK (rig.port->memoryBytes (*pool) == (long long) rings * 2 * 2 * (8192 + ringGuardFrames) * (long long) sizeof (float));
}

TEST_CASE ("Ring: no sample rate in a header makes a longer ring than a 768 kHz file's", "[ring][rates]")
{
    // Unchanged for the rates files have.
    CHECK (ringFramesFor (44100.0) == 32768);
    CHECK (ringFramesFor (96000.0) == 65536);
    CHECK (ringFramesFor (768000.0) == 524288);

    for (const auto rate : { 1.0e6, 100.0e6, 2147483647.0, 1.0e300, std::numeric_limits<double>::infinity() })
        CHECK (ringFramesFor (rate) == 524288);
    for (const auto rate : { 0.0, 1.0, 400.0, -1.0, std::numeric_limits<double>::quiet_NaN() })
        CHECK (ringFramesFor (rate) == 8192);
}
