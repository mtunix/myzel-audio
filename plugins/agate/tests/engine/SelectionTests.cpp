#include "EngineRig.h"

#include "dsp/engine/Selection.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <map>
#include <numbers>

using namespace agate::testing;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
    std::vector<int> startedGroups (const EventLog& log)
    {
        std::vector<int> out;
        for (const auto& e : log.of (VoiceEvent::Kind::start))
            out.push_back (e.group);
        return out;
    }

    /** Group 0 plays every note; group 1 carries the rule under test. Zones cover 36…96. */
    Instrument withRule (const Rules& rules)
    {
        Instrument i;
        i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
        i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
        i.groups[1].rules = rules;
        return i;
    }

    /** Whether group 1 started a voice for a note on key 60 played after `before`, at 64-sample spacing. */
    bool ruleGroupPlays (Rig& rig, std::vector<Event> before, int key = 60, int channel = 0)
    {
        const auto t0 = rig.engine.time();
        for (auto& e : before)
            e.time += (std::int32_t) t0;

        const auto at = (std::int32_t) t0 + 32;
        before.push_back (on (at, key, 1.0f, channel));
        before.push_back (off (at + 16, key, 0.0f, channel));
        rig.log.clear();
        rig.run (before, 64);

        bool played = false;
        for (const auto& e : rig.log.of (VoiceEvent::Kind::start))
            played = played || (e.group == 1 && e.time == at);
        return played;
    }
} // namespace

TEST_CASE ("Engine: a note on the one zone starts one voice at its sample", "[select]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (37, 60) }, 128);

    const auto starts = rig.log.of (VoiceEvent::Kind::start);
    REQUIRE (starts.size() == 1);
    CHECK (starts[0].time == 37);
    CHECK (starts[0].key == 60);
    CHECK (rig.activeVoices() == 1);
}

TEST_CASE ("Engine: key switch, last mode latches and starts at the default", "[select]")
{
    auto i = withRule ({});
    i.voice.keySwitch = KeySwitchRange { 24, 26, 25, {} };
    i.groups[0].rules.keySwitch = KeySwitchRule { 24, 24, KeySwitchMode::last };
    i.groups[1].rules.keySwitch = KeySwitchRule { 25, 26, KeySwitchMode::last };

    Rig rig;
    rig.load (i);

    CHECK (ruleGroupPlays (rig, {}));                       // the default, 25
    CHECK (! ruleGroupPlays (rig, { on (0, 24), off (8, 24) }));
    CHECK (! ruleGroupPlays (rig, {}));                     // it latched
    CHECK (ruleGroupPlays (rig, { on (0, 26), off (8, 26) }));

    SECTION ("key-switch keys play nothing")
    {
        rig.log.clear();
        rig.run ({ on (rig.engine.time() + 1, 24), on (rig.engine.time() + 2, 25) }, 64);
        CHECK (rig.log.starts() == 0);
    }
}

TEST_CASE ("Engine: key switch, down, up and previous modes", "[select]")
{
    auto i = withRule ({});
    i.voice.keySwitch = KeySwitchRange { 24, 31, 24, {} };

    SECTION ("down: a key of the range is held now")
    {
        i.groups[1].rules.keySwitch = KeySwitchRule { 30, 31, KeySwitchMode::down };
        Rig rig;
        rig.load (i);
        CHECK (! ruleGroupPlays (rig, {}));
        CHECK (ruleGroupPlays (rig, { on (0, 31) }));
        CHECK (! ruleGroupPlays (rig, { off (0, 31) }));
    }

    SECTION ("up: none is")
    {
        i.groups[1].rules.keySwitch = KeySwitchRule { 30, 31, KeySwitchMode::up };
        Rig rig;
        rig.load (i);
        CHECK (ruleGroupPlays (rig, {}));
        CHECK (! ruleGroupPlays (rig, { on (0, 30) }));
        CHECK (ruleGroupPlays (rig, { off (0, 30) }));
    }

    SECTION ("previous: the note-on before this one")
    {
        i.groups[1].rules.keySwitch = KeySwitchRule { 50, 52, KeySwitchMode::previous };
        Rig rig;
        rig.load (i);
        CHECK (! ruleGroupPlays (rig, {}));
        CHECK (ruleGroupPlays (rig, { on (0, 51), off (4, 51) }));
        CHECK (! ruleGroupPlays (rig, { on (0, 53), off (4, 53) }));
    }
}

