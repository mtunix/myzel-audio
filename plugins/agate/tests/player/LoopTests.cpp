// Loops and release to end (NOTES.md, Loops, Release to end, Gates: 5 periodic; M1 test plan
// [loops], [release]).

#include "PlayerHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>

using namespace agate;
using namespace agate::testing;
using player::LoopMode;

namespace
{
    constexpr std::int64_t period = 96, loopAt = 9600;

    /** A cosine of period 96 frames, one period tiled, so the file is exactly periodic in float. */
    const TestSample& periodicFile()
    {
        static const TestSample file = []
        {
            const std::int64_t n = 800000;
            std::vector<float> x ((size_t) n);
            for (std::int64_t i = 0; i < n; ++i)
                x[(size_t) i] = (float) (0.5 * std::cos (2.0 * std::numbers::pi * (double) (((i - loopAt) % period + period) % period) / (double) period));
            return TestSample ({ x }, 48000.0);
        }();
        return file;
    }

    /** Two sines that never repeat within the file, so a wrong frame shows. */
    std::vector<float> plainSignal (std::int64_t n, double a = 0.4)
    {
        std::vector<float> x ((size_t) n);
        for (std::int64_t i = 0; i < n; ++i)
            x[(size_t) i] = (float) (a * std::sin (0.0123 * (double) i) + 0.1 * std::sin (0.71 * (double) i + 0.2));
        return x;
    }

    double maxDifference (const std::vector<float>& a, const std::vector<float>& b)
    {
        double worst = 0.0;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
            worst = std::max (worst, (double) std::abs (a[i] - b[i]));
        return worst;
    }

    std::vector<float> renderPeriodic (Tier tier, double r, const player::LoopSpec& loop, std::int64_t total, const Drive* drive = nullptr)
    {
        const auto& file = periodicFile();
        auto region = wholeRegion (file);
        region.loop = loop;
        Voice v (kernelsFor (48000.0), file, region, tier, r, 0, player::toPos (0.37));
        Drive d = drive != nullptr ? *drive : Drive {};
        d.ratioAtTick = [r] (std::int64_t) { return r; };
        d.block = 256;
        return run (v.player, total, d)[0];
    }

    /** Counts the backward jumps of a forward voice's position, sample by sample. */
    struct PositionTrace
    {
        std::vector<Pos> positions;
    };

    PositionTrace trace (player::ZonePlayer& p, std::int64_t total, double r, std::int64_t releaseAt = -1)
    {
        PositionTrace t;
        std::array<float, 2> sample {};
        std::array<float*, 2> out { sample.data(), sample.data() + 1 };
        for (std::int64_t n = 0; n < total && ! p.finished(); ++n)
        {
            if (n % player::tickSamples == 0)
                p.beginTick (r);
            if (n == releaseAt)
                p.release();
            p.render (out.data(), 1);
            t.positions.push_back (p.position());
        }
        return t;
    }
}

