#include "EngineRig.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace agate::testing;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
    using Kind = VoiceEvent::Kind;
    using Reason = VoiceEvent::Reason;

    Instrument withPolyphony (int cap)
    {
        auto i = simpleInstrument();
        i.voice.polyphony = cap;
        return i;
    }

    std::vector<int> keysOf (const std::vector<VoiceEvent>& events)
    {
        std::vector<int> keys;
        for (const auto& e : events)
            keys.push_back (e.key);
        return keys;
    }

    std::vector<VoiceEvent> kills (const EventLog& log) { return log.of (Kind::kill); }
} // namespace

TEST_CASE ("Voices: the cap counts playing and releasing voices; steals fade out", "[voices]")
{
    Rig rig;
    rig.load (withPolyphony (4));

    std::vector<Event> notes;
    for (int n = 0; n < 6; ++n)
        notes.push_back (on (n * 2400, 60 + n));
    rig.run (notes, 6 * 2400 + 960);

    const auto k = kills (rig.log);
    REQUIRE (k.size() == 2);
    CHECK (k[0].reason == Reason::steal);
    CHECK (k[0].fadeSamples == 288);        // 6 ms at 48 kHz
    CHECK (keysOf (k) == std::vector<int> { 60, 61 });
    CHECK (rig.activeVoices() == 4);
    CHECK (rig.engine.telemetry().steals.load() == 2);
    CHECK (rig.log.of (Kind::end).size() == 2);
}

TEST_CASE ("Voices: stealing takes released voices first, the quietest", "[voices]")
{
    Rig rig;
    rig.load (withPolyphony (3));
    rig.run ({ on (0, 60, 1.0f), on (100, 61, 0.5f), on (200, 62, 0.8f), off (300, 60), off (400, 61), on (500, 63) }, 1024);

    const auto k = kills (rig.log);
    REQUIRE (k.size() == 1);
    CHECK (k[0].key == 61);
    CHECK (k[0].time == 500);
}

TEST_CASE ("Voices: then held voices older than 50 ms, the quietest; young voices are protected", "[voices]")
{
    Rig rig;
    rig.load (withPolyphony (3));
    rig.run ({ on (0, 60, 0.9f), on (480, 61, 0.3f), on (4800, 62, 0.6f), on (5760, 63, 1.0f), on (6000, 64, 1.0f) }, 6400);

    CHECK (keysOf (kills (rig.log)) == std::vector<int> { 61, 60 });
}

TEST_CASE ("Voices: else the oldest, whatever its level", "[voices]")
{
    Rig rig;
    rig.load (withPolyphony (2));
    rig.run ({ on (0, 60, 1.0f), on (48, 61, 0.2f), on (96, 62, 0.5f) }, 256);

    CHECK (keysOf (kills (rig.log)) == std::vector<int> { 60 });
}

TEST_CASE ("Voices: ties go to the older voice", "[voices]")
{
    Rig rig;
    rig.load (withPolyphony (2));
    rig.run ({ on (0, 60, 0.5f), on (16, 61, 0.5f), off (32, 61), off (48, 60), on (96, 62) }, 256);

    CHECK (keysOf (kills (rig.log)) == std::vector<int> { 60 });
}

TEST_CASE ("Voices: a group's voice limit steals within the group", "[voices]")
{
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    i.groups[0].voiceLimit = 2;

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60), on (100, 61), on (200, 62) }, 512);

    const auto k = kills (rig.log);
    REQUIRE (k.size() == 1);
    CHECK (k[0].reason == Reason::voiceLimit);
    CHECK (k[0].group == 0);
    CHECK (k[0].key == 60);
    CHECK (rig.activeVoices() == 5);
}