TEST_CASE ("Engine: CC range rule at its edges", "[select]")
{
    Rules r;
    r.cc.push_back ({ 20, 64, 100 });
    Rig rig;
    rig.load (withRule (r));

    CHECK (! ruleGroupPlays (rig, {}));
    CHECK (! ruleGroupPlays (rig, { cc (0, 20, 63) }));
    CHECK (ruleGroupPlays (rig, { cc (0, 20, 64) }));
    CHECK (ruleGroupPlays (rig, { cc (0, 20, 100) }));
    CHECK (! ruleGroupPlays (rig, { cc (0, 20, 101) }));

    SECTION ("up to four CC rules combine with AND")
    {
        Rules both;
        both.cc.push_back ({ 20, 64, 127 });
        both.cc.push_back ({ 21, 0, 10 });
        Rig rig2;
        rig2.load (withRule (both));
        CHECK (ruleGroupPlays (rig2, { cc (0, 20, 64) }));
        CHECK (! ruleGroupPlays (rig2, { cc (0, 21, 11) }));
    }
}

TEST_CASE ("Engine: articulation from the articulation CC, else 0", "[select]")
{
    Rules r;
    r.articulation = IntRange { 5, 6 };

    SECTION ("from the CC")
    {
        auto i = withRule (r);
        i.voice.articulationCc = 32;
        Rig rig;
        rig.load (i);
        CHECK (! ruleGroupPlays (rig, {}));
        CHECK (ruleGroupPlays (rig, { cc (0, 32, 5) }));
        CHECK (ruleGroupPlays (rig, { cc (0, 32, 6) }));
        CHECK (! ruleGroupPlays (rig, { cc (0, 32, 7) }));
    }

    SECTION ("no articulation CC: the ID is 0")
    {
        r.articulation = IntRange { 0, 0 };
        Rig rig;
        rig.load (withRule (r));
        CHECK (ruleGroupPlays (rig, { cc (0, 32, 5) }));
    }
}

TEST_CASE ("Engine: MIDI channel rule, MPE members count as their master", "[select]")
{
    Rules r;
    r.channel = IntRange { 2, 3 };

    Rig rig;
    rig.load (withRule (r));
    CHECK (! ruleGroupPlays (rig, {}, 60, 0));
    CHECK (ruleGroupPlays (rig, {}, 60, 1));
    CHECK (ruleGroupPlays (rig, {}, 60, 2));
    CHECK (! ruleGroupPlays (rig, {}, 60, 3));

    SECTION ("with MPE on the lower zone, channel 2 is a member: it reads as channel 1")
    {
        r.channel = IntRange { 1, 1 };
        auto i = withRule (r);
        i.voice.mpe = MpeMode::lower;
        Rig mpe;
        mpe.load (i);
        CHECK (ruleGroupPlays (mpe, {}, 60, 1));
        CHECK (ruleGroupPlays (mpe, {}, 60, 9));
    }

    SECTION ("upper zone members read as channel 16")
    {
        r.channel = IntRange { 16, 16 };
        auto i = withRule (r);
        i.voice.mpe = MpeMode::upper;
        Rig mpe;
        mpe.load (i);
        CHECK (ruleGroupPlays (mpe, {}, 60, 14));
        CHECK (ruleGroupPlays (mpe, {}, 60, 0));        // fifteen members: channel 1 is one too
    }
}

TEST_CASE ("Engine: bend range rule reads the raw channel bend", "[select]")
{
    Rules r;
    r.bend = FloatRange { 0.5f, 1.0f };
    Rig rig;
    rig.load (withRule (r));
    CHECK (! ruleGroupPlays (rig, {}));
    CHECK (ruleGroupPlays (rig, { bend (0, 0.5f) }));
    CHECK (! ruleGroupPlays (rig, { bend (0, 0.49f) }));
    CHECK (ruleGroupPlays (rig, { bend (0, 1.0f) }));
}

TEST_CASE ("Engine: tempo rule, 120 BPM without a host tempo", "[select]")
{
    Rules r;
    r.tempo = FloatRange { 100.0f, 130.0f };
    Rig rig;
    rig.load (withRule (r));
    CHECK (ruleGroupPlays (rig, {}));

    rig.context.transport.hasTempo = true;
    rig.context.transport.tempoBpm = 140.0;
    CHECK (! ruleGroupPlays (rig, {}));
    rig.context.transport.tempoBpm = 100.0;
    CHECK (ruleGroupPlays (rig, {}));
}

