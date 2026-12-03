#include "dsp/engine/Engine.h"
#include "formats/AgateDocument.h"
#include "support/NullParts.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <type_traits>
#include <string>
#include <vector>

using namespace agate;

TEST_CASE ("The matrix tables are in enum order with unique ids", "[interfaces][modulation]")
{
    std::set<std::string> ids;
    for (size_t i = 0; i < engine::modSources.size(); ++i)
    {
        CHECK ((size_t) engine::modSources[i].source == i);
        CHECK (ids.insert (std::string (engine::modSources[i].id)).second);
    }

    ids.clear();
    for (size_t i = 0; i < engine::modTargets.size(); ++i)
    {
        CHECK ((size_t) engine::modTargets[i].target == i);
        CHECK (ids.insert (std::string (engine::modTargets[i].id)).second);
    }

    CHECK (engine::numM1Targets == 41);
    CHECK (engine::infoOf (engine::envTimeTarget (2, 4)).id == "env3.release");
    CHECK (engine::infoOf (engine::envSustainTarget (1)).id == "env2.sustain");
    CHECK (engine::infoOf (engine::lfoRateTarget (3)).id == "lfo4.rate");
    CHECK (engine::infoOf (engine::lfoDepthTarget (0)).id == "lfo1.depth");
    CHECK (engine::infoOf (engine::ModTarget::sampleStart).rate == engine::TargetRate::noteOn);
    CHECK (juce::exactlyEqual (engine::infoOf (engine::ModTarget::pitch).amountLimit, 96.0f));
    CHECK (engine::infoOf (engine::ModSource::key).bipolar);
}

TEST_CASE ("Instrument data defaults follow the engine NOTES", "[interfaces][instrument]")
{
    const engine::Instrument instrument;
    CHECK (instrument.meta.name == "Untitled");
    CHECK (instrument.voice.polyphony == 64);
    CHECK (instrument.voice.seed == 0x41474154u);
    CHECK (juce::exactlyEqual (instrument.voice.env[0].sustain, 1.0f));
    CHECK (juce::exactlyEqual (instrument.voice.env[0].velocity, 1.0f));
    CHECK (juce::exactlyEqual (instrument.voice.env[1].sustain, 0.0f));
    CHECK (juce::exactlyEqual (instrument.voice.env[1].velocity, 0.0f));
    CHECK (juce::exactlyEqual (instrument.voice.env[2].decayCurve, 1.0f));
    CHECK (instrument.voice.velocityCurve.preset == engine::VelocityPreset::square);
    CHECK (instrument.macroNames[7] == "Macro 8");
    CHECK (juce::exactlyEqual (instrument.globals.ampDecay, 500.0f));

    const engine::Zone zone;
    CHECK (zone.rootKey == 60);
    CHECK (zone.velLo == 1);
    CHECK (juce::exactlyEqual (zone.pitchTracking, 1.0f));
    CHECK (zone.end == engine::endOfSample);
    CHECK (zone.output == -1);
    CHECK (zone.offsets.isZero());

    engine::Group group;
    CHECK (group.crossfadeCurve == engine::CrossfadeCurve::equalPower);
    CHECK (group.noteSelfMask);
    CHECK (juce::exactlyEqual (group.choke.fade, 0.006f));
    group.choke.chokedBy = 1u << 3;
    CHECK (group.choke.isChokedBy (4));
    CHECK_FALSE (group.choke.isChokedBy (3));
    CHECK_FALSE (group.choke.isChokedBy (0));

    CHECK (juce::exactlyEqual (engine::NoteValue { engine::SyncDivision::eighth, engine::SyncFeel::triplet }.beats(), 1.0 / 3.0));
    CHECK (juce::exactlyEqual (engine::NoteValue { engine::SyncDivision::quarter, engine::SyncFeel::dotted }.beats(), 1.5));
    CHECK (juce::exactlyEqual (engine::NoteValue { engine::SyncDivision::bars8, engine::SyncFeel::straight }.beats(), 32.0));
}

TEST_CASE ("Run-time handles are never 0 and never repeat", "[interfaces][instrument]")
{
    auto last = engine::newHandle();
    CHECK (last != engine::noHandle);
    for (int i = 0; i < 1000; ++i)
    {
        const auto next = engine::newHandle();
        CHECK (next > last);
        last = next;
    }
}

TEST_CASE ("Fixed-point positions", "[interfaces][player]")
{
    CHECK (player::toPos (1.0) == player::posOne);
    CHECK (player::intOf (player::toPos (2.75)) == 2);
    CHECK (player::intOf (player::toPos (-0.25)) == -1);
    CHECK (player::wholePos (7) == 7 * player::posOne);
}