TEST_CASE ("Gate 5: loops over periodic material are invisible", "[loops]")
{
    std::printf ("\nGate 5, periodic material: max |looped − unlooped| (dB re 0.5); loop of five periods from a peak, start fraction 0.37:\n");
    std::printf ("  %-8s %6s  %-14s %-22s %s\n", "tier", "ratio", "forward X = 0", "forward X = 240, equal", "alternate (peak to trough)");

    for (const auto tier : { Tier::standard, Tier::high, Tier::render })
        for (const double r : { 0.5, 0.97, 1.0, 1.5, 2.71, 4.3, 7.9 })
        {
            const auto total = (std::int64_t) 40000;
            const auto ref = renderPeriodic (tier, r, {}, total);

            player::LoopSpec forward;
            forward.mode = LoopMode::forward;
            forward.start = loopAt;
            forward.end = loopAt + 5 * period;
            const auto hard = renderPeriodic (tier, r, forward, total);

            forward.crossfade = 240;
            const auto faded = renderPeriodic (tier, r, forward, total);

            player::LoopSpec alternate;
            alternate.mode = LoopMode::alternate;
            alternate.start = loopAt;
            alternate.end = loopAt + 4 * period + period / 2 + 1;       // last frame at a trough
            const auto turned = renderPeriodic (tier, r, alternate, total);

            const auto dHard = maxDifference (hard, ref), dFaded = maxDifference (faded, ref), dTurned = maxDifference (turned, ref);
            std::printf ("  %-8s %6.2f  %-14s %7.1f %14s %s\n", tierName (tier), r, juce::exactlyEqual (dHard, 0.0) ? "bit-exact" : "DIFFERS",
                         toDb (dFaded / 0.5), "", juce::exactlyEqual (dTurned, 0.0) ? "bit-exact" : juce::String (toDb (dTurned / 0.5), 1).toRawUTF8());
            INFO (tierName (tier) << ", r " << r);
            CHECK (juce::exactlyEqual (dHard, 0.0));
            CHECK (toDb (dFaded / 0.5) <= -130.0);
            CHECK (toDb (dTurned / 0.5) <= -115.0);
        }
}

TEST_CASE ("Loops: a loop moved while it plays is taken at the pass and stays seamless", "[loops]")
{
    // Loop position and length moved by whole periods every tick (much faster than any modulation): with
    // X = 0 the output is still the unlooped file to the bit, with a crossfade within its rounding.
    for (const auto tier : { Tier::standard, Tier::high })
        for (const double r : { 0.5, 1.0, 2.71 })
            for (const std::int64_t x : { 0, 240 })
            {
                const std::int64_t total = 40000;
                const auto ref = renderPeriodic (tier, r, {}, total);

                player::LoopSpec loop;
                loop.mode = LoopMode::forward;
                loop.start = loopAt;
                loop.end = loopAt + 5 * period;
                loop.crossfade = x;

                Drive d;
                d.atSample = [loop] (player::ZonePlayer& p, std::int64_t n) mutable
                {
                    if (n % player::tickSamples != 0)
                        return;
                    const auto tick = n / player::tickSamples;
                    auto moved = loop;
                    moved.start = loopAt + period * (3 + (tick * 7) % 11);
                    moved.end = moved.start + period * (3 + (tick * 5) % 6);
                    p.setLoop (moved);
                };
                const auto y = renderPeriodic (tier, r, loop, total, &d);
                INFO (tierName (tier) << ", r " << r << ", X " << x);
                if (x == 0)
                    CHECK (juce::exactlyEqual (maxDifference (y, ref), 0.0));
                else
                    CHECK (toDb (maxDifference (y, ref) / 0.5) <= -130.0);
            }
}

TEST_CASE ("Loops: an edit waits for the pass; a run-up takes it at once", "[loops]")
{
    TestSample file ({ plainSignal (100000) }, 48000.0);
    auto region = wholeRegion (file);
    region.loop.mode = LoopMode::forward;
    region.loop.start = 10000;
    region.loop.end = 20000;

    // In the run-up (before both loops) a new loop applies at once.
    {
        Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.0);
        auto moved = region.loop;
        moved.start = 12000;
        moved.end = 15000;
        v.player.setLoop (moved);
        CHECK (v.player.loopInForce().start == 12000);
    }

    // Inside the loop it waits for the seam.
    Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.0, 15000);
    auto moved = region.loop;
    moved.start = 11000;
    moved.end = 18000;
    v.player.setLoop (moved);
    CHECK (v.player.loopInForce().start == 10000);

    Drive d;
    run (v.player, 4999, d);
    CHECK (v.player.loopInForce().end == 20000);
    run (v.player, 2, d);
    CHECK (v.player.loopInForce().start == 11000);
    CHECK (v.player.loopInForce().end == 18000);
    CHECK (v.player.position() == player::wholePos (11000) + player::posOne);
}

