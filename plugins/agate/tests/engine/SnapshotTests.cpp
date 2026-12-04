#include "EngineRig.h"

#include "dsp/engine/Selection.h"
#include "dsp/engine/SnapshotBuild.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace agate::testing;
using Catch::Matchers::WithinRel;

namespace
{
    using Kind = VoiceEvent::Kind;
    using Reason = VoiceEvent::Reason;

    /** A sample version with a fixed file identity: versions of one file share it. */
    ResolvedSample version (std::uint64_t fileId, const juce::String& id = "s1") { return makeSample (id, 480000, 48000.0, 1, fileId); }

    double ratioOfLastStart (Rig& rig)
    {
        const auto starts = rig.log.of (Kind::start);
        return rig.player (starts.back().slot).params.ratio;
    }
} // namespace

TEST_CASE ("Snapshot: a published instrument takes effect at the next block start", "[snapshot]")
{
    auto a = simpleInstrument();
    auto b = simpleInstrument();
    b.groups[0].zones[0].rootKey = 72;

    Rig rig;
    rig.load (a);
    rig.run ({ on (10, 60) }, 64);
    CHECK_THAT (ratioOfLastStart (rig), WithinRel (1.0, 1.0e-12));

    rig.load (b);
    rig.run ({ on (64, 60) }, 64);
    CHECK_THAT (ratioOfLastStart (rig), WithinRel (0.5, 1.0e-12));
}

TEST_CASE ("Snapshot: the latest pending one wins; a superseded one is deleted at once", "[snapshot]")
{
    auto a = simpleInstrument();
    auto b = simpleInstrument();
    b.groups[0].zones[0].rootKey = 48;

    Rig rig;
    rig.load (a, { version (100) });
    std::weak_ptr<const agate::stream::SampleData> first = rig.resolved[0].data;
    rig.load (b, { version (100) });
    CHECK (first.expired());

    rig.run ({ on (0, 60) }, 64);
    CHECK_THAT (ratioOfLastStart (rig), WithinRel (2.0, 1.0e-12));
}

TEST_CASE ("Snapshot: a retired snapshot drains while a voice uses it, then is freed on the message thread", "[snapshot]")
{
    Rig rig;
    rig.voices->releaseSamples = 480;
    const auto i = simpleInstrument();
    rig.load (i, { version (7) });
    std::weak_ptr<const agate::stream::SampleData> first = rig.resolved[0].data;

    rig.run ({ on (0, 60) }, 64);
    const auto slot = rig.slotOfStart (0);

    rig.load (i, { version (7) });       // a new version of the same file: the voice keeps the one it started on
    rig.run ({}, 64);
    rig.engine.collectGarbage();
    CHECK (! first.expired());
    CHECK (rig.voice (slot).remaps == 1);
    CHECK (rig.log.of (Kind::kill).empty());

    rig.run ({ off (128, 60) }, 1024);
    rig.engine.collectGarbage();
    CHECK (first.expired());
}

TEST_CASE ("Snapshot: a full draining list defers the swap; nothing is lost", "[snapshot]")
{
    Rig rig;
    auto i = simpleInstrument();

    // Snapshots 1…9, each with a voice started under it, so 1…8 drain.
    for (int k = 1; k <= 9; ++k)
    {
        i.groups[0].zones[0].rootKey = 60 + k;
        rig.load (i, { version (11) });
        rig.run ({ on ((std::int32_t) rig.engine.time() + 1, 40 + k) }, 64);
    }

    i.groups[0].zones[0].rootKey = 70;
    rig.load (i, { version (11) });
    rig.run ({ on ((std::int32_t) rig.engine.time() + 1, 72) }, 64);
    CHECK_THAT (ratioOfLastStart (rig), WithinRel (std::exp2 (3.0 / 12.0), 1.0e-12));     // still snapshot 9 (root 69)

    std::vector<Event> offs;
    for (int k = 1; k <= 9; ++k)
        offs.push_back (off ((std::int32_t) rig.engine.time() + 1, 40 + k));
    rig.run (offs, 9600);       // every release ends (100 ms) and the drained ones leave

    rig.run ({ on ((std::int32_t) rig.engine.time() + 1, 72) }, 64);
    CHECK_THAT (ratioOfLastStart (rig), WithinRel (std::exp2 (2.0 / 12.0), 1.0e-12));     // snapshot 10 (root 70)
}

