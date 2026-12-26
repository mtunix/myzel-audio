// The resident table (../../src/dsp/stream/NOTES.md, Resident regions): the head, the reverse tail,
// loops and their modulated widenings, play to end, the sample-start reach by the slots that reach a
// zone, Flex extensions, and the whole-file cases.

#include "StreamHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace agate;
using namespace agate::stream;

namespace
{
    constexpr std::int64_t fileFrames = 48000 * 60;     // one minute at 48 kHz
    constexpr std::int64_t head = 32768;

    engine::Instrument oneZone (engine::Zone zone, std::int64_t frames = fileFrames, double rate = 48000.0)
    {
        engine::Instrument in;
        engine::SampleRef s;
        s.id = "s00000001";
        s.info = engine::SampleInfo { frames, rate, 2, 16, "wav" };
        in.samples.push_back (s);

        engine::Group g;
        g.id = "g00000001";
        zone.id = "z00000001";
        zone.sampleId = s.id;
        g.zones.push_back (zone);
        in.groups.push_back (g);
        return in;
    }

    engine::MatrixSlot slot (engine::ModTarget target, float amount, juce::String scope = {})
    {
        engine::MatrixSlot m;
        m.source.source = engine::ModSource::velocity;
        m.target = target;
        m.amount = amount;
        m.scopeGroupId = scope;
        return m;
    }

    StreamSettings streaming()
    {
        StreamSettings s;
        s.loadIntoRam = false;
        s.preloadFrames = head;
        return s;
    }

    std::vector<FrameRange> planOf (const engine::Instrument& in, StreamSettings settings = streaming())
    {
        const auto plans = planResidency (in, settings);
        REQUIRE (plans.size() == 1);
        CHECK_FALSE (plans[0].wholeFile);
        return plans[0].resident;
    }

    bool has (const std::vector<FrameRange>& plan, std::int64_t first, std::int64_t end)
    {
        return std::any_of (plan.begin(), plan.end(), [&] (const FrameRange& r) { return r.first == first && r.end == end; });
    }
} // namespace

TEST_CASE ("Regions: a forward zone keeps its head, a reverse zone its tail", "[regions]")
{
    engine::Zone z;
    z.start = 1000;
    auto plan = planOf (oneZone (z));
    CHECK (plan.size() == 1);
    CHECK (has (plan, 1000, 1000 + head));

    z.reverse = true;
    z.end = 2000000;
    plan = planOf (oneZone (z));
    CHECK (plan.size() == 1);
    CHECK (has (plan, 2000000 - head, 2000000));

    // endOfSample is the file's end.
    z.end = engine::endOfSample;
    CHECK (has (planOf (oneZone (z)), fileFrames - head, fileFrames));
}

TEST_CASE ("Regions: the sample-start reach is scaled by the slots that reach the zone and capped at 20 s", "[regions]")
{
    engine::Zone z;
    auto in = oneZone (z);
    in.matrix.push_back (slot (engine::ModTarget::sampleStart, 0.0f));
    CHECK (has (planOf (in), 0, head));     // amount 0 widens nothing

    in.matrix.push_back (slot (engine::ModTarget::sampleStart, -0.25f));
    CHECK (has (planOf (in), 0, head + 240000));    // |−0.25| · 20 s

    in.matrix.back().amountAtViaMin = 0.5f;
    CHECK (has (planOf (in), 0, head + 480000));

    in.matrix.push_back (slot (engine::ModTarget::sampleStart, 3.0f));
    CHECK (has (planOf (in), 0, head + 960000));    // clamped to 1

    // Bypassed, sourceless, scoped to another group, or to a deleted one: no reach.
    in.matrix.clear();
    in.matrix.push_back (slot (engine::ModTarget::sampleStart, 1.0f));
    in.matrix.back().bypass = true;
    in.matrix.push_back (slot (engine::ModTarget::sampleStart, 1.0f));
    in.matrix.back().source.source = engine::ModSource::none;
    in.matrix.push_back (slot (engine::ModTarget::sampleStart, 1.0f, "g00000002"));
    CHECK (has (planOf (in), 0, head));

    engine::Group other;
    other.id = "g00000002";
    in.groups.push_back (other);
    CHECK (has (planOf (in), 0, head));

    in.matrix.push_back (slot (engine::ModTarget::sampleStart, 0.5f, "g00000001"));
    CHECK (has (planOf (in), 0, head + 480000));

    // The reach is min (end − start, 20 s) in the file's frames.
    engine::Zone shortZone;
    shortZone.end = 100000;
    auto shortIn = oneZone (shortZone, fileFrames, 96000.0);
    shortIn.matrix.push_back (slot (engine::ModTarget::sampleStart, 1.0f));
    CHECK (has (planOf (shortIn), 0, 100000));
    shortZone.end = engine::endOfSample;
    shortIn = oneZone (shortZone, fileFrames * 2, 96000.0);
    shortIn.matrix.push_back (slot (engine::ModTarget::sampleStart, 1.0f));
    CHECK (has (planOf (shortIn), 0, head + 1920000));
}

