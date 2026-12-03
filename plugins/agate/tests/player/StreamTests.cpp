// What a streaming voice owes its ring (Player.h; ../../src/dsp/stream/NOTES.md, Rings, Underrun): it
// moves the trailing edge, publishes its rate per tick, counts the frames ahead of its kernel, and
// reads zeros and reports starved() where the data is not there.

#include "PlayerHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>

using namespace agate;
using namespace agate::testing;

namespace
{
    std::vector<float> ramp (std::int64_t n)
    {
        std::vector<float> x ((size_t) n);
        for (std::int64_t i = 0; i < n; ++i)
            x[(size_t) i] = (float) (0.25 * std::sin (0.01 * (double) i)) + 1.0e-3f * (float) (i % 7);
        return x;
    }

    void renderSamples (player::ZonePlayer& p, std::int64_t n, double ratio)
    {
        std::array<float, player::tickSamples> buffer {};
        std::array<float*, 2> out { buffer.data(), buffer.data() };
        for (std::int64_t i = 0; i < n; i += player::tickSamples)
        {
            p.beginTick (ratio);
            p.render (out.data(), player::tickSamples);
        }
    }
}

TEST_CASE ("Stream: the trailing edge follows the kernel, the rate is published per tick", "[stream]")
{
    TestSample file ({ ramp (100000) }, 44100.0);
    file.setRegions ({ { 0, 8192 } });
    TestRing ring (file, 131072, 8192 - stream::padFrames, 100000);
    Voice v (kernelsFor (48000.0), file, wholeRegion (file), Tier::standard, 0.75, 0, 0, ring.get());

    renderSamples (v.player, 32000, 0.75);
    const auto x = player::intOf (v.player.position());
    CHECK (juce::exactlyEqual (ring.get()->rate.load(), (float) (0.75 * 48000.0)));
    // keep() runs at each tick start, P behind the position of that tick.
    CHECK (ring.get()->lo.load() == x - (std::int64_t) (0.75 * 16) - stream::padFrames);
    CHECK (ring.get()->hi.load() == 100000);
}

TEST_CASE ("Stream: frames ahead count down, the ring's end starves the voice into zeros", "[stream]")
{
    TestSample file ({ ramp (60000) }, 48000.0);
    file.setRegions ({ { 0, 8192 } });
    TestRing ring (file, 65536, 8192 - stream::padFrames, 20000);
    Voice v (kernelsFor (48000.0), file, wholeRegion (file), Tier::standard, 1.0, 0, player::toPos (0.5), ring.get());

    // The 2× kernel reads 8 frames each side (the reach the player keeps).
    CHECK (v.player.framesAhead() == 20000 - 8 - 1);
    renderSamples (v.player, 4800, 1.0);
    CHECK (v.player.framesAhead() == 20000 - 8 - 1 - 4800);
    CHECK_FALSE (v.player.starved());

    std::vector<float> out (16000);
    float* chans[1] { out.data() };
    for (int i = 0; i < 16000; i += player::tickSamples)
    {
        v.player.beginTick (1.0);
        chans[0] = out.data() + i;
        v.player.render (chans, player::tickSamples);
    }
    CHECK (v.player.starved());
    CHECK (v.player.framesAhead() == 0);
    // Up to its last readable window the voice played on; after it, exact zeros.
    const auto lastGood = 20000 - 8 - 1 - 4800;
    CHECK (std::abs (out[(size_t) lastGood - 1]) > 0.0f);
    CHECK (std::all_of (out.begin() + lastGood + 1, out.end(), [] (float s) { return juce::exactlyEqual (s, 0.0f); }));
}

TEST_CASE ("Stream: a reversed zone streams downwards to the bit, its trailing edge from above", "[stream]")
{
    const juce::ScopedNoDenormals noDenormals;
    const std::int64_t frames = 40000, tail = 8192;
    TestSample file ({ ramp (frames) }, 48000.0);
    file.setRegions ({ { frames - tail, tail } });
    TestRing ring (file, 65536, -stream::padFrames, frames - tail + stream::padFrames);
    ring.get()->direction.store (-1);

    auto region = wholeRegion (file);
    region.reverse = true;
    Voice v (kernelsFor (48000.0), file, region, Tier::high, 1.0, 0, 0, ring.get());
    Drive d;
    d.block = 100;
    const auto out = run (v.player, frames, d)[0];
    bool same = true;
    for (std::int64_t i = 0; i < frames; ++i)
        same = same && std::memcmp (&out[(size_t) i], &file.channel (0)[(size_t) (frames - 1 - i)], sizeof (float)) == 0;
    CHECK (same);
    CHECK_FALSE (v.player.starved());
    CHECK (ring.get()->hi.load() < frames - tail);
}

TEST_CASE ("Stream: a loop inside resident frames never runs out", "[stream]")
{
    TestSample file ({ ramp (100000) }, 48000.0);
    file.setRegions ({ { 0, 8192 }, { 50000, 20000 } });
    TestRing ring (file, 65536, 8192 - stream::padFrames, 50000 + stream::padFrames);
    auto region = wholeRegion (file);
    region.loop.mode = player::LoopMode::forward;
    region.loop.start = 52000;
    region.loop.end = 60000;
    region.loop.crossfade = 1000;
    Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.0, 0, 0, ring.get());

    const auto before = v.player.framesAhead();
    CHECK (before == (std::int64_t) 1 << 40);       // the run-up and the loop are all readable now
    renderSamples (v.player, 200000, 1.0);
    CHECK (v.player.looping());
    CHECK_FALSE (v.player.starved());
    CHECK (v.player.framesAhead() == (std::int64_t) 1 << 40);
}