TEST_CASE ("Voices: note polyphony per key, with the velocity self-mask", "[voices]")
{
    auto i = simpleInstrument();
    i.groups[0].notePolyphony = 1;

    SECTION ("self-mask on: a quieter note plays beside, a louder one replaces the oldest")
    {
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60, 0.9f), on (100, 60, 0.3f), on (200, 61, 0.5f), on (300, 60, 1.0f) }, 512);

        const auto k = kills (rig.log);
        REQUIRE (k.size() == 1);
        CHECK (k[0].reason == Reason::notePolyphony);
        CHECK (k[0].time == 300);
        CHECK (juce::exactlyEqual (k[0].velocity, 0.9f));
        CHECK (rig.log.starts() == 4);
    }

    SECTION ("self-mask off: every new note on the key replaces the oldest")
    {
        i.groups[0].noteSelfMask = false;
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60, 0.9f), on (100, 60, 0.3f) }, 256);

        const auto k = kills (rig.log);
        REQUIRE (k.size() == 1);
        CHECK (juce::exactlyEqual (k[0].velocity, 0.9f));
    }

    SECTION ("layered zones of one note do not count against each other")
    {
        i.groups[0].zones.push_back (makeZone (0, 127));
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60) }, 64);
        CHECK (rig.log.starts() == 2);
        CHECK (kills (rig.log).empty());
    }
}

TEST_CASE ("Voices: with the whole pool fading, the oldest fade is cut and counted", "[voices]")
{
    Rig rig;
    rig.load (withPolyphony (1));

    std::vector<Event> notes;
    for (int n = 0; n < 40; ++n)
        notes.push_back (on (n, 40 + n));
    rig.run (notes, 64);

    // Pool of cap + 32 = 33: the 34th note onwards cuts a fade.
    CHECK (rig.engine.telemetry().forcedCuts.load() == 7);
    CHECK (rig.log.count (Kind::end, Reason::forcedCut) == 7);
    CHECK (rig.log.starts() == 40);
}

TEST_CASE ("Voices: a switch to Mono or Legato keeps only the newest note", "[voices][mono]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60), on (10, 64), on (20, 67) }, 64);

    rig.context.parameters.voiceMode = VoiceMode::mono;
    rig.run ({}, 64);

    CHECK (keysOf (kills (rig.log)) == std::vector<int> { 60, 64 });
    CHECK (rig.log.count (Kind::kill, Reason::modeChange) == 2);
}

//==============================================================================
namespace
{
    /** Open hat (group 0, key 46) and closed hat (group 1, key 42). */
    Instrument hats()
    {
        Instrument i;
        i.groups.push_back (makeGroup ({ makeZone (46, 46) }));
        i.groups.push_back (makeGroup ({ makeZone (42, 42) }));
        i.groups[1].choke.chokeClass = 1;
        i.groups[0].choke.chokedBy = 1u << 0;
        return i;
    }
} // namespace

TEST_CASE ("Choke: directional, the closed hat stops the open one", "[choke]")
{
    Rig rig;
    rig.load (hats());
    rig.run ({ on (0, 46), on (100, 42) }, 256);

    auto k = kills (rig.log);
    REQUIRE (k.size() == 1);
    CHECK (k[0].reason == Reason::choke);
    CHECK (k[0].key == 46);
    CHECK (k[0].time == 100);
    CHECK (k[0].fadeSamples == 288);

    SECTION ("not the reverse")
    {
        Rig reverse;
        reverse.load (hats());
        reverse.run ({ on (0, 42), on (100, 46) }, 256);
        CHECK (kills (reverse.log).empty());
    }
}

TEST_CASE ("Choke: the symmetric case stops the group's own earlier voices", "[choke]")
{
    auto i = hats();
    i.groups[0].choke.chokeClass = 2;
    i.groups[0].choke.chokedBy |= 1u << 1;

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 46), on (100, 46) }, 256);

    const auto k = kills (rig.log);
    REQUIRE (k.size() == 1);
    CHECK (k[0].time == 100);
    CHECK (rig.activeVoices() == 1);
}

TEST_CASE ("Choke: fade length and release mode", "[choke]")
{
    auto i = hats();

    SECTION ("a set fade")
    {
        i.groups[0].choke.fade = 0.02f;
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 46), on (100, 42) }, 256);
        REQUIRE (kills (rig.log).size() == 1);
        CHECK (kills (rig.log)[0].fadeSamples == 960);
    }

    SECTION ("release: the stopped voice enters its release")
    {
        i.groups[0].choke.fadeIsRelease = true;
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 46), on (100, 42) }, 256);
        CHECK (kills (rig.log).empty());
        const auto r = rig.log.of (Kind::release);
        REQUIRE (r.size() == 1);
        CHECK (r[0].key == 46);
        CHECK (r[0].time == 100);
    }
}