TEST_CASE ("Engine: first-note and legato-only triggers count keys, not the pedal", "[select]")
{
    auto i = withRule ({});
    i.groups[0].rules.trigger = Trigger::first;
    i.groups[1].rules.trigger = Trigger::legato;
    Rig rig;
    rig.load (i);

    rig.run ({ on (10, 60), on (100, 62), off (200, 60), off (210, 62), cc (300, 64, 127), on (400, 64), off (500, 64), on (600, 65) }, 1024);
    const auto starts = rig.log.of (VoiceEvent::Kind::start);
    REQUIRE (starts.size() == 4);
    CHECK ((starts[0].group == 0 && starts[0].key == 60));   // alone: first
    CHECK ((starts[1].group == 1 && starts[1].key == 62));   // 60 held: legato
    CHECK ((starts[2].group == 0 && starts[2].key == 64));
    CHECK ((starts[3].group == 0 && starts[3].key == 65));   // 64 only sustained by the pedal: first
}

TEST_CASE ("Engine: rules combine with AND; mute and solo", "[select]")
{
    Rules r;
    r.cc.push_back ({ 20, 64, 127 });
    r.bend = FloatRange { 0.0f, 1.0f };

    SECTION ("AND")
    {
        Rig rig;
        rig.load (withRule (r));
        CHECK (! ruleGroupPlays (rig, { cc (0, 20, 64), bend (1, -0.5f) }));
        CHECK (ruleGroupPlays (rig, { bend (0, 0.5f) }));
        CHECK (! ruleGroupPlays (rig, { cc (0, 20, 0) }));
    }

    SECTION ("a muted group never plays; a soloed one silences the rest")
    {
        auto i = withRule ({});
        i.groups[1].mute = true;
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60) }, 64);
        CHECK (startedGroups (rig.log) == std::vector<int> { 0 });

        i.groups[1].mute = false;
        i.groups[1].solo = true;
        Rig solo;
        solo.load (i);
        solo.run ({ on (0, 60) }, 64);
        CHECK (startedGroups (solo.log) == std::vector<int> { 1 });
    }
}

TEST_CASE ("Engine: velocity ranges select layers by the selection velocity", "[select]")
{
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 127, 1, 64), makeZone (0, 127, 65, 127) }));
    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60, 64.0f / 127.0f), on (10, 61, 65.0f / 127.0f), on (20, 62, 1.0f / 127.0f) }, 64);

    const auto zones = rig.log.startedZones();
    REQUIRE (zones.size() == 3);
    CHECK (zones[0] == i.groups[0].zones[0].handle);
    CHECK (zones[1] == i.groups[0].zones[1].handle);
    CHECK (zones[2] == i.groups[0].zones[0].handle);

    SECTION ("Sample select moves the selection velocity")
    {
        Rig moved;
        moved.voices->modulation.noteOn[ModTarget::sampleSelect] = 10.0f;
        moved.load (i);
        moved.run ({ on (0, 60, 60.0f / 127.0f) }, 64);
        CHECK (moved.log.startedZones() == std::vector<Handle> { i.groups[0].zones[1].handle });
    }
}

TEST_CASE ("Engine: a zone with no sample or a sample still loading plays nothing", "[select]")
{
    auto i = simpleInstrument();
    i.groups[0].zones.push_back (makeZone (0, 127, 1, 127, 60, "missing"));
    i.groups[0].zones.push_back (makeZone (0, 127, 1, 127, 60, "loading"));

    auto loading = makeSample ("loading");
    std::const_pointer_cast<agate::stream::SampleData> (loading.data)->ready.store (false);

    Rig rig;
    rig.load (i, { makeSample ("s1"), loading });
    rig.run ({ on (0, 60) }, 64);
    CHECK (rig.log.startedZones() == std::vector<Handle> { i.groups[0].zones[0].handle });
}

