// The unrolled zone timeline Flex's stretcher reads (src/dsp/flex/NOTES.md, Reading the source): each
// frame against a direct model of the player's passes, crossfades and fades.

#include "dsp/flex/Timeline.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using namespace agate;

namespace
{
    /** A whole-file sample whose frame f holds f + 1 on channel 0 and −(f + 1) on channel 1, both padded with zeros. */
    struct Ramp
    {
        std::vector<float> e0, e1, o;
        stream::SampleData data;

        explicit Ramp (std::int64_t frames)
        {
            const auto n = (size_t) (frames + 2 * stream::padFrames);
            e0.assign (n, 0.0f);
            e1.assign (n, 0.0f);
            o.assign (n, 0.0f);
            for (std::int64_t f = 0; f < frames; ++f)
            {
                e0[(size_t) (f + stream::padFrames)] = (float) (f + 1);
                e1[(size_t) (f + stream::padFrames)] = -(float) (f + 1);
            }

            data.fileRate = 48000.0;
            data.channels = 2;
            data.frames = frames;
            data.numRegions = 1;
            data.wholeFile = true;
            auto& r = data.regions[0];
            r.first = 0;
            r.count = frames;
            r.even = { e0.data() + stream::padFrames, e1.data() + stream::padFrames };
            r.odd = { o.data() + stream::padFrames, o.data() + stream::padFrames };
            data.ready.store (true);
        }

        stream::SampleView view() const { return { &data, nullptr }; }
    };

    /** The timeline's frames [u, u + n), channel 0, read in pieces of `step`. */
    std::vector<float> readAll (flex::Timeline& t, const stream::SampleView& v, std::int64_t u, int n, int step = 37)
    {
        std::vector<float> out ((size_t) n), right ((size_t) n);
        for (int k = 0; k < n; k += step)
        {
            const auto m = std::min (step, n - k);
            flex::Timeline::ReadResult r;
            REQUIRE (t.read (v, u + k, m, { out.data() + k, right.data() + k }, 2, r));
            for (int i = 0; i < m; ++i)
                REQUIRE (juce::exactlyEqual (right[(size_t) (k + i)], -out[(size_t) (k + i)]));
        }
        return out;
    }

    player::PlayRegion regionOf (std::int64_t start, std::int64_t end)
    {
        player::PlayRegion r;
        r.start = start;
        r.end = end;
        return r;
    }
} // namespace

TEST_CASE ("Flex timeline: a zone without a loop plays its frames once, then silence", "[flex][timeline]")
{
    const Ramp ramp (1000);
    flex::Timeline t;
    t.start (regionOf (100, 600), 20);
    REQUIRE (t.fileFrame (10) == 130);

    const auto out = readAll (t, ramp.view(), -50, 600);
    for (int k = 0; k < 600; ++k)
    {
        const auto u = k - 50;
        const auto expected = u < 0 || u >= 480 ? 0.0f : (float) (120 + u + 1);
        INFO ("u " << u);
        REQUIRE (juce::exactlyEqual (out[(size_t) k], expected));
    }
    REQUIRE (t.end() == 480);
}

TEST_CASE ("Flex timeline: a reverse zone counts from its end", "[flex][timeline]")
{
    const Ramp ramp (1000);
    auto r = regionOf (100, 600);
    r.reverse = true;
    flex::Timeline t;
    t.start (r, 0);

    const auto out = readAll (t, ramp.view(), 0, 520);
    for (int u = 0; u < 520; ++u)
        REQUIRE (juce::exactlyEqual (out[(size_t) u], (u < 500 ? (float) (599 - u + 1) : 0.0f)));
}