namespace
{
    /** A resident region of the frames [first, first + count), planes as frame and frame + 0.5, padded. */
    struct TestRegion
    {
        TestRegion (std::int64_t first, std::int64_t count)
        {
            for (std::int64_t i = first - stream::padFrames; i < first + count + stream::padFrames; ++i)
            {
                even.push_back ((float) i);
                odd.push_back ((float) i + 0.5f);
            }

            region.first = first;
            region.count = count;
            region.even = { even.data() + stream::padFrames, nullptr };
            region.odd = { odd.data() + stream::padFrames, nullptr };
        }

        std::vector<float> even, odd;
        stream::Region region;
    };

    /** A ring of F frames whose slots hold their frame numbers, the guard mirrored, valid on [lo, hi). */
    struct TestRing
    {
        TestRing (std::int64_t frames, std::int64_t lo, std::int64_t hi)
            : even ((size_t) (frames + stream::ringGuardFrames)), odd (even.size())
        {
            ring.frames = frames;
            for (auto f = lo; f < hi; ++f)
            {
                const auto s = (size_t) ring.slotOf (f);
                even[s] = (float) f;
                odd[s] = (float) f + 0.5f;
                if (s < (size_t) stream::ringGuardFrames)
                {
                    even[(size_t) frames + s] = (float) f;
                    odd[(size_t) frames + s] = (float) f + 0.5f;
                }
            }

            ring.even = { even.data(), nullptr };
            ring.odd = { odd.data(), nullptr };
            ring.lo = lo;
            ring.hi = hi;
            ring.state = stream::StreamRing::State::active;
        }

        std::vector<float> even, odd;
        stream::StreamRing ring;
    };
}

TEST_CASE ("SampleView reads resident regions with their padding", "[interfaces][stream]")
{
    TestRegion head (0, 1000);
    stream::SampleData data;
    data.channels = 1;
    data.frames = 100000;
    data.regions[0] = head.region;
    data.numRegions = 1;

    const stream::SampleView view (&data, nullptr);
    stream::FrameRun run;
    REQUIRE (view.find (-400, run));
    CHECK (run.first == -400);
    CHECK (run.end == 1400);
    for (std::int64_t f : { -400LL, -1LL, 0LL, 999LL, 1399LL })
    {
        CHECK (juce::exactlyEqual (*run.evenAt (0, f), (float) f));
        CHECK (juce::exactlyEqual (*run.oddAt (0, f), (float) f + 0.5f));
    }

    CHECK_FALSE (view.find (1400, run));
    CHECK_FALSE (view.find (-401, run));
    CHECK (view.availableFrom (0, 1) == 1400);
    CHECK (view.availableFrom (999, -1) == 1400);
    CHECK (view.availableFrom (5000, 1) == 0);
}

TEST_CASE ("SampleView chains a region into the ring, contiguous over the guard", "[interfaces][stream]")
{
    constexpr std::int64_t ringFrames = 4096;
    TestRegion head (0, 1000);
    TestRing ring (ringFrames, 1000, 1000 + ringFrames);    // a full ring after the head

    stream::SampleData data;
    data.channels = 1;
    data.frames = 100000;
    data.regions[0] = head.region;
    data.numRegions = 1;
    stream::SampleView view (&data, &ring.ring);

    CHECK (view.availableFrom (0, 1) == 1000 + ringFrames);

    // Every window of up to 801 frames that starts in the ring is contiguous and holds its frames.
    for (std::int64_t a = 1400; a + stream::maxWindowFrames <= 1000 + ringFrames; a += 37)
    {
        stream::FrameRun run;
        REQUIRE (view.find (a, run));
        REQUIRE (run.first <= a);
        REQUIRE (run.end >= a + stream::maxWindowFrames);
        CHECK (juce::exactlyEqual (*run.evenAt (0, a), (float) a));
        CHECK (juce::exactlyEqual (*run.evenAt (0, a + stream::maxWindowFrames - 1), (float) (a + stream::maxWindowFrames - 1)));
        CHECK (juce::exactlyEqual (*run.oddAt (0, a + 400), (float) (a + 400) + 0.5f));
    }

    // The trailing edge moves forward only, and never past the leading one.
    view.keep (3000, 3801);
    CHECK (ring.ring.lo.load() == 3000);
    view.keep (2000, 2801);
    CHECK (ring.ring.lo.load() == 3000);
    CHECK (ring.ring.hi.load() == 1000 + ringFrames);
    CHECK (view.availableFrom (3000, 1) == 1000 + ringFrames - 3000);

    ring.ring.state = stream::StreamRing::State::stopping;
    stream::FrameRun run;
    CHECK_FALSE (view.find (3000, run));
}