TEST_CASE ("Regions: a loop stays resident, widened by loop position and length modulation", "[regions]")
{
    engine::Zone z;
    z.loop.mode = engine::LoopMode::forward;
    z.loop.start = 1000000;
    z.loop.end = 1100000;
    z.loop.crossfade = 2000;
    const std::int64_t ls = 1000000, le = 1100000, L = 100000, X = 2000;

    auto in = oneZone (z);
    auto plan = planOf (in);
    CHECK (plan.size() == 2);
    CHECK (has (plan, 0, head));
    CHECK (has (plan, ls - X, le));

    in.matrix.push_back (slot (engine::ModTarget::loopPosition, 0.3f));
    CHECK (has (planOf (in), ls - L - X, le + L));

    in.matrix.push_back (slot (engine::ModTarget::loopLength, -1.0f));
    CHECK (has (planOf (in), ls - L - X, le + 2 * L));

    in.matrix.erase (in.matrix.begin());
    CHECK (has (planOf (in), ls - X, ls + 2 * L));

    // One-shot zones ignore the loop; so does loop mode off.
    in.matrix.clear();
    in.groups[0].zones[0].oneShot = true;
    CHECK (planOf (in).size() == 1);
    in.groups[0].zones[0].oneShot = false;
    in.groups[0].zones[0].loop.mode = engine::LoopMode::off;
    CHECK (planOf (in).size() == 1);

    // Clamped to the zone.
    in.groups[0].zones[0].loop.mode = engine::LoopMode::alternate;
    in.groups[0].zones[0].end = 1150000;
    in.matrix.push_back (slot (engine::ModTarget::loopPosition, 1.0f));
    CHECK (has (planOf (in), ls - L - X, 1150000));
}

TEST_CASE ("Regions: play to end keeps one head of the run-out after the loop", "[regions]")
{
    engine::Zone z;
    z.loop.mode = engine::LoopMode::forward;
    z.loop.start = 1000000;
    z.loop.end = 1100000;
    z.loop.playToEndOnRelease = true;
    CHECK (has (planOf (oneZone (z)), 1000000, 1100000 + head));

    z.reverse = true;
    CHECK (has (planOf (oneZone (z)), 1000000 - head, 1100000));
}

TEST_CASE ("Regions: a Flex zone extends every region by half of Bungee's largest chunk", "[regions]")
{
    engine::Zone z;
    z.start = 100000;
    z.loop.mode = engine::LoopMode::forward;
    z.loop.start = 1000000;
    z.loop.end = 1100000;
    z.flex = engine::FlexSettings {};
    z.flex->enabled = true;

    auto plan = planOf (oneZone (z));
    CHECK (has (plan, 100000, 100000 + head + 1024));     // the zone's start bounds it
    CHECK (has (plan, 1000000 - 1024, 1100000 + 1024));

    z.flex->type = engine::FlexType::tonal;
    plan = planOf (oneZone (z, fileFrames, 96000.0));
    CHECK (has (plan, 1000000 - 8192, 1100000 + 8192));

    z.flex->enabled = false;
    CHECK (has (planOf (oneZone (z)), 1000000, 1100000));
}