TEST_CASE ("Choke: CLAP note choke with wildcards", "[choke][expression]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60, 1.0f, 0, 5), on (10, 62, 1.0f, 0, 6), on (20, 60, 1.0f, 1, 7), choke (100, 60) }, 128);

    auto k = kills (rig.log);
    REQUIRE (k.size() == 2);
    CHECK (k[0].reason == Reason::noteChoke);
    CHECK (std::min (k[0].noteId, k[1].noteId) == 5);
    CHECK (std::max (k[0].noteId, k[1].noteId) == 7);

    rig.log.clear();
    rig.run ({ choke (200, -1, -1, 6) }, 128);
    k = kills (rig.log);
    REQUIRE (k.size() == 1);
    CHECK (k[0].noteId == 6);

    SECTION ("a channel narrows a key wildcard")
    {
        Rig narrow;
        narrow.load (simpleInstrument());
        narrow.run ({ on (0, 60, 1.0f, 0, 5), on (20, 60, 1.0f, 1, 7), choke (100, -1, 1) }, 128);
        REQUIRE (kills (narrow.log).size() == 1);
        CHECK (kills (narrow.log)[0].noteId == 7);
    }
}

TEST_CASE ("Choke: CC 120 kills every voice, CC 123 releases every note", "[choke]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60), on (10, 62), cc (100, 123, 0) }, 128);
    CHECK (rig.log.of (Kind::release).size() == 2);
    CHECK (kills (rig.log).empty());

    rig.run ({ on (200, 64), cc (300, 120, 0) }, 256);
    CHECK (rig.log.count (Kind::kill, Reason::allSoundOff) == 3);
}

//==============================================================================
namespace
{
    /** Group 0 plays at the attack, group 1 at the release. */
    Instrument withReleaseGroup()
    {
        Instrument i;
        i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
        i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
        i.groups[1].rules.trigger = Trigger::release;
        return i;
    }

    std::vector<VoiceEvent> startsOfGroup (const EventLog& log, int group)
    {
        std::vector<VoiceEvent> out;
        for (const auto& e : log.of (Kind::start))
            if (e.group == group)
                out.push_back (e);
        return out;
    }
} // namespace

TEST_CASE ("Release: release groups fire at the release, after the pedal", "[release]")
{
    SECTION ("key up")
    {
        Rig rig;
        rig.load (withReleaseGroup());
        rig.run ({ on (0, 60), off (4800, 60) }, 5000);
        const auto r = startsOfGroup (rig.log, 1);
        REQUIRE (r.size() == 1);
        CHECK (r[0].time == 4800);
        CHECK (startsOfGroup (rig.log, 0).size() == 1);
    }

    SECTION ("the sustain pedal defers it")
    {
        Rig rig;
        rig.load (withReleaseGroup());
        rig.run ({ on (0, 60), cc (100, 64, 127), off (4800, 60), cc (9600, 64, 0) }, 10000);
        const auto r = startsOfGroup (rig.log, 1);
        REQUIRE (r.size() == 1);
        CHECK (r[0].time == 9600);
    }

    SECTION ("releaseIgnoresSustain fires at the key-up")
    {
        auto i = withReleaseGroup();
        i.groups[1].rules.releaseIgnoresSustain = true;
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60), cc (100, 64, 127), off (4800, 60), cc (9600, 64, 0) }, 10000);
        const auto r = startsOfGroup (rig.log, 1);
        REQUIRE (r.size() == 1);
        CHECK (r[0].time == 4800);
    }
}

