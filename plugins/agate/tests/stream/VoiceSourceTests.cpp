// A voice's sample source (../../src/dsp/stream/VoiceSource.h) through its interface, on the real
// port: it streams only what is not resident, the play-to-end run-out restarts the ring from the end
// of the loop's resident region, the verdict on what is ahead is the engine's margin and is said
// once, a hard underrun is reported once, and the end stops the ring.

#include "StreamHarness.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate;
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

    /** What the engine's player would answer, as the test sets it. */
    class ScriptedPlayer final : public player::SamplePlayer
    {
    public:
        void start (const player::StartParams& s) noexcept override
        {
            started = s;
            ++starts;
        }
        void beginTick (double r) noexcept override { ratio = r; }
        void setLoop (const player::LoopSpec& l) noexcept override { loop = l; }
        void release() noexcept override { ++releases; }
        void render (float* const*, int) noexcept override {}
        bool finished() const noexcept override { return false; }
        int channels() const noexcept override { return 2; }
        player::Pos position() const noexcept override { return frame * player::posOne; }
        std::int64_t framesAhead() const noexcept override { return ahead; }
        bool starved() const noexcept override { return hungry; }

        player::StartParams started;
        player::LoopSpec loop;
        int starts = 0, releases = 0;
        double ratio = 1.0;
        std::int64_t frame = 0, ahead = 0;
        bool hungry = false;
    };

    struct Source
    {
        explicit Source (StreamPort& port)
        {
            auto p = std::make_unique<ScriptedPlayer>();
            player = p.get();
            source = VoiceSource (std::move (p), &port);
        }

        ScriptedPlayer* player = nullptr;
        VoiceSource source;
    };

    /** A zone over the whole file with a forward loop inside the second resident region, played to end. */
    player::StartParams loopedToEnd (std::int64_t frames, bool reverse)
    {
        player::StartParams s;
        s.region.start = 0;
        s.region.end = frames;
        s.region.reverse = reverse;
        s.region.loop.mode = player::LoopMode::forward;
        s.region.loop.start = 52000;
        s.region.loop.end = 58000;
        s.region.playToEnd = true;
        return s;
    }

    const Region& regionHolding (const SampleData& d, std::int64_t f)
    {
        for (int i = 0; i < d.numRegions; ++i)
            if (const auto& r = d.regions[(size_t) i]; f >= r.first && f < r.first + r.count)
                return r;
        FAIL ("no region holds frame " << f);
        return d.regions[0];
    }
}

TEST_CASE ("Source: a resident sample takes no ring; a streaming one does, and its end stops it", "[source]")
{
    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("source", 100000, 2, 41u));
    auto streaming = rig.load (file, headPlan (4096));
    auto whole = rig.load (file, wholePlan());
    REQUIRE (streaming->isReady());
    REQUIRE (whole->isReady());
    auto& pool = rig.makePool (2);

    Source s (*rig.port);
    CHECK_FALSE (s.source.open (*whole, &pool, 0, 1));
    CHECK_FALSE (s.source.streaming());

    REQUIRE (s.source.open (*streaming, &pool, 0, 1));
    s.source.start ({});
    CHECK (s.player->started.view.streamRing() != nullptr);
    CHECK (s.player->started.view.sample() == streaming.get());

    auto* ring = s.player->started.view.streamRing();
    s.source.stop();
    CHECK_FALSE (s.source.streaming());
    CHECK (ring->state.load() != StreamRing::State::active);

    CHECK_FALSE (s.source.open (*streaming, nullptr, 0, 1));
}