TEST_CASE ("Loops: crossfade and loop points are clamped to the zone and the resident frames", "[loops]")
{
    TestSample file ({ plainSignal (100000) }, 48000.0);
    auto region = wholeRegion (file);
    region.start = 5000;
    region.loop.mode = LoopMode::forward;
    region.loop.start = 6000;
    region.loop.end = 9000;
    region.loop.crossfade = 5000;

    Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.0);
    CHECK (v.player.loopInForce().crossfade == 1000);         // min (le − ls, ls − start)

    region.loop.mode = LoopMode::reverse;
    region.end = 9500;
    Voice r (kernelsFor (48000.0), file, region, Tier::standard, 1.0);
    CHECK (r.player.loopInForce().crossfade == 500);          // reverse reads after le: end − le

    region.loop.mode = LoopMode::alternate;
    Voice a (kernelsFor (48000.0), file, region, Tier::standard, 1.0);
    CHECK (a.player.loopInForce().crossfade == 0);

    // A head and a loop region resident, the loop asked to reach past the loop region.
    file.setRegions ({ { 0, 4096 }, { 40000, 10000 } });
    auto streamed = wholeRegion (file);
    streamed.loop.mode = LoopMode::forward;
    streamed.loop.start = 41000;
    streamed.loop.end = 60000;
    streamed.loop.crossfade = 3000;
    Voice s (kernelsFor (48000.0), file, streamed, Tier::standard, 1.0);
    CHECK (s.player.loopInForce().start == 41000);
    CHECK (s.player.loopInForce().end == 50000);
    CHECK (s.player.loopInForce().crossfade == 1000);
    file.setRegions ({ { 0, file.frames() } });
}

TEST_CASE ("Loops: alternate turning frames play once", "[loops]")
{
    TestSample file ({ plainSignal (20000) }, 48000.0);
    auto region = wholeRegion (file);
    region.loop.mode = LoopMode::alternate;
    region.loop.start = 1000;
    region.loop.end = 1010;
    Voice v (kernelsFor (48000.0), file, region, Tier::high, 1.0, 995);
    Drive d;
    const auto y = run (v.player, 40, d)[0];

    const std::vector<int> frames { 995, 996, 997, 998, 999, 1000, 1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009,
                                    1008, 1007, 1006, 1005, 1004, 1003, 1002, 1001, 1000, 1001, 1002 };
    for (size_t i = 0; i < frames.size(); ++i)
    {
        INFO ("sample " << i);
        CHECK (std::memcmp (&y[i], &file.channel (0)[(size_t) frames[i]], sizeof (float)) == 0);
    }
}

TEST_CASE ("Loops: a reversed zone loops as the forward zone of the reversed file", "[loops]")
{
    // Kernels are symmetric, so p = start + end − 1 − q reads the reversed file; the tables' rounding
    // is not, so fractional positions agree within it, whole ones at r = 1 to the bit.
    const std::int64_t n = 60000;
    auto x = plainSignal (n);
    std::vector<float> reversedSignal (x.rbegin(), x.rend());
    TestSample file ({ x }, 48000.0), mirrored ({ reversedSignal }, 48000.0);

    struct Case
    {
        LoopMode mode;
        std::int64_t crossfade;
    };
    for (const auto c : { Case { LoopMode::forward, 0 }, Case { LoopMode::forward, 700 }, Case { LoopMode::reverse, 0 }, Case { LoopMode::reverse, 700 },
                          Case { LoopMode::alternate, 0 } })
        for (const double r : { 1.0, 0.73, 2.3 })
        {
            player::PlayRegion a;
            a.start = 2000;
            a.end = 50000;
            a.reverse = true;
            a.loop.mode = c.mode;
            a.loop.start = 20000;
            a.loop.end = 30000;
            a.loop.crossfade = c.crossfade;

            player::PlayRegion b = a;
            b.reverse = false;
            b.start = n - a.end;
            b.end = n - a.start;
            b.loop.start = n - a.loop.end;
            b.loop.end = n - a.loop.start;

            Voice va (kernelsFor (48000.0), file, a, Tier::standard, r);
            Voice vb (kernelsFor (48000.0), mirrored, b, Tier::standard, r);
            Drive d;
            d.ratioAtTick = [r] (std::int64_t) { return r; };
            const auto ya = run (va.player, 120000, d)[0];
            const auto yb = run (vb.player, 120000, d)[0];
            INFO ("mode " << (int) c.mode << ", X " << c.crossfade << ", r " << r);
            if (juce::exactlyEqual (r, 1.0))
                CHECK (juce::exactlyEqual (maxDifference (ya, yb), 0.0));
            else
                CHECK (maxDifference (ya, yb) < 1.0e-6);
            CHECK (va.player.looping());
        }
}