TEST_CASE ("Snapshot: edits during playback", "[snapshot]")
{
    auto i = simpleInstrument();
    i.voice.env[0].velocity = 0.0f;
    Rig rig;
    rig.load (i, { version (21) });
    rig.run ({ on (0, 60) }, 64);
    const auto slot = rig.slotOfStart (0);

    SECTION ("a level edit glides: same voice, new gain at the next tick")
    {
        i.groups[0].zones[0].levelDb = -6.0f;
        rig.load (i, { version (21) });
        rig.run ({}, 64);
        CHECK (rig.log.of (Kind::kill).empty());
        CHECK_THAT (rig.voice (slot).left, WithinRel (std::pow (10.0, -6.0 / 20.0), 1.0e-6));
        CHECK (rig.voice (slot).remaps == 1);
    }

    SECTION ("range and rule edits leave sounding voices alone")
    {
        i.groups[0].zones[0].keyLo = 70;
        i.groups[0].rules.cc.push_back ({ 20, 64, 127 });
        rig.load (i, { version (21) });
        rig.run ({}, 64);
        CHECK (rig.log.of (Kind::kill).empty());
    }

    SECTION ("a moved group keeps its voices; their group index follows")
    {
        i.groups.insert (i.groups.begin(), makeGroup());
        rig.load (i, { version (21) });
        rig.run ({ off (64, 60) }, 64);
        const auto r = rig.log.of (Kind::release);
        REQUIRE (r.size() == 1);
        CHECK (r[0].group == 1);
        CHECK (rig.log.of (Kind::kill).empty());
    }

    SECTION ("the zone's sample replaced: 6 ms kill")
    {
        rig.load (i, { version (22) });
        rig.run ({}, 64);
        REQUIRE (rig.log.of (Kind::kill).size() == 1);
        CHECK (rig.log.count (Kind::kill, Reason::edit) == 1);
        CHECK (rig.log.of (Kind::kill)[0].fadeSamples == 288);
    }

    SECTION ("the zone deleted")
    {
        i.groups[0].zones[0] = makeZone (0, 127);
        rig.load (i, { version (21) });
        rig.run ({}, 64);
        CHECK (rig.log.count (Kind::kill, Reason::edit) == 1);
    }

    SECTION ("the group muted")
    {
        i.groups[0].mute = true;
        rig.load (i, { version (21) });
        rig.run ({}, 64);
        CHECK (rig.log.count (Kind::kill, Reason::edit) == 1);
    }

    SECTION ("the group deleted")
    {
        i.groups.clear();
        rig.load (i, { version (21) });
        rig.run ({}, 64);
        CHECK (rig.log.count (Kind::kill, Reason::edit) == 1);
    }
}

TEST_CASE ("Snapshot: a key-switch edit resets the latched switch to the new default; other edits keep it", "[snapshot]")
{
    Instrument i;
    i.voice.keySwitch = KeySwitchRange { 24, 25, 24, {} };
    i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
    i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
    i.groups[0].rules.keySwitch = KeySwitchRule { 24, 24, KeySwitchMode::last };
    i.groups[1].rules.keySwitch = KeySwitchRule { 25, 25, KeySwitchMode::last };

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 25), off (1, 25) }, 64);

    i.groups[0].levelDb = -3.0f;
    rig.load (i);
    rig.run ({ on (64, 60) }, 64);
    CHECK (rig.log.of (Kind::start).back().group == 1);

    i.voice.keySwitch->defaultKey = 24;
    i.voice.keySwitch->hi = 26;
    rig.load (i);
    rig.run ({ on (128, 61) }, 64);
    CHECK (rig.log.of (Kind::start).back().group == 0);
}