TEST_CASE ("Flex timeline: a forward loop repeats with its crossfade, the release plays out", "[flex][timeline]")
{
    const Ramp ramp (1000);
    auto r = regionOf (0, 800);
    r.loop.mode = player::LoopMode::forward;
    r.loop.start = 200;
    r.loop.end = 300;
    r.loop.crossfade = 40;
    r.loop.shape = player::LoopCrossfadeShape::equalGain;
    r.playToEnd = true;

    flex::Timeline t;
    t.start (r, 0);

    // Run-up [0, 300), then passes of [200, 300); the last 40 frames of each blend toward [160, 200).
    auto expected = [] (std::int64_t u)
    {
        const auto q = u < 300 ? u : 200 + (u - 300) % 100;
        if (q < 260)
            return (double) (q + 1);
        const auto tt = (double) (q - 260) / 40.0;
        return (1.0 - tt) * (double) (q + 1) + tt * (double) (q - 100 + 1);
    };

    const auto out = readAll (t, ramp.view(), 0, 1000);
    for (int u = 0; u < 1000; ++u)
    {
        INFO ("u " << u);
        REQUIRE (std::abs ((double) out[(size_t) u] - expected (u)) < 1.0e-3);
    }

    // Released inside pass 8 (u 1000 is q 200 + 0 of the pass starting at u 1000): that pass leaves at 300 and runs to 800.
    t.release();
    const auto tail = readAll (t, ramp.view(), 1000, 700);
    for (int k = 0; k < 700; ++k)
    {
        const auto q = 200 + k;
        INFO ("k " << k);
        REQUIRE (out.size() == 1000);
        REQUIRE (juce::exactlyEqual (tail[(size_t) k], (q < 800 ? (float) (q + 1) : 0.0f)));
    }
    REQUIRE (t.end() == 1600);
}

TEST_CASE ("Flex timeline: an alternate loop turns at both ends, each turning frame once", "[flex][timeline]")
{
    const Ramp ramp (100);
    auto r = regionOf (0, 100);
    r.loop.mode = player::LoopMode::alternate;
    r.loop.start = 10;
    r.loop.end = 14;

    flex::Timeline t;
    t.start (r, 8);

    // 8 9 10 11 12 13 | 12 11 10 | 11 12 13 | 12 11 10 …
    const std::vector<int> q { 8, 9, 10, 11, 12, 13, 12, 11, 10, 11, 12, 13, 12, 11, 10, 11 };
    const auto out = readAll (t, ramp.view(), 0, (int) q.size(), 3);
    for (size_t i = 0; i < q.size(); ++i)
        REQUIRE (juce::exactlyEqual (out[i], (float) (q[i] + 1)));
}

TEST_CASE ("Flex timeline: a reverse loop plays its passes backwards from the turn", "[flex][timeline]")
{
    const Ramp ramp (100);
    auto r = regionOf (0, 100);
    r.loop.mode = player::LoopMode::reverse;
    r.loop.start = 10;
    r.loop.end = 14;

    flex::Timeline t;
    t.start (r, 8);

    // Run-up 8 … 13, then backward passes 12 11 10, then 13 12 11 10 …
    const std::vector<int> q { 8, 9, 10, 11, 12, 13, 12, 11, 10, 13, 12, 11, 10, 13 };
    const auto out = readAll (t, ramp.view(), 0, (int) q.size(), 5);
    for (size_t i = 0; i < q.size(); ++i)
        REQUIRE (juce::exactlyEqual (out[i], (float) (q[i] + 1)));
}

TEST_CASE ("Flex timeline: fades follow the player's raised cosine", "[flex][timeline]")
{
    const Ramp ramp (1000);
    auto r = regionOf (0, 100);
    r.fadeIn = 10;
    r.fadeOut = 20;
    flex::Timeline t;
    t.start (r, 0);

    const auto out = readAll (t, ramp.view(), 0, 100);
    auto rc = [] (double x) { return 0.5 - 0.5 * std::cos (std::numbers::pi * x); };
    for (int q = 0; q < 100; ++q)
    {
        auto g = 1.0;
        if (q < 10)
            g *= rc (q / 10.0);
        if (q >= 80)
            g *= rc ((100 - q) / 20.0);
        REQUIRE (std::abs ((double) out[(size_t) q] - g * (q + 1)) < 1.0e-4);
    }
}

TEST_CASE ("Flex timeline: a frame not readable yet fails the read and names it", "[flex][timeline]")
{
    const Ramp ramp (1000);
    auto data = stream::SampleView { &ramp.data, nullptr };
    flex::Timeline t;
    t.start (regionOf (0, 5000), 0);

    std::vector<float> l (64), rr (64);
    flex::Timeline::ReadResult r;
    REQUIRE_FALSE (t.read (data, 1380, 64, { l.data(), rr.data() }, 2, r));
    REQUIRE (r.want.frame == 1400);
    REQUIRE (r.want.direction == 1);
}