TEST_CASE ("Release: decay in dB per second held, and the -96 dB floor", "[release]")
{
    auto i = withReleaseGroup();
    i.groups[1].rules.releaseDecay = 10.0f;

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60), off (48000, 60) }, 48064);
    REQUIRE (startsOfGroup (rig.log, 1).size() == 1);
    CHECK_THAT (rig.voice (startsOfGroup (rig.log, 1)[0].slot).left, WithinRel (std::pow (10.0, -10.0 / 20.0), 1.0e-5));

    SECTION ("at or below -96 dB no voice starts")
    {
        i.groups[1].rules.releaseDecay = 96.0f;
        Rig floor;
        floor.load (i);
        floor.run ({ on (0, 60), off (48000, 60), on (48100, 62), off (72100, 62) }, 72200);
        const auto r = startsOfGroup (floor.log, 1);
        REQUIRE (r.size() == 1);
        CHECK (r[0].key == 62);
        CHECK_THAT (floor.voice (r[0].slot).left, WithinRel (std::pow (10.0, -48.0 / 20.0), 1.0e-4));
    }
}

TEST_CASE ("Release: release voices are one-shot and take the chosen velocity", "[release]")
{
    auto i = withReleaseGroup();
    i.groups[1].rules.releaseVelocity = ReleaseVelocity::release;

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60, 0.8f), off (480, 60, 0.25f), on (1000, 60, 0.8f), off (1100, 60), cc (1200, 123, 0) }, 2048);

    const auto r = startsOfGroup (rig.log, 1);
    REQUIRE (r.size() == 2);
    CHECK (juce::exactlyEqual (rig.voice (r[0].slot).started.velocity, 0.25f));
    CHECK (! rig.voice (r[0].slot).released);
    CHECK (! rig.player (r[0].slot).released);

    // Their loop is off whatever the zone says.
    CHECK (rig.player (r[0].slot).params.region.loop.mode == LoopMode::off);

    SECTION ("note-on velocity by default")
    {
        Rig plain;
        plain.load (withReleaseGroup());
        plain.run ({ on (0, 60, 0.8f), off (480, 60, 0.25f) }, 512);
        CHECK (juce::exactlyEqual (plain.voice (startsOfGroup (plain.log, 1)[0].slot).started.velocity, 0.8f));
    }
}

//==============================================================================
TEST_CASE ("Mono: last-note priority, retriggered return to the held key", "[mono]")
{
    Rig rig;
    rig.context.parameters.voiceMode = VoiceMode::mono;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60), on (2400, 62), off (4800, 62), off (7200, 60) }, 7300);

    CHECK (keysOf (rig.log.of (Kind::start)) == std::vector<int> { 60, 62, 60 });
    CHECK (keysOf (kills (rig.log)) == std::vector<int> { 60, 62 });
    CHECK (rig.log.count (Kind::kill, Reason::monoRetrigger) == 2);

    const auto r = rig.log.of (Kind::release);
    REQUIRE (r.size() == 1);
    CHECK (r[0].time == 7200);
}

TEST_CASE ("Legato: overlapping notes move the voice without a re-attack", "[mono]")
{
    Rig rig;
    rig.context.parameters.voiceMode = VoiceMode::legato;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60), on (2400, 62) }, 2448);

    REQUIRE (rig.log.starts() == 1);
    const auto slot = rig.slotOfStart (0);
    CHECK (rig.log.of (Kind::legato).size() == 1);
    CHECK_THAT (rig.player (slot).ratio, WithinRel (std::exp2 (2.0 / 12.0), 1.0e-9));

    rig.run ({ off (2500, 62) }, 80);
    CHECK (rig.log.of (Kind::legato).size() == 2);
    CHECK_THAT (rig.player (slot).ratio, WithinRel (1.0, 1.0e-9));
    CHECK (rig.log.starts() == 1);
    CHECK (rig.log.of (Kind::release).empty());
}

