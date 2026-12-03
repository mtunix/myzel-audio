// Underruns and the audio thread (../../src/dsp/stream/NOTES.md, Underrun, The audio thread never
// waits): the engine's margin fades before the data run out and counts once, a pitch jump past the
// margin is a hard underrun, no free ring plays the head, offline rendering waits and plays every
// frame, and nothing on the audio side allocates.

#include "StreamHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace agate::stream;
using namespace agate::stream::testing;

namespace
{
    LoaderOptions unthreaded()
    {
        LoaderOptions o;
        o.threaded = false;
        return o;
    }

    int reachAt (double ratio) { return std::min (392, (int) std::ceil (16.0 * std::max (1.0, ratio))); }

    TestVoice::Params paramsFor (const TestFile& f, const SampleData& d, double ratio, int direction = 1)
    {
        TestVoice::Params p;
        p.file = &f;
        p.data = &d;
        p.start = 0;
        p.end = f.frames();
        p.direction = direction;
        p.ratio = ratio;
        p.reach = reachAt (ratio);
        return p;
    }

    void runToEnd (TestVoice& v, int maxTicks = 10000000)
    {
        for (int i = 0; i < maxTicks && v.active(); ++i)
            v.tick();
    }
} // namespace

TEST_CASE ("Underrun: the margin starts the fade while the data last, and counts once", "[underrun]")
{
    const auto ratio = GENERATE (0.5, 1.0, 2.0, 4.0, 7.9);
    const auto direction = GENERATE (1, -1);
    INFO ("ratio " << ratio << ", direction " << direction);

    Rig rig (unthreaded());
    auto& f = rig.add (makeTestFile ("margin", 100000, 2, 90u));
    auto plan = headPlan (4096);
    if (direction < 0)
        plan.resident = { { 100000 - 4096, 100000 } };
    auto data = rig.load (f, plan);
    auto& pool = rig.makePool (2);

    // The loader never runs: the ring stays empty, and the voice lives on the head alone.
    TestVoice v;
    v.start (paramsFor (f, *data, ratio, direction), *rig.port, &pool);
    REQUIRE (v.streamRing() != nullptr);
    runToEnd (v);

    CHECK (v.counts().underruns == 1);
    CHECK (v.counts().hardUnderruns == 0);
    CHECK (v.counts().mismatches == 0);
    CHECK (v.counts().framesChecked > 0);

    // It faded inside the head, not past it.
    const auto travelled = direction > 0 ? v.position() : 100000 - 1 - v.position();
    CHECK (travelled < 4096 + padFrames);
    CHECK (travelled > 4096 - 1.25 * ratio * (16 + 96) - 2 * reachAt (ratio) - ratio * 16);
}

TEST_CASE ("Underrun: a pitch jump past the margin inside the fade runs out of data: a hard underrun", "[underrun]")
{
    Rig rig (unthreaded());
    auto& f = rig.add (makeTestFile ("hard", 100000, 1, 91u));
    auto data = rig.load (f, headPlan (4096));
    auto& pool = rig.makePool (1);

    TestVoice v;
    v.start (paramsFor (f, *data, 1.0), *rig.port, &pool);
    while (v.active() && ! v.fading())
        v.tick();
    REQUIRE (v.fading());

    v.setRatio (20.0);
    runToEnd (v);
    CHECK (v.counts().underruns == 1);
    CHECK (v.counts().hardUnderruns == 1);
    CHECK (v.counts().mismatches == 0);
}

TEST_CASE ("Underrun: without a free ring a voice plays its head and fades at its end", "[underrun][queues]")
{
    Rig rig (unthreaded());
    auto& f = rig.add (makeTestFile ("noring", 100000, 1, 92u));
    auto data = rig.load (f, headPlan (4096));
    auto& pool = rig.makePool (1);

    TestVoice taken, starved;
    taken.start (paramsFor (f, *data, 1.0), *rig.port, &pool);
    starved.start (paramsFor (f, *data, 1.0), *rig.port, &pool);
    CHECK (starved.streamRing() == nullptr);
    CHECK (starved.counts().noRing == 1);

    runToEnd (starved);
    CHECK (starved.counts().underruns == 1);
    CHECK (starved.counts().hardUnderruns == 0);
    taken.finish();
}

