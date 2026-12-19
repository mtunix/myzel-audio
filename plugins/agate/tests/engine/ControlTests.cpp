#include "EngineRig.h"

#include "dsp/engine/Selection.h"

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

    ResolvedSample streaming (const juce::String& id = "s1")
    {
        auto s = makeSample (id);
        std::const_pointer_cast<agate::stream::SampleData> (s.data)->wholeFile = false;
        return s;
    }

    Instrument flat()
    {
        auto i = simpleInstrument();
        i.voice.env[0].velocity = 0.0f;
        return i;
    }
} // namespace

TEST_CASE ("Control: a streaming voice short of data fades out once, 2 ms, and is counted", "[control][underrun]")
{
    Rig rig;
    rig.load (simpleInstrument(), { streaming() });
    rig.run ({ on (0, 60) }, 64);
    const auto slot = rig.slotOfStart (0);

    rig.player (slot).ahead = 100;      // under 1.25 × (16 + 96) frames at r = 1
    rig.run ({}, 64);

    const auto k = rig.log.of (Kind::kill);
    REQUIRE (k.size() == 1);
    CHECK (k[0].reason == Reason::underrun);
    CHECK (k[0].fadeSamples == 96);
    CHECK (k[0].time == 64);
    CHECK (rig.engine.telemetry().underruns.load() == 1);

    rig.run ({}, 64);
    CHECK (rig.engine.telemetry().underruns.load() == 1);
    CHECK (rig.stream->waits == 0);

    SECTION ("a resident sample is never checked")
    {
        Rig resident;
        resident.load (simpleInstrument());
        resident.run ({ on (0, 60) }, 64);
        resident.player (resident.slotOfStart (0)).ahead = 0;
        resident.run ({}, 64);
        CHECK (resident.log.of (Kind::kill).empty());
    }
}

TEST_CASE ("Control: offline, a voice short of data waits for it", "[control][underrun]")
{
    Rig rig;
    rig.context.offline = true;
    rig.load (simpleInstrument(), { streaming() });
    rig.run ({ on (0, 60) }, 64);
    const auto slot = rig.slotOfStart (0);
    CHECK (rig.player (slot).params.tier == agate::player::Tier::render);

    rig.player (slot).ahead = 10;
    rig.run ({}, 64);
    CHECK (rig.stream->waits == 4);
    CHECK (rig.log.of (Kind::kill).empty());

    rig.stream->dataArrives = false;    // the file failed: the voice fades as an underrun
    rig.run ({}, 16);
    CHECK (rig.log.count (Kind::kill, Reason::underrun) == 1);
}

TEST_CASE ("Control: a starved read counts one hard underrun per voice", "[control][underrun]")
{
    Rig rig;
    rig.load (simpleInstrument(), { streaming() });
    rig.run ({ on (0, 60) }, 64);
    rig.player (rig.slotOfStart (0)).starve = true;
    rig.run ({}, 256);
    CHECK (rig.engine.telemetry().hardUnderruns.load() == 1);
}

TEST_CASE ("Control: the start ramp is skipped only at the file's first frame, forward", "[control][clicks]")
{
    auto i = flat();
    auto late = makeZone (0, 127);
    late.start = 100;
    auto backwards = makeZone (0, 127);
    backwards.reverse = true;
    i.groups[0].zones.push_back (late);
    i.groups[0].zones.push_back (backwards);

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60) }, 64);
    REQUIRE (rig.log.starts() == 3);
    CHECK (rig.voice (rig.slotOfStart (0)).started.startRampSamples == 0);
    CHECK (rig.voice (rig.slotOfStart (1)).started.startRampSamples == 96);
    CHECK (rig.voice (rig.slotOfStart (2)).started.startRampSamples == 96);
    CHECK (rig.player (rig.slotOfStart (2)).params.offset == 0);

    SECTION ("Sample start moves the offset over min (length, 20 s), and ramps")
    {
        Rig moved;
        moved.voices->modulation.noteOn[ModTarget::sampleStart] = 0.5f;
        moved.load (flat());
        moved.run ({ on (0, 60) }, 64);
        CHECK (moved.player (moved.slotOfStart (0)).params.offset == 240000);
        CHECK (moved.voice (moved.slotOfStart (0)).started.startRampSamples == 96);

        Rig longFile;
        longFile.voices->modulation.noteOn[ModTarget::sampleStart] = 1.0f;
        longFile.load (flat(), { makeSample ("s1", 48000 * 60) });
        longFile.run ({ on (0, 60) }, 64);
        CHECK (longFile.player (longFile.slotOfStart (0)).params.offset == 48000 * 20);
    }
}