//==============================================================================
TEST_CASE ("Crossfade: complementary overlaps sum to 1 in gain or power", "[crossfade]")
{
    const auto n = GENERATE (1, 2, 5, 12);
    SnapshotZone lower, upper;
    lower.keyLo = 40;
    lower.keyHi = 60;
    lower.keyFadeOut = n;
    upper.keyLo = 60 - n + 1;
    upper.keyHi = 90;
    upper.keyFadeIn = n;

    for (int key = upper.keyLo; key <= lower.keyHi; ++key)
    {
        const auto a = fadeOut ((float) key, lower.keyHi, lower.keyFadeOut);
        const auto b = fadeIn ((float) key, upper.keyLo, upper.keyFadeIn);
        CHECK_THAT (a + b, WithinAbs (1.0, 1.0e-6));

        const auto gl = zoneCrossfade (lower, CrossfadeCurve::linearGain, (float) key, 127.0f, false);
        const auto gu = zoneCrossfade (upper, CrossfadeCurve::linearGain, (float) key, 127.0f, false);
        CHECK_THAT (gl + gu, WithinAbs (1.0, 1.0e-6));

        const auto pl = zoneCrossfade (lower, CrossfadeCurve::equalPower, (float) key, 127.0f, false);
        const auto pu = zoneCrossfade (upper, CrossfadeCurve::equalPower, (float) key, 127.0f, false);
        CHECK_THAT (pl * pl + pu * pu, WithinAbs (1.0, 1.0e-6));
    }

    // Outside the overlap each zone is at exactly 1 (Gate 1 needs no multiply there).
    CHECK (juce::exactlyEqual (zoneCrossfade (lower, CrossfadeCurve::equalPower, (float) (upper.keyLo - 1), 127.0f, false), 1.0f));
    CHECK (juce::exactlyEqual (zoneCrossfade (upper, CrossfadeCurve::linearDb, (float) (lower.keyHi + 1), 127.0f, false), 1.0f));
}

TEST_CASE ("Crossfade: the linear dB curve is a straight line from -60 dB", "[crossfade]")
{
    CHECK (juce::exactlyEqual (crossfadeGain (CrossfadeCurve::linearDb, 0.0f), 0.0f));
    CHECK (juce::exactlyEqual (crossfadeGain (CrossfadeCurve::linearDb, 1.0f), 1.0f));
    for (const auto f : { 0.1f, 0.25f, 0.5f, 0.9f })
        CHECK_THAT (20.0 * std::log10 (crossfadeGain (CrossfadeCurve::linearDb, f)), WithinAbs (-60.0 * (1.0 - f), 1.0e-4));

    CHECK_THAT (crossfadeGain (CrossfadeCurve::equalPower, 0.5f), WithinAbs (std::sqrt (0.5), 1.0e-7));
    CHECK (juce::exactlyEqual (crossfadeGain (CrossfadeCurve::linearGain, 0.25f), 0.25f));
}

TEST_CASE ("Crossfade: a velocity overlap starts both layers with complementary gains", "[crossfade]")
{
    auto soft = makeZone (0, 127, 1, 80);
    auto loud = makeZone (0, 127, 61, 127);
    soft.velFadeOut = 20;
    loud.velFadeIn = 20;

    Instrument i;
    i.groups.push_back (makeGroup ({ soft, loud }));
    i.groups[0].crossfadeCurve = CrossfadeCurve::linearGain;
    i.voice.env[0].velocity = 0.0f;     // velocity changes only the layer gains here

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60, 70.0f / 127.0f) }, 64);

    REQUIRE (rig.log.starts() == 2);
    const auto a = rig.voice (rig.slotOfStart (0)).left;
    const auto b = rig.voice (rig.slotOfStart (1)).left;
    CHECK_THAT (a + b, WithinAbs (1.0, 1.0e-6));
    CHECK_THAT (a, WithinAbs (11.0 / 21.0, 1.0e-6));
}

TEST_CASE ("Crossfade: a CC source starts every layer and the gains follow the CC", "[crossfade]")
{
    // Both layers span the whole CC range, so complementary widths are the full 127 steps.
    auto soft = makeZone (0, 127, 1, 127);
    auto loud = makeZone (0, 127, 1, 127);
    soft.velFadeOut = 127;
    loud.velFadeIn = 127;

    Instrument i;
    i.groups.push_back (makeGroup ({ soft, loud }));
    i.groups[0].crossfadeSource = CrossfadeSource::cc;
    i.groups[0].crossfadeNumber = 1;
    i.groups[0].crossfadeCurve = CrossfadeCurve::equalPower;
    i.voice.env[0].velocity = 0.0f;

    Rig rig;
    rig.load (i);
    rig.run ({ cc (0, 1, 0), on (8, 60, 0.1f) }, 64);
    REQUIRE (rig.log.starts() == 2);
    auto& a = rig.voice (rig.slotOfStart (0));
    auto& b = rig.voice (rig.slotOfStart (1));

    auto powerSum = [&] { return a.left * a.left + b.left * b.left; };
    CHECK (a.left > 0.99f);
    CHECK (b.left < 0.03f);
    CHECK_THAT (powerSum(), WithinAbs (1.0, 1.0e-5));

    rig.run ({ cc (rig.engine.time() + 3, 1, 127) }, 64);
    CHECK (a.left < 0.03f);
    CHECK (b.left > 0.99f);

    rig.run ({ cc (rig.engine.time() + 3, 1, 64) }, 64);
    CHECK_THAT (powerSum(), WithinAbs (1.0, 1.0e-5));
}