TEST_CASE ("Snapshot: a new key-switch epoch latches the saved switch; edits keep the latch; reset returns to the loaded one", "[snapshot]")
{
    Instrument i;
    i.voice.keySwitch = KeySwitchRange { 24, 26, 24, 26 };
    for (int key = 24; key <= 26; ++key)
    {
        i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
        i.groups.back().rules.keySwitch = KeySwitchRule { key, key, KeySwitchMode::last };
    }

    Rig rig;
    rig.resolved = { makeSample ("s1") };
    const auto publish = [&] (std::uint32_t epoch)
    {
        auto s = rig.engine.buildSnapshot (i, rig.resolved);
        s->keySwitchEpoch = epoch;
        rig.engine.publish (std::move (s));
    };

    // The group a note plays after `keySwitch` (−1: none pressed), and what the telemetry says is latched.
    const auto groupAfter = [&] (int keySwitch)
    {
        const auto t = (std::int32_t) rig.engine.time();
        const auto events = keySwitch >= 0 ? std::vector<Event> { on (t, keySwitch), off (t + 1, keySwitch), on (t + 8, 60), off (t + 16, 60) }
                                           : std::vector<Event> { on (t + 8, 60), off (t + 16, 60) };
        rig.run (events, 64);
        return rig.log.of (Kind::start).back().group;
    };
    const auto published = [&] { return rig.engine.telemetry().keySwitch.load(); };

    publish (1);
    CHECK (groupAfter (-1) == 2);                       // the saved latch, not the default
    CHECK (published() == EngineTelemetry::packKeySwitch (1, 26));

    CHECK (groupAfter (25) == 1);
    CHECK (published() == EngineTelemetry::packKeySwitch (1, 25));

    i.groups[0].levelDb = -3.0f;
    publish (1);
    CHECK (groupAfter (-1) == 1);                       // an edit within the epoch keeps it

    rig.engine.reset();
    CHECK (groupAfter (-1) == 2);                       // reset returns to the switch in force after loading
    CHECK (groupAfter (25) == 1);

    publish (2);
    CHECK (groupAfter (-1) == 2);                       // a new epoch: a load restores its saved latch
    CHECK (published() == EngineTelemetry::packKeySwitch (2, 26));

    CHECK (groupAfter (25) == 1);
    i.voice.keySwitch->hi = 27;
    publish (2);
    CHECK (groupAfter (-1) == 0);                       // new keys within the epoch: the new default
    CHECK (published() == EngineTelemetry::packKeySwitch (2, 24));
    rig.engine.reset();
    CHECK (groupAfter (-1) == 0);
}

//==============================================================================
TEST_CASE ("Model: the snapshot's per-key table, handle maps and chains", "[model]")
{
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 59), makeZone (40, 80) }));
    i.groups.push_back (makeGroup ({ makeZone (60, 127) }));
    i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    i.groups[0].rules.roundRobin = RoundRobinRule { "a", 1, 2, RoundRobinMode::cycle };
    i.groups[1].rules.roundRobin = RoundRobinRule { "a", 2, 3, RoundRobinMode::random };
    i.groups[2].rules.roundRobin = RoundRobinRule { "b", 1, 4, RoundRobinMode::random };

    ProbeVoiceFactory voices;
    const auto samples = std::vector<ResolvedSample> { makeSample ("s1") };
    const auto s = buildEngineSnapshot (i, samples, voices, nullptr);

    auto zonesOn = [&] (int key)
    {
        std::vector<std::uint32_t> out;
        const auto& k = s->keyZones[(size_t) key];
        for (auto n = k.first; n < k.first + k.count; ++n)
            out.push_back (s->keyZoneIndices[n]);
        return out;
    };

    CHECK (zonesOn (10) == std::vector<std::uint32_t> { 0, 3 });
    CHECK (zonesOn (50) == std::vector<std::uint32_t> { 0, 1, 3 });
    CHECK (zonesOn (70) == std::vector<std::uint32_t> { 1, 2, 3 });
    CHECK (zonesOn (127) == std::vector<std::uint32_t> { 2, 3 });

    CHECK (s->zoneIndex (i.groups[1].zones[0].handle) == 2);
    CHECK (s->groupIndex (i.groups[2].handle) == 2);
    CHECK (s->zoneIndex (newHandle()) == -1);
    CHECK (s->zoneIndex (noHandle) == -1);

    REQUIRE (s->numRoundRobinChains == 2);
    CHECK (s->chains[0].length == 3);
    CHECK (s->chains[0].mode == RoundRobinMode::cycle);
    CHECK (s->chains[1].length == 4);
    CHECK (s->groups[1].roundRobinChain == 0);
    CHECK (s->groups[2].roundRobinChain == 1);
    CHECK (s->groups[0].firstZone == 0);
    CHECK (s->groups[0].numZones == 2);
    CHECK (s->groups[2].firstZone == 3);
    CHECK (voices.lastGroupCount == 3);

    // A chain renamed changes the signature (its counters reset at the swap); a level edit does not.
    auto renamed = i;
    renamed.groups[2].rules.roundRobin->chain = "c";
    auto louder = i;
    louder.groups[0].levelDb = 3.0f;
    CHECK (buildEngineSnapshot (renamed, samples, voices, nullptr)->chainSignature != s->chainSignature);
    CHECK (buildEngineSnapshot (louder, samples, voices, nullptr)->chainSignature == s->chainSignature);
}