TEST_CASE ("Legato: leaving the zone hands over to the zone the new key selects", "[mono]")
{
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 61), makeZone (62, 127) }));
    Rig rig;
    rig.context.parameters.voiceMode = VoiceMode::legato;
    rig.load (i);
    rig.run ({ on (0, 60), on (2400, 64) }, 2448);

    REQUIRE (rig.log.starts() == 2);
    const auto oldSlot = rig.slotOfStart (0), newSlot = rig.slotOfStart (1);
    const auto k = kills (rig.log);
    REQUIRE (k.size() == 1);
    CHECK (k[0].reason == Reason::legatoHandOver);
    CHECK (k[0].slot == oldSlot);
    CHECK (rig.voice (newSlot).handOver == &rig.voice (oldSlot));
    CHECK (rig.voice (newSlot).started.startRampSamples == 96);    // 2 ms
    CHECK (rig.log.of (Kind::start)[1].zone == i.groups[0].zones[1].handle);
}

TEST_CASE ("Legato: a key only another group plays takes the hand-over", "[mono]")
{
    // Found by AgateMeasure clicks (Gate 4): a split across two groups fell silent at the hand-over.
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 61) }));
    i.groups.push_back (makeGroup ({ makeZone (62, 127) }));
    Rig rig;
    rig.context.parameters.voiceMode = VoiceMode::legato;
    rig.load (i);
    rig.run ({ on (0, 60), on (2400, 64) }, 2448);

    REQUIRE (rig.log.starts() == 2);
    const auto oldSlot = rig.slotOfStart (0), newSlot = rig.slotOfStart (1);
    const auto k = kills (rig.log);
    REQUIRE (k.size() == 1);
    CHECK (k[0].reason == Reason::legatoHandOver);
    CHECK (rig.voice (newSlot).handOver == &rig.voice (oldSlot));
    CHECK (rig.log.of (Kind::start)[1].zone == i.groups[1].zones[0].handle);
}

TEST_CASE ("Legato: a layer that stays is not doubled by the hand-over", "[mono]")
{
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 127), makeZone (0, 61), makeZone (62, 127) }));
    Rig rig;
    rig.context.parameters.voiceMode = VoiceMode::legato;
    rig.load (i);
    rig.run ({ on (0, 60), on (2400, 64) }, 2448);

    CHECK (rig.log.startedZones() == std::vector<Handle> { i.groups[0].zones[0].handle, i.groups[0].zones[1].handle,
                                                           i.groups[0].zones[2].handle });
    CHECK (kills (rig.log).size() == 1);
}

TEST_CASE ("Legato: a key switch mid-line hands over to the group it selects, never silent", "[mono]")
{
    // Review M1b: group 0 still has a zone on the new key but no longer selects; group 1's zone takes the line.
    Instrument i;
    i.voice.keySwitch = KeySwitchRange { 24, 25, 24, {} };
    i.groups.push_back (makeGroup ({ makeZone (36, 61), makeZone (62, 96) }));
    i.groups.push_back (makeGroup ({ makeZone (62, 96) }));
    i.groups[0].rules.keySwitch = KeySwitchRule { 24, 24, KeySwitchMode::last };
    i.groups[1].rules.keySwitch = KeySwitchRule { 25, 25, KeySwitchMode::last };
    Rig rig;
    rig.context.parameters.voiceMode = VoiceMode::legato;
    rig.load (i);
    rig.run ({ on (0, 60), on (1000, 25), off (1100, 25), on (2000, 64) }, 4000);

    CHECK (rig.activeVoices() == 1);
    const auto starts = rig.log.of (Kind::start);
    REQUIRE (starts.size() == 2);
    CHECK (starts[1].group == 1);
    CHECK (rig.voice (rig.slotOfStart (1)).handOver == &rig.voice (rig.slotOfStart (0)));
}

TEST_CASE ("Legato: a move no selected group can take keeps the line on its voice", "[mono]")
{
    Instrument i;
    i.voice.keySwitch = KeySwitchRange { 24, 25, 24, {} };
    i.groups.push_back (makeGroup ({ makeZone (36, 61) }));
    i.groups[0].rules.keySwitch = KeySwitchRule { 24, 24, KeySwitchMode::last };
    Rig rig;
    rig.context.parameters.voiceMode = VoiceMode::legato;
    rig.load (i);
    rig.run ({ on (0, 60), on (2000, 70) }, 4000);

    CHECK (rig.log.starts() == 1);
    CHECK (kills (rig.log).empty());
    CHECK (rig.activeVoices() == 1);
    CHECK (rig.log.of (Kind::legato).size() == 1);

    // A layer the new key leaves while another voice carries the line still ends.
    Instrument layered;
    layered.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    layered.groups.push_back (makeGroup ({ makeZone (0, 61) }));
    Rig two;
    two.context.parameters.voiceMode = VoiceMode::legato;
    two.load (layered);
    two.run ({ on (0, 60), on (2000, 70) }, 4000);
    CHECK (two.log.starts() == 2);
    REQUIRE (kills (two.log).size() == 1);
    CHECK (kills (two.log)[0].reason == Reason::legatoHandOver);
    CHECK (two.activeVoices() == 1);
}

