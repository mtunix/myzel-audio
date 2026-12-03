// Gate 1, the player's rows (NOTES.md, Gates): at r exactly 1 and a whole start, every tier, mono and
// stereo, forward and reversed, resident and streaming, the output is plane E to the bit, a −0.0 and a
// denormal included, with FTZ and DAZ on; exact zeros after the end.

#include "PlayerHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <random>

using namespace agate;
using namespace agate::testing;

namespace
{
    std::vector<std::vector<float>> identityFile (int channels, std::int64_t frames)
    {
        std::mt19937 rng (21);
        std::normal_distribution<float> g (0.0f, 0.3f);
        std::vector<std::vector<float>> chans ((size_t) channels, std::vector<float> ((size_t) frames));
        for (auto& c : chans)
        {
            for (auto& v : c)
                v = g (rng);
            c[100] = -0.0f;
            c[200] = 1.0e-40f;      // denormal: a 32-bit float file can hold one
            c[201] = -3.0e-42f;
        }
        return chans;
    }

    bool sameBits (float a, float b) { return std::memcmp (&a, &b, sizeof (float)) == 0; }

    /** The first sample index where out differs from the expected file samples, or −1. */
    std::int64_t firstDifference (const std::vector<std::vector<float>>& out, const TestSample& file, bool reversed, std::int64_t frames)
    {
        for (size_t c = 0; c < out.size(); ++c)
            for (std::int64_t i = 0; i < (std::int64_t) out[c].size(); ++i)
            {
                const float expected = i < frames ? file.channel ((int) c)[(size_t) (reversed ? frames - 1 - i : i)] : 0.0f;
                if (! sameBits (out[c][(size_t) i], expected))
                    return i;
            }
        return -1;
    }
}

TEST_CASE ("Identity: every tier copies the file to the bit at r = 1 with FTZ and DAZ on", "[identity]")
{
    const juce::ScopedNoDenormals noDenormals;
    const std::int64_t frames = 30000;

    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (const int channels : { 1, 2 })
        {
            TestSample file (identityFile (channels, frames), rate);
            for (const bool reversed : { false, true })
                for (const auto tier : allTiers)
                    for (const int block : { 1, 64, 517 })
                    {
                        auto region = wholeRegion (file);
                        region.reverse = reversed;
                        Voice v (kernelsFor (rate), file, region, tier, 1.0);
                        Drive d;
                        d.block = block;
                        const auto out = run (v.player, frames + 300, d);
                        INFO (rate << " Hz, " << channels << " ch, " << (reversed ? "reversed" : "forward") << ", " << tierName (tier) << ", block " << block);
                        CHECK (firstDifference (out, file, reversed, frames) == -1);
                        CHECK (v.player.finished());
                    }
        }
}

TEST_CASE ("Identity: a streaming voice copies the file to the bit, head and ring", "[identity]")
{
    const juce::ScopedNoDenormals noDenormals;
    const std::int64_t frames = 40000, head = 8192;

    for (const int channels : { 1, 2 })
    {
        TestSample file (identityFile (channels, frames), 48000.0);
        file.setRegions ({ { 0, head } });
        for (const auto tier : allTiers)
        {
            // The stream starts P frames inside the head (../../src/dsp/stream/NOTES.md, Rings), so every window is whole somewhere.
            TestRing ring (file, 65536, head - stream::padFrames, frames + stream::padFrames);
            Voice v (kernelsFor (48000.0), file, wholeRegion (file), tier, 1.0, 0, 0, ring.get());
            Drive d;
            d.block = 128;
            const auto out = run (v.player, frames + 64, d);
            INFO (channels << " ch, " << tierName (tier));
            CHECK (firstDifference (out, file, false, frames) == -1);
            CHECK_FALSE (v.player.starved());
        }
    }
}

TEST_CASE ("Identity: a start offset and an end inside the file stay on the copy", "[identity]")
{
    const juce::ScopedNoDenormals noDenormals;
    TestSample file (identityFile (2, 20000), 48000.0);
    player::PlayRegion region;
    region.start = 1234;
    region.end = 17777;

    for (const bool reversed : { false, true })
    {
        region.reverse = reversed;
        Voice v (kernelsFor (48000.0), file, region, Tier::high, 1.0, 100);
        Drive d;
        d.block = 61;
        const auto out = run (v.player, 17000, d);
        const std::int64_t played = region.end - region.start - 100;
        bool ok = true;
        for (int c = 0; c < 2; ++c)
            for (std::int64_t i = 0; i < 17000; ++i)
            {
                const auto frame = reversed ? region.end - 1 - 100 - i : region.start + 100 + i;
                const float expected = i < played ? file.channel (c)[(size_t) frame] : 0.0f;
                ok = ok && sameBits (out[(size_t) c][(size_t) i], expected);
            }
        CHECK (ok);
    }
}

TEST_CASE ("Identity: a voice whose sample is missing or not ready renders zeros and finishes", "[identity]")
{
    player::ZonePlayer p (kernelsFor (48000.0));
    player::StartParams params;
    params.region.end = 100;
    p.start (params);
    CHECK (p.finished());

    std::array<float, 32> buffer {};
    buffer.fill (1.0f);
    float* out[1] { buffer.data() };
    p.beginTick (1.0);
    p.render (out, 16);
    CHECK (std::all_of (buffer.begin(), buffer.begin() + 16, [] (float v) { return sameBits (v, 0.0f); }));
}