TEST_CASE ("Regions: whole files under Load into RAM's limit, for short files and without a known length", "[regions]")
{
    engine::Zone z;
    auto in = oneZone (z);

    StreamSettings ram;
    ram.preloadFrames = head;
    ram.loadIntoRam = true;
    auto plans = planResidency (in, ram);
    REQUIRE (plans.size() == 1);
    CHECK (plans[0].wholeFile);
    CHECK (plans[0].resident.empty());

    // One minute of stereo, both planes, padded: just over the limit streams.
    ram.ramLimitBytes = (fileFrames + 2 * padFrames) * 2 * 2 * 4 - 1;
    CHECK_FALSE (planResidency (in, ram)[0].wholeFile);
    ram.ramLimitBytes += 1;
    CHECK (planResidency (in, ram)[0].wholeFile);

    // H + C: the threshold travels with the plan, and a file that short is whole at once.
    plans = planResidency (in, streaming());
    CHECK (plans[0].wholeFileUpTo == head + 8192);
    CHECK (planResidency (oneZone (z, head + 8192), streaming())[0].wholeFile);
    CHECK_FALSE (planResidency (oneZone (z, head + 8193), streaming())[0].wholeFile);
    CHECK (planResidency (oneZone (z, fileFrames, 96000.0), streaming())[0].wholeFileUpTo == head + 16384);

    in.samples[0].info.reset();
    CHECK (planResidency (in, streaming())[0].wholeFile);

    // A sample no zone uses is not planned.
    engine::SampleRef unused;
    unused.id = "s00000002";
    in.samples.push_back (unused);
    CHECK (planResidency (in, streaming()).size() == 1);
}

TEST_CASE ("Regions: several zones on one file add their regions", "[regions]")
{
    engine::Zone a, b;
    b.start = 500000;
    b.reverse = true;
    b.end = 900000;
    auto in = oneZone (a);
    b.id = "z00000002";
    b.sampleId = in.samples[0].id;
    in.groups[0].zones.push_back (b);

    const auto plan = planOf (in);
    CHECK (plan.size() == 2);
    CHECK (has (plan, 0, head));
    CHECK (has (plan, 900000 - head, 900000));
}

TEST_CASE ("Regions: a Render Flex file loads beside the original, its loop scaled by the stretched zone", "[regions]")
{
    engine::Zone z;
    z.start = 100000;
    z.end = 1100000;
    z.loop.mode = engine::LoopMode::forward;
    z.loop.start = 600000;
    z.loop.end = 1100000;
    z.flex = engine::FlexSettings {};
    z.flex->enabled = true;
    z.flex->renderedSampleId = "s00000002";
    z.flex->renderedLength = 2000000;      // Speed 0.5: the zone's million frames stretched to two
    auto in = oneZone (z);
    engine::SampleRef rendered;
    rendered.id = "s00000002";
    rendered.info = engine::SampleInfo { 2000000 + 4096, 48000.0, 2, 32, "wav" };
    in.samples.push_back (rendered);

    const auto plans = planResidency (in, streaming());
    REQUIRE (plans.size() == 2);
    CHECK (plans[0].sampleId == "s00000001");
    CHECK (plans[1].sampleId == "s00000002");
    CHECK (has (plans[1].resident, 0, head));
    CHECK (has (plans[1].resident, 1000000, 2000000));

    // Flex off: the file is not played and not loaded.
    in.groups[0].zones[0].flex->enabled = false;
    CHECK (planResidency (in, streaming()).size() == 1);
}

TEST_CASE ("Regions: a Flex zone's regions grow by the stretcher's half chunk at every file rate", "[regions][flex]")
{
    struct Row
    {
        double rate;
        std::int64_t rhythmic, tonal;
    };
    // The stretcher needs 4 hops, 2^floor (log2 rate) / 32 frames for Rhythmic and four times that for Tonal.
    for (const auto& row : { Row { 8000.0, 256, 1024 }, Row { 22050.0, 512, 2048 }, Row { 44100.0, 1024, 4096 }, Row { 48000.0, 1024, 4096 }, Row { 96000.0, 2048, 8192 } })
        for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
        {
            INFO (row.rate << " Hz, type " << (int) type);
            engine::Zone z;
            z.start = 100000;
            z.end = 2000000;
            z.loop.mode = engine::LoopMode::forward;
            z.loop.start = 1000000;
            z.loop.end = 1100000;
            const auto plain = planOf (oneZone (z, fileFrames, row.rate));
            z.flex = engine::FlexSettings {};
            z.flex->enabled = true;
            z.flex->type = type;
            const auto plan = planOf (oneZone (z, fileFrames, row.rate));

            const auto half = type == engine::FlexType::rhythmic ? row.rhythmic : row.tonal;
            const auto needed = std::exp2 (std::floor (std::log2 (row.rate))) / 32.0 * (type == engine::FlexType::rhythmic ? 1.0 : 4.0);
            CHECK ((double) half >= needed);
            REQUIRE (plan.size() == plain.size());
            for (size_t i = 0; i < plan.size(); ++i)
            {
                CHECK (plan[i].first == std::max (z.start, plain[i].first - half));
                CHECK (plan[i].end == std::min (z.end, plain[i].end + half));
            }
        }
}