TEST_CASE ("Note-off: CLAP wildcards on key and channel release by note ID", "[expression]")
{
    // Review M1b: the wildcard was clamped to key 0 and channel 0, and the note never ended.
    Rig rig;
    rig.load (simpleInstrument());
    auto byId = off (1000, 0, 0.0f, 0, 184);
    byId.key = -1;
    byId.channel = -1;
    auto byKey = off (1000, 62, 0.0f, 0, -1);
    byKey.channel = -1;
    rig.run ({ on (0, 60, 1.0f, 3, 184), on (0, 62, 1.0f, 5, 185), byId, byKey }, 30000);

    CHECK (rig.log.of (Kind::release).size() == 2);
    CHECK (rig.ends.size() == 2);

    // A wildcard naming nothing held, and a stray note-off, leave the held-key count alone.
    Instrument first;
    first.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    first.groups[0].rules.trigger = Trigger::first;
    Rig counts;
    counts.load (first);
    auto none = off (100, 0, 0.0f, 0, 999);
    none.key = -1;
    counts.run ({ off (50, 61), none, on (200, 60), off (300, 60), on (30000, 62) }, 30100);
    CHECK (counts.log.starts() == 2);
}

TEST_CASE ("Note choke: a choked note with no note-off counts as up", "[choke][expression]")
{
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    i.groups[0].rules.trigger = Trigger::first;
    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60, 1.0f, 0, 11), choke (500, -1, -1, 11), on (30000, 62, 1.0f, 0, 12) }, 30100);
    CHECK (rig.log.starts() == 2);

    // The host's note-off after the choke, which CLAP allows, changes nothing either.
    Rig after;
    after.load (i);
    after.run ({ on (0, 60, 1.0f, 0, 11), choke (500, -1, -1, 11), off (600, 60, 0.0f, 0, 11), on (30000, 62, 1.0f, 0, 12) }, 30100);
    CHECK (after.log.starts() == 2);
    CHECK (after.ends.size() == 1);
}

TEST_CASE ("Note end: a key-switch note and a note-on with nothing to play end at their note-off", "[expression]")
{
    Instrument i;
    i.voice.keySwitch = KeySwitchRange { 24, 25, 24, {} };
    i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 25, 1.0f, 0, 77), off (100, 25, 0.0f, 0, 77), on (200, 60, 1.0f, 0, 78), off (300, 60, 0.0f, 0, 78) }, 20000);

    int switchEnds = 0, noteEnds = 0;
    for (const auto& e : rig.ends)
        (e.end.noteId == 77 ? switchEnds : noteEnds) += 1;
    CHECK (switchEnds == 1);
    CHECK (noteEnds == 1);
    CHECK (rig.ends[0].time == 100);
}

TEST_CASE ("Voices: one note starts at most the polyphony cap however many zones it layers", "[voices]")
{
    Instrument i;
    i.voice.polyphony = 8;
    i.groups.push_back (makeGroup());
    for (int n = 0; n < 2000; ++n)
        i.groups[0].zones.push_back (makeZone (0, 127));
    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60) }, 64);

    CHECK (rig.log.starts() == 8);
    CHECK (kills (rig.log).empty());
    CHECK (rig.activeVoices() == 8);
}