TEST_CASE ("Control: the engine's own targets: pitch, level, volume, pan", "[control]")
{
    Rig rig;
    auto& m = rig.voices->modulation.tick;
    m[ModTarget::pitch] = 12.0f;
    m[ModTarget::level] = 1.0f;
    m[ModTarget::volume] = -6.0f;
    m[ModTarget::pan] = -0.5f;
    rig.load (flat());
    rig.run ({ on (3, 60) }, 64);

    const auto slot = rig.slotOfStart (0);
    CHECK_THAT (rig.player (slot).params.ratio, WithinRel (2.0, 1.0e-12));
    CHECK_THAT (rig.player (slot).ratio, WithinRel (2.0, 1.0e-12));
    const auto gain = 2.0 * std::pow (10.0, -6.0 / 20.0);
    CHECK_THAT (rig.voice (slot).left, WithinRel (gain, 1.0e-6));
    CHECK_THAT (rig.voice (slot).right, WithinRel (gain * std::sqrt (0.5), 1.0e-6));

    SECTION ("each clamps to its range")
    {
        m[ModTarget::level] = 9.0f;
        m[ModTarget::volume] = 50.0f;
        m[ModTarget::pan] = 3.0f;
        rig.run ({}, 32);
        CHECK_THAT (rig.voice (slot).right, WithinRel (4.0 * std::pow (10.0, 24.0 / 20.0), 1.0e-5));
        CHECK_THAT (rig.voice (slot).left, WithinAbs (0.0, 1.0e-4));
    }
}

TEST_CASE ("Control: loop position and length move the loop at the next pass", "[control]")
{
    auto i = flat();
    auto& z = i.groups[0].zones[0];
    z.loop.mode = LoopMode::forward;
    z.loop.start = 1000;
    z.loop.end = 3000;

    Rig rig;
    rig.voices->modulation.tick[ModTarget::loopPosition] = 0.5f;
    rig.load (i);
    rig.run ({ on (0, 60) }, 64);

    const auto slot = rig.slotOfStart (0);
    CHECK (rig.player (slot).params.region.loop.start == 2000);
    CHECK (rig.player (slot).params.region.loop.end == 4000);
    CHECK (rig.player (slot).loopSets == 0);

    rig.voices->modulation.tick[ModTarget::loopLength] = 1.0f;
    rig.run ({}, 32);
    CHECK (rig.player (slot).loopSets == 1);
    CHECK (rig.player (slot).region.loop.start == 2000);
    CHECK (rig.player (slot).region.loop.end == 6000);

    rig.voices->modulation.tick[ModTarget::loopLength] = -3.0f;    // ×0.5 at most
    rig.run ({}, 32);
    CHECK (rig.player (slot).region.loop.end == 3000);
}

TEST_CASE ("Control: host parameters and offsets reach the voice's control values", "[control]")
{
    auto i = flat();
    i.voice.filters[0].keyTrack = 0.5f;
    i.voice.filters[0].keyCenter = 60;
    i.voice.env[1].attack = 0.5f;
    i.groups[0].offsets.cutoff[0] = -2.0f;
    i.groups[0].offsets.envTime[1][1] = -1.0f;
    i.groups[0].zones[0].offsets.cutoff[0] = 5.0f;
    i.groups[0].zones[0].offsets.resonance[0] = 0.1f;
    i.groups[0].zones[0].offsets.envTime[0][1] = 0.02f;
    i.groups[0].zones[0].offsets.envSustain[0] = 0.6f;

    Rig rig;
    auto& p = rig.context.parameters;
    p.filterCutoff[0] = 1000.0f;
    p.filterResonance[0] = 0.3f;
    p.ampAttack = 0.01f;
    p.ampDecay = 0.2f;
    p.ampSustain = 0.5f;
    p.ampRelease = 0.3f;
    p.tune = 12.0f;
    p.pan = -1.0f;
    p.quality = agate::player::Tier::high;
    rig.context.transport.hasTempo = true;
    rig.context.transport.tempoBpm = 90.0;
    rig.load (i);
    rig.run ({ on (0, 72) }, 64);

    const auto slot = rig.slotOfStart (0);
    const auto& c = rig.voice (slot).control;
    CHECK_THAT (c.cutoffSt[0], WithinAbs (69.0 + 12.0 * std::log2 (1000.0 / 440.0) + 3.0 + 6.0, 1.0e-4));
    CHECK_THAT (c.resonance[0], WithinAbs (0.4, 1.0e-6));
    CHECK_THAT (c.envelopes[0].attack, WithinAbs (0.03, 1.0e-7));
    CHECK_THAT (c.envelopes[0].decay, WithinAbs (0.2, 1.0e-7));
    CHECK (juce::exactlyEqual (c.envelopes[0].sustain, 1.0f));
    CHECK_THAT (c.envelopes[0].release, WithinAbs (0.3, 1.0e-7));
    CHECK (juce::exactlyEqual (c.envelopes[1].attack, 0.0f));
    CHECK (juce::exactlyEqual (c.tempoBpm, 90.0));

    CHECK_THAT (rig.player (slot).params.ratio, WithinRel (4.0, 1.0e-12));     // key +12 and Tune +12
    CHECK (rig.player (slot).params.tier == agate::player::Tier::high);
    CHECK (juce::exactlyEqual (rig.voice (slot).left, 1.0f));
    CHECK_THAT (rig.voice (slot).right, WithinAbs (0.0, 1.0e-7));
}