TEST_CASE ("Loops: a seam without a crossfade plays as the loop baked into the file", "[loops][seambuffer]")
{
    // The seam buffer (NOTES.md, Loops): the looped voice reads the frames before the seam joined to those
    // it lands on, plane O remade across the join as the loader makes it, so it renders what a file holding
    // the loop's passes end to end renders, to the bit, at every ratio and tier.
    constexpr std::int64_t ls = 20000, le = 23111, passes = 40;
    const auto left = plainSignal (60000), right = plainSignal (60000, 0.3);
    std::vector<std::vector<float>> baked (2);
    for (size_t c = 0; c < 2; ++c)
    {
        const auto& x = c == 0 ? left : right;
        baked[c].assign (x.begin(), x.begin() + le);
        for (int k = 0; k < passes; ++k)
            baked[c].insert (baked[c].end(), x.begin() + ls, x.begin() + le);
    }
    TestSample file ({ left, right }, 48000.0), bakedFile (baked, 48000.0);

    for (const auto tier : allTiers)
        for (const double r : { 0.5, 0.73, 0.97, 1.0, 1.5, 2.71, 4.3, 7.9 })
        {
            auto looped = wholeRegion (file);
            looped.start = 15000;
            looped.loop.mode = LoopMode::forward;
            looped.loop.start = ls;
            looped.loop.end = le;
            auto plain = wholeRegion (bakedFile);
            plain.start = 15000;

            Voice a (kernelsFor (48000.0), file, looped, tier, r, 0, player::toPos (0.37));
            Voice b (kernelsFor (48000.0), bakedFile, plain, tier, r, 0, player::toPos (0.37));
            Drive d;
            d.ratioAtTick = [r] (std::int64_t) { return r; };
            const auto total = (std::int64_t) ((double) (le - 15000 + 12 * (le - ls)) / r);
            const auto ya = run (a.player, total, d);
            const auto yb = run (b.player, total, d);
            INFO (tierName (tier) << ", r " << r);
            CHECK (a.player.looping());
            CHECK (juce::exactlyEqual (maxDifference (ya[0], yb[0]), 0.0));
            CHECK (juce::exactlyEqual (maxDifference (ya[1], yb[1]), 0.0));
        }
}