TEST_CASE ("Underrun: offline, a voice waits for a slow reader and plays every frame as the instant reader does", "[underrun]")
{
    auto render = [] (double delayMs, std::int64_t failFrom)
    {
        LoaderOptions options;
        options.workers = 2;
        Rig rig (options);
        auto& f = rig.add (makeTestFile ("offline", 300000, 2, 93u));
        auto data = rig.load (f, headPlan (4096));
        f.faults->delayMs = delayMs;
        f.faults->failFrom = failFrom;
        auto& pool = rig.makePool (2);

        TestVoice v;
        auto p = paramsFor (f, *data, 2.0);
        p.offline = true;
        v.start (p, *rig.port, &pool);
        runToEnd (v);
        return v.counts();
    };

    const auto instant = render (0.0, -1);
    const auto slow = render (12.0, -1);
    CHECK (slow.offlineWaits > 0);
    CHECK (slow.underruns == 0);
    CHECK (slow.hardUnderruns == 0);
    CHECK (slow.mismatches == 0);
    CHECK (slow.framesChecked == instant.framesChecked);
    CHECK (instant.underruns == 0);
    CHECK (instant.framesChecked >= 2 * (300000 - 64));

    // A file that fails does not hang the offline render: the voice fades.
    const auto failing = render (0.0, 100000);
    CHECK (failing.underruns == 1);
    CHECK (failing.hardUnderruns == 0);
    CHECK (failing.mismatches == 0);
}

TEST_CASE ("Realtime: the counter sees an allocation on its thread", "[realtime]")
{
    static int* volatile sink = nullptr;
    setCountingAllocations (true);
    sink = new int (3);
    setCountingAllocations (false);
    delete sink;
    CHECK (countedAllocations() == 1);
}

TEST_CASE ("Realtime: streaming voices start, read, keep, publish, fade and stop without allocating", "[realtime]")
{
    LoaderOptions options;
    options.workers = 2;
    Rig rig (options);
    std::vector<std::shared_ptr<const SampleData>> data;
    for (int i = 0; i < 4; ++i)
    {
        auto& f = rig.add (makeTestFile ("rt" + juce::String (i), 200000, 2, 100u + (std::uint32_t) i));
        f.faults->jitterMs = 2.0;
        data.push_back (rig.load (f, headPlan (8192)));
    }
    auto& pool = rig.makePool (16 + 32);

    std::vector<TestVoice> voices (16);
    VoiceCounts total;
    PacedRun run;
    run.seconds = 2.0;
    run.run ([&] (int block, double)
             {
                 for (size_t i = 0; i < voices.size(); ++i)
                 {
                     auto& v = voices[i];
                     if (! v.active() && (block + (int) i) % 7 == 0)
                     {
                         total.add (v.counts());
                         const auto k = (block + (int) i) % 4;
                         auto p = paramsFor (*rig.files[(size_t) k], *data[(size_t) k], 0.75 + 0.1 * (double) (i % 8));
                         p.lengthSamples = 48000;
                         v = TestVoice();
                         v.start (p, *rig.port, &pool);
                     }
                     for (int t = 0; t < run.blockSamples / TestVoice::tickSamples; ++t)
                         v.tick();
                 }
             });

    for (auto& v : voices)
    {
        v.finish();
        total.add (v.counts());
    }

    INFO ("worst block " << run.worstBlockMs << " ms, late " << run.worstLateMs << " ms");
    CHECK (run.allocations == 0);
    CHECK (total.mismatches == 0);
    CHECK (total.hardUnderruns == 0);
    CHECK (total.framesChecked > 0);
}