TEST_CASE ("Control: at the identity every gain is exactly 1, so no stage multiplies", "[control]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60, 1.0f) }, 64);
    const auto slot = rig.slotOfStart (0);
    CHECK (juce::exactlyEqual (rig.voice (slot).left, 1.0f));
    CHECK (juce::exactlyEqual (rig.voice (slot).right, 1.0f));
    CHECK (juce::exactlyEqual (rig.player (slot).params.ratio, 1.0));
    CHECK (juce::exactlyEqual (rig.voice (slot).started.ampVelocityGain, 1.0f));
    CHECK (juce::exactlyEqual (rig.buffers[0][0][10], 1.0f));
}

TEST_CASE ("Control: the amplitude velocity gain is the curve to the power of ENV 1's sensitivity", "[control]")
{
    auto i = simpleInstrument();
    i.voice.env[0].velocity = 0.5f;
    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60, 64.0f / 127.0f) }, 64);
    const auto& v = rig.voice (rig.slotOfStart (0));
    CHECK_THAT (v.started.ampVelocityGain, WithinRel (64.0 / 127.0, 1.0e-6));   // (v²)^0.5
    CHECK_THAT (v.left, WithinRel (64.0 / 127.0, 1.0e-6));
}

TEST_CASE ("Control: reset silences, rewinds the clock and frees every voice", "[control]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60), on (10, 62) }, 512);
    REQUIRE (rig.activeVoices() == 2);

    rig.engine.reset();
    CHECK (rig.engine.time() == 0);
    CHECK (rig.activeVoices() == 0);

    rig.log.clear();
    rig.run ({ on (5, 64) }, 64);
    CHECK (rig.log.of (Kind::start).at (0).slot == 0);
    CHECK (rig.log.of (Kind::start).at (0).time == 5);
}

TEST_CASE ("Control: fades and ramps follow the sample rate", "[control]")
{
    auto i = simpleInstrument();
    i.voice.polyphony = 1;
    Rig rig (44100.0);
    rig.load (i);
    rig.run ({ on (0, 60), on (100, 62) }, 128);
    const auto k = rig.log.of (Kind::kill);
    REQUIRE (k.size() == 1);
    CHECK (k[0].fadeSamples == 265);
    CHECK (rig.voice (rig.slotOfStart (1)).started.startRampSamples == 0);
}

TEST_CASE ("Control: a sounding voice's control values follow every host parameter that changes under it", "[control]")
{
    // The engine recomputes a voice's control only when its inputs move (NOTES.md, Performance): each one must move it.
    auto i = flat();
    Rig rig;
    auto& p = rig.context.parameters;
    p.filterCutoff[0] = 1000.0f;
    rig.context.transport.hasTempo = true;
    rig.context.transport.tempoBpm = 90.0;
    rig.load (i);
    rig.run ({ on (0, 60) }, 64);
    const auto slot = rig.slotOfStart (0);
    const auto control = [&] { return rig.voice (slot).control; };

    p.filterCutoff[0] = 2000.0f;
    rig.run ({}, 32);
    CHECK_THAT (control().cutoffSt[0], WithinAbs (69.0 + 12.0 * std::log2 (2000.0 / 440.0), 1.0e-4));

    p.filterResonance[0] = 0.7f;
    rig.run ({}, 32);
    CHECK_THAT (control().resonance[0], WithinAbs (0.7, 1.0e-6));

    p.ampDecay = 0.9f;
    rig.run ({}, 32);
    CHECK_THAT (control().envelopes[0].decay, WithinAbs (0.9, 1.0e-7));

    p.ampSustain = 0.25f;
    rig.run ({}, 32);
    CHECK_THAT (control().envelopes[0].sustain, WithinAbs (0.25, 1.0e-7));

    p.ampRelease = 1.5f;
    rig.run ({}, 32);
    CHECK_THAT (control().envelopes[0].release, WithinAbs (1.5, 1.0e-7));

    p.ampAttack = 0.4f;
    rig.run ({}, 32);
    CHECK_THAT (control().envelopes[0].attack, WithinAbs (0.4, 1.0e-7));

    rig.context.transport.tempoBpm = 132.0;
    rig.run ({}, 32);
    CHECK (juce::exactlyEqual (control().tempoBpm, 132.0));

    rig.context.transport.hasTempo = false;
    rig.run ({}, 32);
    CHECK (juce::exactlyEqual (control().tempoBpm, 120.0));
}