TEST_CASE ("Glide: time mode, rate mode, and who glides", "[mono]")
{
    SECTION ("mono, time mode: any interval in the Glide time")
    {
        Rig rig;
        rig.context.parameters.voiceMode = VoiceMode::mono;
        rig.context.parameters.glide = 0.1f;
        rig.load (simpleInstrument());
        rig.run ({ on (0, 60), off (100, 60), on (4800, 72) }, 4801);

        const auto slot = rig.slotOfStart (1);
        CHECK_THAT (rig.player (slot).params.ratio, WithinRel (1.0, 1.0e-9));     // from the last note, though released

        rig.run ({}, 2400);         // through the tick at 7200: 150 ticks of 0.04 keys
        CHECK_THAT (rig.player (slot).ratio, WithinRel (std::sqrt (2.0), 1.0e-5));
        rig.run ({}, 2400);
        CHECK_THAT (rig.player (slot).ratio, WithinRel (2.0, 1.0e-12));
    }

    SECTION ("rate mode: the Glide time per octave")
    {
        auto i = simpleInstrument();
        i.voice.glideMode = GlideMode::rate;
        Rig rig;
        rig.context.parameters.voiceMode = VoiceMode::mono;
        rig.context.parameters.glide = 0.1f;
        rig.load (i);
        rig.run ({ on (0, 60), on (4800, 84) }, 4801);
        const auto slot = rig.slotOfStart (1);
        rig.run ({}, 4800);
        CHECK_THAT (rig.player (slot).ratio, WithinRel (2.0, 1.0e-5));
        rig.run ({}, 4800);
        CHECK_THAT (rig.player (slot).ratio, WithinRel (4.0, 1.0e-12));
    }

    SECTION ("poly does not glide")
    {
        Rig rig;
        rig.context.parameters.glide = 0.1f;
        rig.load (simpleInstrument());
        rig.run ({ on (0, 60), on (4800, 72) }, 4801);
        CHECK_THAT (rig.player (rig.slotOfStart (1)).params.ratio, WithinRel (2.0, 1.0e-12));
    }

    SECTION ("legato glides only between overlapping notes")
    {
        Rig rig;
        rig.context.parameters.voiceMode = VoiceMode::legato;
        rig.context.parameters.glide = 0.1f;
        rig.load (simpleInstrument());
        rig.run ({ on (0, 60), off (100, 60), on (4800, 72), on (9600, 60) }, 9601);
        REQUIRE (rig.log.starts() == 2);
        const auto slot = rig.slotOfStart (1);
        CHECK_THAT (rig.player (slot).params.ratio, WithinRel (2.0, 1.0e-12));
        rig.run ({}, 2400);         // halfway down to 60
        CHECK_THAT (rig.player (slot).ratio, WithinRel (std::sqrt (2.0), 1.0e-5));
    }
}

TEST_CASE ("Pedals: sustain defers note-offs; sostenuto latches only the keys held", "[mono]")
{
    SECTION ("sustain")
    {
        Rig rig;
        rig.load (simpleInstrument());
        rig.run ({ on (0, 60), cc (100, 64, 127), off (200, 60) }, 256);
        CHECK (rig.log.of (Kind::release).empty());
        rig.run ({ cc (300, 64, 0) }, 64);
        const auto r = rig.log.of (Kind::release);
        REQUIRE (r.size() == 1);
        CHECK (r[0].time == 300);
    }

    SECTION ("sostenuto")
    {
        Rig rig;
        rig.load (simpleInstrument());
        rig.run ({ on (0, 60), cc (100, 66, 127), on (200, 62), off (300, 60), off (400, 62), cc (500, 66, 0) }, 640);
        const auto r = rig.log.of (Kind::release);
        REQUIRE (r.size() == 2);
        CHECK ((r[0].key == 62 && r[0].time == 400));
        CHECK ((r[1].key == 60 && r[1].time == 500));
    }

    SECTION ("both: a latched key waits for both pedals")
    {
        Rig rig;
        rig.load (simpleInstrument());
        rig.run ({ on (0, 60), cc (10, 66, 127), cc (20, 64, 127), off (30, 60), cc (40, 66, 0), cc (50, 64, 0) }, 128);
        const auto r = rig.log.of (Kind::release);
        REQUIRE (r.size() == 1);
        CHECK (r[0].time == 50);
    }
}