TEST_CASE ("Source: play to end restarts the ring from the end of the loop's resident region", "[source]")
{
    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("runout", 100000, 2, 42u));
    SamplePlan plan;
    plan.resident = { { 0, 4096 }, { 50000, 60000 } };
    auto data = rig.load (file, plan);
    REQUIRE (data->isReady());
    auto& pool = rig.makePool (2);

    SECTION ("forward")
    {
        Source s (*rig.port);
        REQUIRE (s.source.open (*data, &pool, 0, 1));
        s.source.start (loopedToEnd (file.frames(), false));
        auto* ring = s.player->started.view.streamRing();
        const auto g0 = ring->generation.load();

        s.source.release();
        CHECK (s.player->releases == 1);
        const auto& r = regionHolding (*data, 57999);
        CHECK (ring->generation.load() == g0 + 2);
        CHECK (ring->direction.load() == 1);
        CHECK (ring->firstFrame.load() == r.first + r.count - padFrames);
        s.source.stop();
    }

    SECTION ("reverse")
    {
        Source s (*rig.port);
        REQUIRE (s.source.open (*data, &pool, file.frames() - 1, -1));
        s.source.start (loopedToEnd (file.frames(), true));
        auto* ring = s.player->started.view.streamRing();
        const auto g0 = ring->generation.load();

        s.source.release();
        const auto& r = regionHolding (*data, 52000);
        CHECK (ring->generation.load() == g0 + 2);
        CHECK (ring->direction.load() == -1);
        CHECK (ring->firstFrame.load() == r.first + padFrames);
        s.source.stop();
    }

    SECTION ("no run-out: without play to end, without a loop, or when the loop's region reaches the zone's end")
    {
        auto withoutPlayToEnd = loopedToEnd (file.frames(), false);
        withoutPlayToEnd.region.playToEnd = false;
        auto withoutLoop = loopedToEnd (file.frames(), false);
        withoutLoop.region.loop.mode = player::LoopMode::off;
        auto endingInRegion = loopedToEnd (59000, false);

        for (const auto& params : { withoutPlayToEnd, withoutLoop, endingInRegion })
        {
            Source s (*rig.port);
            REQUIRE (s.source.open (*data, &pool, 0, 1));
            s.source.start (params);
            auto* ring = s.player->started.view.streamRing();
            const auto g0 = ring->generation.load();
            s.source.release();
            CHECK (s.player->releases == 1);
            CHECK (ring->generation.load() == g0);
            s.source.stop();
            rig.loader->service();
        }
    }
}

TEST_CASE ("Source: the verdict on what is ahead is the engine's margin, said once", "[source]")
{
    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("ahead", 100000, 2, 43u));
    auto streaming = rig.load (file, headPlan (4096));
    auto whole = rig.load (file, wholePlan());
    auto& pool = rig.makePool (2);

    Source s (*rig.port);
    REQUIRE (s.source.open (*streaming, &pool, 0, 1));
    player::StartParams params;
    params.region.end = file.frames();
    s.source.start (params);

    // ⌈1.25 · 1.5 · (16 + 96)⌉ = 210 frames.
    CHECK (framesNeeded (1.5, 96) == 210);
    s.player->frame = 1000;
    s.player->ahead = 210;
    CHECK (s.source.ahead (1.5, 96, false) == VoiceSource::Ahead::enough);
    s.player->ahead = 209;
    CHECK (s.source.ahead (1.5, 96, false) == VoiceSource::Ahead::fade);
    s.player->ahead = 0;
    CHECK (s.source.ahead (1.5, 96, false) == VoiceSource::Ahead::enough);

    // Near the zone's end without a loop, only the frames left are needed.
    REQUIRE (s.source.open (*streaming, &pool, 0, 1));
    s.source.start (params);
    s.player->frame = file.frames() - 50;
    s.player->ahead = 50;
    CHECK (s.source.ahead (1.5, 96, false) == VoiceSource::Ahead::enough);

    // Offline, past the head without a ring there is nothing to wait for: the voice fades.
    REQUIRE_FALSE (s.source.open (*streaming, nullptr, 0, 1));
    s.source.start (params);
    s.player->frame = 50000;
    s.player->ahead = 0;
    CHECK (s.source.ahead (1.5, 96, true) == VoiceSource::Ahead::fade);

    // A whole file always has enough.
    REQUIRE_FALSE (s.source.open (*whole, &pool, 0, 1));
    s.source.start (params);
    CHECK (s.source.ahead (1.5, 96, false) == VoiceSource::Ahead::enough);
    s.source.stop();
}

TEST_CASE ("Source: a hard underrun is reported once per note", "[source]")
{
    Rig rig (unthreaded());
    auto& file = rig.add (makeTestFile ("starved", 100000, 2, 44u));
    auto streaming = rig.load (file, headPlan (4096));
    auto& pool = rig.makePool (1);

    Source s (*rig.port);
    REQUIRE (s.source.open (*streaming, &pool, 0, 1));
    s.source.start ({});
    CHECK_FALSE (s.source.newlyStarved());
    s.player->hungry = true;
    CHECK (s.source.newlyStarved());
    CHECK_FALSE (s.source.newlyStarved());

    s.source.stop();
    rig.loader->service();
    REQUIRE (s.source.open (*streaming, &pool, 0, 1));
    CHECK (s.source.newlyStarved());
    s.source.stop();
}