//==============================================================================
namespace
{
    Instrument chainOf (int groups, RoundRobinMode mode, std::vector<int> positions = {})
    {
        Instrument i;
        for (int g = 0; g < groups; ++g)
        {
            i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
            const auto position = positions.empty() ? g + 1 : positions[(size_t) g];
            const auto length = positions.empty() ? groups : *std::max_element (positions.begin(), positions.end());
            i.groups.back().rules.roundRobin = RoundRobinRule { "rr", position, length, mode };
        }
        return i;
    }

    std::vector<Event> repeatedNotes (int count, int key, std::int32_t spacing = 64, std::int32_t start = 0)
    {
        std::vector<Event> events;
        for (int n = 0; n < count; ++n)
        {
            events.push_back (on (start + n * spacing, key));
            events.push_back (off (start + n * spacing + spacing / 2, key));
        }
        return events;
    }
} // namespace

TEST_CASE ("Round robin: a chain cycles per key", "[roundrobin]")
{
    Rig rig;
    rig.load (chainOf (3, RoundRobinMode::cycle));
    rig.run ({ on (0, 60), on (64, 60), on (128, 62), on (192, 60), on (256, 60), on (320, 62) }, 512);
    CHECK (startedGroups (rig.log) == std::vector<int> { 0, 1, 0, 2, 0, 1 });
}

TEST_CASE ("Round robin: groups sharing a position play together", "[roundrobin]")
{
    Rig rig;
    rig.load (chainOf (4, RoundRobinMode::cycle, { 1, 1, 2, 2 }));
    rig.run (repeatedNotes (3, 60), 256);
    CHECK (startedGroups (rig.log) == std::vector<int> { 0, 1, 2, 3, 0, 1 });
}

TEST_CASE ("Round robin: a note that reaches no group of the chain does not advance it", "[roundrobin]")
{
    auto i = chainOf (2, RoundRobinMode::cycle);
    for (auto& g : i.groups)
        g.rules.cc.push_back ({ 20, 64, 127 });

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60), on (64, 60), cc (100, 20, 127), on (128, 60), on (192, 60) }, 256);
    CHECK (startedGroups (rig.log) == std::vector<int> { 0, 1 });
}

TEST_CASE ("Round robin: random never repeats and covers every position evenly", "[roundrobin]")
{
    constexpr int length = 4, notes = 10000;
    Rig rig;
    rig.load (chainOf (length, RoundRobinMode::random));
    rig.run (repeatedNotes (notes, 60, 16), (std::int64_t) notes * 16 + 64, 512);

    const auto groups = startedGroups (rig.log);
    REQUIRE (groups.size() == (size_t) notes);

    std::array<int, length> counts {};
    int repeats = 0;
    for (size_t n = 0; n < groups.size(); ++n)
    {
        ++counts[(size_t) groups[n]];
        repeats += n > 0 && groups[n] == groups[n - 1] ? 1 : 0;
    }

    CHECK (repeats == 0);

    // Without repeats each draw is uniform over the other three: the counts stay uniform overall.
    double chi2 = 0.0;
    const auto expected = (double) notes / length;
    for (auto c : counts)
        chi2 += ((double) c - expected) * ((double) c - expected) / expected;
    CHECK (chi2 < 16.27);  // χ², 3 degrees of freedom, p = 0.001
}

TEST_CASE ("Round robin: sequences repeat from the seed and change with it", "[roundrobin]")
{
    auto sequence = [] (std::uint32_t seed)
    {
        auto i = chainOf (5, RoundRobinMode::random);
        i.voice.seed = seed;
        Rig rig;
        rig.load (i);
        rig.run (repeatedNotes (40, 60), 40 * 64);
        return startedGroups (rig.log);
    };

    CHECK (sequence (7u) == sequence (7u));
    CHECK (sequence (7u) != sequence (8u));

    SECTION ("a reset reseeds")
    {
        auto i = chainOf (5, RoundRobinMode::random);
        Rig rig;
        rig.load (i);
        rig.run (repeatedNotes (20, 60), 20 * 64);
        const auto first = startedGroups (rig.log);
        rig.engine.reset();
        rig.log.clear();
        rig.run (repeatedNotes (20, 60), 20 * 64);
        CHECK (startedGroups (rig.log) == first);
    }
}