TEST_CASE ("Loops: a loop moved at every pass under a vibrato plays as its passes baked end to end", "[loops][seambuffer]")
{
    // Each pass's seam joins the loop it leaves to the one it lands on: the passes the voice took, written
    // one after another into a file and played without a loop at the same ratios, render the same samples.
    const auto x = plainSignal (80000);
    TestSample file ({ x }, 48000.0);
    auto region = wholeRegion (file);
    region.loop.mode = LoopMode::forward;
    region.loop.start = 20000;
    region.loop.end = 26000;

    const auto ratio = [] (std::int64_t tick) { return 0.6 * std::exp2 (std::sin (0.01 * (double) tick) / 12.0); };
    constexpr std::int64_t total = 120000;

    Voice v (kernelsFor (48000.0), file, region, Tier::standard, ratio (0));
    std::vector<std::pair<std::int64_t, std::int64_t>> seams;      // (at, land) per pass, file frames
    Pos last = v.player.position();
    std::int64_t lastEnd = v.player.loopInForce().end;
    Drive d;
    d.block = 1;
    d.ratioAtTick = ratio;
    d.atSample = [&] (player::ZonePlayer& p, std::int64_t n)
    {
        if (p.position() < last)
            seams.emplace_back (lastEnd, p.loopInForce().start);
        last = p.position();
        lastEnd = p.loopInForce().end;
        if (n % 4096 == 0)
        {
            player::LoopSpec moved;
            moved.mode = LoopMode::forward;
            moved.start = 20000 + 37 * (n / 4096 % 9);
            moved.end = 26000 - 53 * (n / 4096 % 7);
            p.setLoop (moved);
        }
    };
    const auto y = run (v.player, total, d)[0];
    REQUIRE (seams.size() >= 8);

    std::vector<float> baked (x.begin(), x.begin() + seams[0].first);
    for (size_t k = 0; k < seams.size(); ++k)
    {
        const auto to = k + 1 < seams.size() ? seams[k + 1].first : (std::int64_t) x.size();
        baked.insert (baked.end(), x.begin() + seams[k].second, x.begin() + to);
    }
    TestSample bakedFile ({ baked }, 48000.0);
    Voice b (kernelsFor (48000.0), bakedFile, wholeRegion (bakedFile), Tier::standard, ratio (0));
    Drive plain;
    plain.ratioAtTick = ratio;
    const auto yb = run (b.player, total, plain)[0];

    // The last pass's seam lies past the render, so the baked file ends with the file after it.
    INFO (seams.size() << " passes");
    CHECK (juce::exactlyEqual (maxDifference (y, yb), 0.0));
}

//==============================================================================
TEST_CASE ("Release: play to end leaves a forward loop at the next pass", "[release]")
{
    TestSample file ({ plainSignal (60000) }, 48000.0);
    auto region = wholeRegion (file);
    region.loop.mode = LoopMode::forward;
    region.loop.start = 10000;
    region.loop.end = 20000;
    region.loop.crossfade = 1000;
    region.playToEnd = true;

    Voice v (kernelsFor (48000.0), file, region, Tier::high, 1.5, 0, player::toPos (0.25));
    const auto t = trace (v.player, 2000000, 1.5, 30000);
    int wrapsAfter = 0;
    for (size_t i = 30001; i < t.positions.size(); ++i)
        wrapsAfter += t.positions[i] < t.positions[i - 1] ? 1 : 0;
    CHECK (wrapsAfter == 0);
    CHECK (v.player.finished());
    CHECK (t.positions.back() >= player::wholePos (60000) - player::toPos (1.5));
}

TEST_CASE ("Release: a release inside a crossfade completes that wrap, then leaves", "[release]")
{
    TestSample file ({ plainSignal (60000) }, 48000.0);
    auto region = wholeRegion (file);
    region.loop.mode = LoopMode::forward;
    region.loop.start = 10000;
    region.loop.end = 20000;
    region.loop.crossfade = 1000;
    region.playToEnd = true;

    // At r = 1 from 0: the first crossfade runs over samples 19000 … 19999.
    Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.0);
    const auto t = trace (v.player, 200000, 1.0, 19500);
    int wrapsAfter = 0;
    for (size_t i = 19501; i < t.positions.size(); ++i)
        wrapsAfter += t.positions[i] < t.positions[i - 1] ? 1 : 0;
    CHECK (wrapsAfter == 1);
    CHECK (v.player.finished());
}