TEST_CASE ("Model: zones resolved against their file", "[model]")
{
    auto i = simpleInstrument();
    auto& z = i.groups[0].zones[0];
    z.start = 100;
    z.end = endOfSample;
    z.fadeIn = 5000;
    z.loop.mode = LoopMode::forward;
    z.loop.start = 400;
    z.loop.end = endOfSample;
    z.loop.crossfade = 1000;
    z.offsets.cutoff[0] = 12.0f;
    i.groups[0].offsets.cutoff[0] = -2.0f;
    i.groups[0].offsets.envTime[0][1] = 0.5f;

    auto other = makeZone (0, 127, 1, 127, 60, "absent");
    other.oneShot = true;
    other.loop.mode = LoopMode::forward;
    i.groups[0].zones.push_back (other);

    auto oneShot = makeZone (0, 127);
    oneShot.oneShot = true;
    oneShot.loop.mode = LoopMode::alternate;
    i.groups[0].zones.push_back (oneShot);

    ProbeVoiceFactory voices;
    const auto samples = std::vector<ResolvedSample> { makeSample ("s1", 3000) };
    const auto s = buildEngineSnapshot (i, samples, voices, nullptr);

    const auto& r = s->zones[0].region;
    CHECK (r.start == 100);
    CHECK (r.end == 3000);
    CHECK (r.fadeIn == 2900);
    CHECK (r.loop.start == 400);
    CHECK (r.loop.end == 3000);
    CHECK (r.loop.crossfade == 300);    // at most ls − start
    CHECK (juce::exactlyEqual (s->zones[0].offsets.cutoff[0], 10.0f));
    CHECK (juce::exactlyEqual (s->zones[0].offsets.envTime[0][1], 0.5f));
    CHECK (s->zones[0].sample == 0);

    CHECK (s->zones[1].sample == -1);
    CHECK (s->zones[2].region.loop.mode == LoopMode::off);
}

TEST_CASE ("Model: instrument values clamped, mute and solo, memory counted once per sample version", "[model]")
{
    auto i = simpleInstrument();
    i.voice.polyphony = 1000;
    i.voice.seed = 0;
    i.voice.bendUp = 200;
    i.groups.push_back (makeGroup ({ makeZone (0, 127), makeZone (0, 127, 1, 127, 60, "s2") }));
    i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    i.groups[1].solo = true;
    i.groups[2].mute = true;
    i.groups[2].solo = true;

    auto a = makeSample ("s1");
    auto b = makeSample ("s2");
    std::const_pointer_cast<agate::stream::SampleData> (a.data)->residentBytes = 1000;
    std::const_pointer_cast<agate::stream::SampleData> (b.data)->residentBytes = 24;

    ProbeVoiceFactory voices;
    const auto s = buildEngineSnapshot (i, std::vector<ResolvedSample> { a, b }, voices, nullptr);

    CHECK (s->voice.polyphony == 256);
    CHECK (s->voice.seed != 0u);
    CHECK (s->voice.bendUp == 96);
    CHECK (! s->groups[0].audible);
    CHECK (s->groups[1].audible);
    CHECK (! s->groups[2].audible);
    CHECK (s->memoryBytes == 1024);
    CHECK (s->rings == nullptr);
}

TEST_CASE ("Model: the amplitude velocity curve per MIDI velocity", "[model]")
{
    VelocityCurve c;
    auto t = velocityCurveTable (c);
    CHECK (juce::exactlyEqual (t[127], 1.0f));
    CHECK_THAT (t[64], WithinRel (std::pow (64.0 / 127.0, 2.0), 1.0e-6));

    c.preset = VelocityPreset::sf2Concave;
    const auto sf2 = velocityCurveTable (c);
    for (int v = 1; v < 128; ++v)
        CHECK_THAT (sf2[(size_t) v], WithinRel (std::pow ((double) v / 127.0, 2.0), 1.0e-4));

    c.preset = VelocityPreset::linear;
    t = velocityCurveTable (c);
    CHECK_THAT (t[64], WithinRel (64.0 / 127.0, 1.0e-6));

    c.points = { { 1.0f, 0.0f }, { 64.0f, 0.5f }, { 127.0f, 1.0f } };
    t = velocityCurveTable (c);
    CHECK_THAT (t[96], WithinRel (0.5 + 0.5 * 32.0 / 63.0, 1.0e-6));
    CHECK (juce::exactlyEqual (t[127], 1.0f));
}