TEST_CASE ("Round robin: zone round robin cycles per group and key", "[roundrobin]")
{
    Instrument i;
    i.groups.push_back (makeGroup());
    for (int p = 1; p <= 3; ++p)
    {
        auto z = makeZone (0, 127);
        z.rrPosition = p;
        z.rrLength = 3;
        i.groups[0].zones.push_back (z);
    }

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60), on (64, 60), on (128, 61), on (192, 60), on (256, 60) }, 320);

    const auto& z = i.groups[0].zones;
    CHECK (rig.log.startedZones() == std::vector<Handle> { z[0].handle, z[1].handle, z[0].handle, z[2].handle, z[0].handle });
}

TEST_CASE ("Round robin: counters follow their chain and group across edits", "[roundrobin][snapshot]")
{
    // Review M1b: a chain's length change kept its counters; zone counters stayed with a group index.
    SECTION ("a chain whose length changes starts again")
    {
        Instrument i;
        for (int p = 1; p <= 4; ++p)
        {
            i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
            i.groups.back().rules.roundRobin = RoundRobinRule { "rr", p, 4, RoundRobinMode::cycle };
        }
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60), off (100, 60), on (200, 60), off (300, 60) }, 400);
        i.groups.pop_back();
        for (auto& g : i.groups)
            g.rules.roundRobin->length = 3;
        rig.load (i);
        rig.run ({ on (500, 60), off (600, 60) }, 300);

        const auto starts = rig.log.of (VoiceEvent::Kind::start);
        REQUIRE (starts.size() == 3);
        CHECK (starts[2].group == 0);
    }

    SECTION ("a level edit keeps the cycle")
    {
        Instrument i;
        for (int p = 1; p <= 3; ++p)
        {
            i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
            i.groups.back().rules.roundRobin = RoundRobinRule { "rr", p, 3, RoundRobinMode::cycle };
        }
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60), off (100, 60), on (200, 60), off (300, 60) }, 400);
        i.groups[0].levelDb = -3.0f;
        rig.load (i);
        rig.run ({ on (500, 60), off (600, 60) }, 300);

        const auto starts = rig.log.of (VoiceEvent::Kind::start);
        REQUIRE (starts.size() == 3);
        CHECK (starts[2].group == 2);
    }

    SECTION ("a zone round robin keeps its place when a group is inserted before its own")
    {
        Instrument i;
        auto a = makeZone (0, 127), b = makeZone (0, 127);
        a.rrPosition = 1;
        a.rrLength = 2;
        b.rrPosition = 2;
        b.rrLength = 2;
        i.groups.push_back (makeGroup ({ a, b }));
        Rig rig;
        rig.load (i);
        rig.run ({ on (0, 60), off (100, 60) }, 200);
        i.groups.insert (i.groups.begin(), makeGroup ({ makeZone (100, 100) }));
        rig.load (i);
        rig.run ({ on (300, 60), off (400, 60) }, 300);

        CHECK (rig.log.startedZones() == std::vector<Handle> { a.handle, b.handle });
    }
}

TEST_CASE ("Round robin: random ranges share one draw per note across groups", "[roundrobin]")
{
    Instrument i;
    for (int g = 0; g < 2; ++g)
    {
        auto lo = makeZone (0, 127);
        auto hi = makeZone (0, 127);
        lo.randomHi = 0.5f;
        hi.randomLo = 0.5f;
        i.groups.push_back (makeGroup ({ lo, hi }));
    }

    Rig rig;
    rig.load (i);
    rig.run (repeatedNotes (200, 60, 32), 200 * 32);

    const auto zones = rig.log.startedZones();
    REQUIRE (zones.size() == 400);

    int low = 0;
    for (size_t n = 0; n < zones.size(); n += 2)
    {
        const bool firstLow = zones[n] == i.groups[0].zones[0].handle;
        const bool secondLow = zones[n + 1] == i.groups[1].zones[0].handle;
        CHECK (firstLow == secondLow);
        low += firstLow ? 1 : 0;
    }

    CHECK (low > 60);
    CHECK (low < 140);
}