TEST_CASE ("SampleView in reverse: the ring's trailing edge is hi", "[interfaces][stream]")
{
    TestRing ring (2048, 500, 2000);
    ring.ring.direction = -1;
    stream::SampleData data;
    data.channels = 1;
    stream::SampleView view (&data, &ring.ring);

    CHECK (view.availableFrom (1999, -1) == 1500);
    view.keep (100, 1800);
    CHECK (ring.ring.hi.load() == 1800);
    CHECK (ring.ring.lo.load() == 500);
    CHECK (view.availableFrom (1799, -1) == 1300);
}

TEST_CASE ("Telemetry packs a zone with its playhead", "[interfaces][telemetry]")
{
    const auto packed = engine::VoiceTelemetry::pack (42u, 123456);
    CHECK (engine::VoiceTelemetry::zoneOf (packed) == 42u);
    CHECK (engine::VoiceTelemetry::frameOf (packed) == 123456);
    CHECK (engine::VoiceTelemetry::frameOf (engine::VoiceTelemetry::pack (1u, -5)) == 0);

    auto telemetry = std::make_unique<engine::EngineTelemetry>();
    telemetry->voices[3].zoneAndFrame = engine::VoiceTelemetry::pack (7u, 10);
    telemetry->voices[200].zoneAndFrame = engine::VoiceTelemetry::pack (7u, 99);
    telemetry->voices[5].zoneAndFrame = engine::VoiceTelemetry::pack (8u, 10);
    CHECK (telemetry->voicesOn (7u) == 2);
    CHECK (telemetry->voicesOn (8u) == 1);
    CHECK (telemetry->voicesOn (engine::noHandle) == 0);
}

TEST_CASE ("A snapshot maps handles to indices", "[interfaces][snapshot]")
{
    engine::EngineSnapshot snapshot;
    snapshot.zoneByHandle = { { 3u, 0 }, { 9u, 2 }, { 12u, 1 } };
    CHECK (snapshot.zoneIndex (9u) == 2);
    CHECK (snapshot.zoneIndex (12u) == 1);
    CHECK (snapshot.zoneIndex (4u) == -1);
    CHECK (snapshot.groupIndex (3u) == -1);
}

TEST_CASE ("Every interface can be implemented by a test double", "[interfaces][parts]")
{
    auto parts = testing::makeNullParts();
    parts.players->prepare (48000.0);
    parts.voices->prepare (48000.0, 512);

    auto player = parts.players->create();
    player::StartParams start;
    start.region.start = 0;
    start.region.end = 64;
    player->start (start);

    std::vector<float> buffer (16, 1.0f);
    float* channels[] { buffer.data() };
    for (int tick = 0; tick < 4; ++tick)
    {
        player->beginTick (1.0);
        player->render (channels, 16);
    }

    CHECK (player->finished());
    CHECK (juce::exactlyEqual (buffer[0], 0.0f));

    auto voice = parts.voices->createVoice();
    const engine::Instrument instrument;
    auto matrix = parts.voices->compileMatrix (instrument, {});
    REQUIRE (matrix != nullptr);

    voice::VoiceStart voiceStart;
    voiceStart.settings = &instrument.voice;
    voice->start (voiceStart);

    engine::InstrumentSources instrumentSources;
    engine::NoteSources noteSources;
    engine::TargetSums sums;
    sums[engine::ModTarget::pitch] = 3.0f;
    voice->tick ({}, { &instrumentSources, &noteSources }, *matrix, sums);
    CHECK (juce::exactlyEqual (sums[engine::ModTarget::pitch], 0.0f));
    voice->release();
    CHECK (voice->ended());

    CHECK (parts.stream->makeRingPool (96, 48000.0) == nullptr);
}

TEST_CASE ("Events and buses are small plain values", "[interfaces][events]")
{
    STATIC_CHECK (sizeof (engine::Event) <= 24);
    STATIC_CHECK (std::is_trivially_copyable_v<engine::Event>);

    engine::OutputBuses buses;
    float left[4] {}, right[4] {};
    buses.channels[0] = { left, right };
    CHECK (buses.enabled (0));
    CHECK_FALSE (buses.enabled (1));
}