TEST_CASE ("Release: play to end in reverse and alternate loops", "[release]")
{
    TestSample file ({ plainSignal (60000) }, 48000.0);
    auto region = wholeRegion (file);
    region.loop.start = 10000;
    region.loop.end = 20000;
    region.playToEnd = true;

    // Reverse: leaves at ls moving backwards and plays on to the zone's start.
    region.loop.mode = LoopMode::reverse;
    region.loop.crossfade = 500;
    {
        Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.3);
        const auto t = trace (v.player, 400000, 1.3, 25000);
        CHECK (v.player.finished());
        CHECK (v.player.direction() == -1);
        CHECK (t.positions.back() < player::wholePos (1));
    }

    // Alternate: leaves at its next forward pass of le − 1 and plays on to the end.
    region.loop.mode = LoopMode::alternate;
    region.loop.crossfade = 0;
    {
        Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.3);
        const auto t = trace (v.player, 400000, 1.3, 25000);
        CHECK (v.player.finished());
        CHECK (v.player.direction() == 1);
        CHECK (t.positions.back() >= player::wholePos (60000) - player::toPos (1.3));
    }

    // Without play to end a release leaves the voice looping.
    region.playToEnd = false;
    {
        Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.3);
        trace (v.player, 300000, 1.3, 25000);
        CHECK_FALSE (v.player.finished());
        CHECK (v.player.looping());
    }
}

TEST_CASE ("Fades: raised cosines by position, gain skipped outside them", "[loops]")
{
    TestSample file ({ std::vector<float> (20000, 0.5f) }, 48000.0);
    auto region = wholeRegion (file);
    region.start = 1000;
    region.end = 11000;
    region.fadeIn = 100;
    region.fadeOut = 200;

    Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.0);
    Drive d;
    const auto y = run (v.player, 10100, d)[0];
    CHECK (juce::exactlyEqual (y[0], 0.0f));
    CHECK (std::abs (y[50] - 0.25f) < 1.0e-6f);
    CHECK (std::memcmp (&y[100], &file.channel (0)[1100], sizeof (float)) == 0);
    CHECK (std::memcmp (&y[9799], &file.channel (0)[10799], sizeof (float)) == 0);
    CHECK (std::abs (y[9900] - 0.25f) < 1.0e-6f);
    CHECK (y[9999] > 0.0f);
    CHECK (juce::exactlyEqual (y[10000], 0.0f));

    // At half speed the fade covers twice the samples: it scales with the pitch.
    Voice slow (kernelsFor (48000.0), file, region, Tier::standard, 0.5);
    Drive half;
    half.ratioAtTick = [] (std::int64_t) { return 0.5; };
    const auto z = run (slow.player, 400, half)[0];
    CHECK (std::abs (z[100] - 0.25f) < 1.0e-5f);
}

TEST_CASE ("Loops: the crossfade shapes at their midpoint", "[loops]")
{
    // A constant file: in the crossfade the output is (g_out + g_in) · 0.5, at t = 0.5 halfway through.
    TestSample file ({ std::vector<float> (40000, 0.5f) }, 48000.0);
    auto region = wholeRegion (file);
    region.loop.mode = LoopMode::forward;
    region.loop.start = 10000;
    region.loop.end = 20000;
    region.loop.crossfade = 1000;

    struct Case
    {
        player::LoopCrossfadeShape shape;
        float correlation;
        double expected;
    };
    const double root = std::sqrt (0.5);
    for (const auto c : { Case { player::LoopCrossfadeShape::equalGain, 1.0f, 0.5 }, Case { player::LoopCrossfadeShape::equalPower, 1.0f, root },
                          Case { player::LoopCrossfadeShape::correlated, 1.0f, 0.5 }, Case { player::LoopCrossfadeShape::correlated, 0.0f, root } })
    {
        region.loop.shape = c.shape;
        region.loop.correlation = c.correlation;
        Voice v (kernelsFor (48000.0), file, region, Tier::standard, 1.0, 18000);
        Drive d;
        const auto y = run (v.player, 2000, d)[0];
        INFO ("shape " << (int) c.shape << ", r " << c.correlation);
        CHECK (std::abs (y[1500] - c.expected) < 1.0e-6);
        CHECK (juce::exactlyEqual (y[999], 0.5f));
        CHECK (std::abs (y[1999] - 0.5) < 1.0e-3);
    }
}
