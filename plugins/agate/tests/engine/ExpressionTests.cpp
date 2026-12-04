#include "EngineRig.h"

#include "dsp/engine/MidiDecoder.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

using namespace agate::testing;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
    using Kind = VoiceEvent::Kind;

    Event macroOffset (std::int32_t t, int macro, float value, int key = -1, int channel = -1, std::int32_t noteId = -1)
    {
        auto e = expression (t, Expression::volume, value, key, channel, noteId);
        e.type = EventType::noteMacro;
        e.number = (std::int16_t) macro;
        return e;
    }

    Event mpeLayout (std::int32_t t, bool upper, int members)
    {
        Event e;
        e.time = t;
        e.type = EventType::mpeLayout;
        e.number = upper ? 1 : 0;
        e.value = (float) members;
        return e;
    }

    Instrument flatVelocity()
    {
        auto i = simpleInstrument();
        i.voice.env[0].velocity = 0.0f;
        return i;
    }
} // namespace

TEST_CASE ("Expression: CLAP values are statements, applied from the note-on's first sample", "[expression]")
{
    Rig rig;
    rig.load (flatVelocity());
    rig.run ({ on (5, 60, 1.0f, 0, 3), expression (5, Expression::volume, 0.5f, 60, 0, 3), expression (5, Expression::tuning, 12.0f, 60, 0, 3),
               expression (5, Expression::pan, 1.0f, 60, 0, 3) },
             6);

    REQUIRE (rig.log.starts() == 1);
    const auto slot = rig.slotOfStart (0);
    CHECK_THAT (rig.voice (slot).right, WithinAbs (0.5, 1.0e-7));
    CHECK_THAT (rig.voice (slot).left, WithinAbs (0.0, 1.0e-7));
    CHECK_THAT (rig.player (slot).params.ratio, WithinRel (2.0, 1.0e-12));
    CHECK (rig.log.starts() == 1);

    SECTION ("later ones glide (2 ms) to the latest value, not a sum")
    {
        rig.run ({ expression (100, Expression::volume, 0.25f, 60, 0, 3), expression (101, Expression::volume, 0.75f, -1, -1, 3) }, 1920);
        CHECK_THAT (rig.voice (slot).right, WithinAbs (0.75, 1.0e-5));
    }

    SECTION ("an expression for another note ID changes nothing")
    {
        rig.run ({ expression (100, Expression::volume, 0.1f, 60, 0, 4) }, 960);
        CHECK_THAT (rig.voice (slot).right, WithinAbs (0.5, 1.0e-7));
    }
}

TEST_CASE ("Expression: pressure, brightness, expression and vibrato reach the note's sources", "[expression]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60, 1.0f, 0, 1), expression (0, Expression::pressure, 0.4f, -1, -1, 1), expression (300, Expression::brightness, 0.9f, -1, -1, 1),
               expression (300, Expression::expression, 0.3f, -1, -1, 1), expression (300, Expression::vibrato, 0.2f, -1, -1, 1) },
             2400);

    const auto& n = rig.voice (rig.slotOfStart (0)).note;
    CHECK (juce::exactlyEqual (n.pressure, 0.4f));
    CHECK_THAT (n.slide, WithinAbs (0.9, 1.0e-5));
    CHECK_THAT (n.expression, WithinAbs (0.3, 1.0e-5));
    CHECK_THAT (n.vibrato, WithinAbs (0.2, 1.0e-5));
}

TEST_CASE ("Expression: per-note macro offsets reach the voice's note sources", "[expression]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60, 1.0f, 0, 1), on (0, 62, 1.0f, 0, 2), macroOffset (40, 2, 0.3f, -1, -1, 2) }, 64);

    CHECK (juce::exactlyEqual (rig.voice (rig.slotOfStart (1)).note.macroOffset[2], 0.3f));
    CHECK (juce::exactlyEqual (rig.voice (rig.slotOfStart (0)).note.macroOffset[2], 0.0f));
}

TEST_CASE ("Expression: poly aftertouch is the pressure of its key's notes", "[expression]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (0, 60), on (0, 62), polyPressure (16, 62, 0.8f) }, 2048);
    CHECK (juce::exactlyEqual (rig.voice (rig.slotOfStart (0)).note.pressure, 0.0f));
    CHECK_THAT (rig.voice (rig.slotOfStart (1)).note.pressure, WithinAbs (0.8, 1.0e-5));
}

TEST_CASE ("Expression: MPE member channels carry bend, pressure and slide per note", "[expression]")
{
    auto i = flatVelocity();
    i.voice.mpe = MpeMode::lower;

    Rig rig;
    rig.load (i);
    rig.run ({ bend (0, 0.5f, 1), pressure (0, 0.6f, 1), cc (0, 74, 127, 1), on (10, 60, 1.0f, 1), on (10, 60, 1.0f, 2), bend (20, 1.0f, 2) }, 4096);

    REQUIRE (rig.log.starts() == 2);
    const auto a = rig.slotOfStart (0), b = rig.slotOfStart (1);

    // Member bend × mpeBend (48): +24 st from the bend sent before the note.
    CHECK_THAT (rig.player (a).params.ratio, WithinRel (4.0, 1.0e-9));
    CHECK_THAT (rig.player (a).ratio, WithinRel (4.0, 1.0e-9));
    CHECK_THAT (rig.player (b).ratio, WithinRel (std::exp2 (4.0), 1.0e-5));
    CHECK (juce::exactlyEqual (rig.voice (a).note.pressure, 0.6f));
    CHECK (juce::exactlyEqual (rig.voice (a).note.slide, 1.0f));
    CHECK (juce::exactlyEqual (rig.voice (b).note.slide, 0.5f));

    SECTION ("the master channel's bend is the instrument's, over bendUp")
    {
        rig.run ({ bend ((std::int32_t) rig.engine.time(), 1.0f, 0) }, 2048);
        CHECK_THAT (rig.player (a).ratio, WithinRel (4.0 * std::exp2 (2.0 / 12.0), 1.0e-5));
        CHECK_THAT (rig.voice (a).instrument.bend, WithinAbs (1.0, 1.0e-5));
    }

    SECTION ("RPN 0 on a member sets the member bend range")
    {
        const auto t = (std::int32_t) rig.engine.time();
        rig.run ({ cc (t, 101, 0, 3), cc (t, 100, 0, 3), cc (t, 6, 12, 3), bend (t, 1.0f, 3), on (t + 1, 60, 1.0f, 3) }, 64);
        CHECK_THAT (rig.player (rig.slotOfStart (2)).params.ratio, WithinRel (2.0, 1.0e-9));
    }
}

TEST_CASE ("Expression: an MPE configuration message turns MPE on for the session", "[expression]")
{
    // The channel bend is smoothed (2 ms) before a voice reads it; the member bend is per note, set before its note-on.
    Rig rig;
    rig.load (flatVelocity());
    rig.run ({ bend (0, 0.25f, 4), on (2000, 60, 1.0f, 4) }, 2048);
    CHECK_THAT (rig.player (rig.slotOfStart (0)).params.ratio, WithinRel (std::exp2 (0.5 / 12.0), 1.0e-7));   // channel bend, ±2

    rig.run ({ mpeLayout (2048, false, 15), bend (2050, 0.25f, 4), on (2060, 62, 1.0f, 4) }, 64);
    CHECK_THAT (rig.player (rig.slotOfStart (1)).params.ratio, WithinRel (std::exp2 ((2.0 + 12.0 + 0.5) / 12.0), 1.0e-7));

    SECTION ("and survives a new snapshot of an instrument without MPE")
    {
        rig.load (flatVelocity());
        rig.run ({ on ((std::int32_t) rig.engine.time() + 1, 64, 1.0f, 4) }, 64);
        CHECK_THAT (rig.player (rig.slotOfStart (2)).params.ratio, WithinRel (std::exp2 ((4.0 + 12.0 + 0.5) / 12.0), 1.0e-7));
    }
}

TEST_CASE ("Expression: an MPE layout change mid-note moves a held note's bend to its channel's new role", "[expression]")
{
    // Review M1b: the note kept its member bend (+24 st) after its channel stopped being a member.
    auto i = flatVelocity();
    i.voice.mpe = MpeMode::lower;
    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60, 1.0f, 1), bend (100, 0.5f, 1) }, 2048);
    const auto slot = rig.slotOfStart (0);
    CHECK_THAT (rig.player (slot).ratio, WithinRel (4.0, 1.0e-4));

    rig.run ({ mpeLayout (2048, false, 0), bend (2100, 0.0f, 1) }, 2048);
    CHECK_THAT (rig.player (slot).ratio, WithinRel (1.0, 1.0e-6));
}

TEST_CASE ("Expression: channel bend up to +/-96 semitones, up and down ranges apart", "[expression]")
{
    auto i = flatVelocity();
    i.voice.bendUp = 96;
    i.voice.bendDown = 12;

    Rig rig;
    rig.load (i);
    rig.run ({ bend (0, 1.0f), on (0, 60) }, 2048);
    CHECK_THAT (rig.player (rig.slotOfStart (0)).ratio, WithinRel (256.0, 1.0e-5));

    rig.run ({ bend (2048, -1.0f) }, 2048);
    CHECK_THAT (rig.player (rig.slotOfStart (0)).ratio, WithinRel (0.5, 1.0e-5));
}

TEST_CASE ("Expression: CC 7 and 11 scale every bus, CC 10 pans every voice", "[expression][outputs]")
{
    Rig rig;
    rig.load (flatVelocity());
    rig.run ({ on (0, 60), cc (0, 7, 64), cc (0, 11, 100) }, 2048);
    CHECK_THAT (rig.buffers[0][0][10], WithinRel (std::pow (64.0 / 127.0, 2.0) * std::pow (100.0 / 127.0, 2.0), 1.0e-6));

    rig.run ({ cc (2048, 7, 127), cc (2048, 11, 127), cc (2048, 10, 127) }, 2048);
    const auto p = 63.0f / 63.5f;
    CHECK_THAT (rig.buffers[0][0][10], WithinAbs (std::cos (std::numbers::pi_v<float> * 0.5f * p), 1.0e-6));
    CHECK (juce::exactlyEqual (rig.buffers[0][1][10], 1.0f));

    SECTION ("off, they are plain CCs")
    {
        auto i = flatVelocity();
        i.voice.volumeCcs = false;
        Rig plain;
        plain.load (i);
        plain.run ({ on (0, 60), cc (0, 7, 0), cc (0, 10, 0) }, 512);
        CHECK (juce::exactlyEqual (plain.buffers[0][0][10], 1.0f));
        CHECK (juce::exactlyEqual (plain.buffers[0][1][10], 1.0f));
    }
}

TEST_CASE ("Expression: the engine reports each note whose last voice ended", "[expression]")
{
    Rig rig;
    rig.load (simpleInstrument());
    rig.voices->releaseSamples = 480;
    rig.run ({ on (0, 60, 1.0f, 0, 9), on (0, 64, 1.0f, 0, 10), off (100, 60, 0.0f, 0, 9) }, 1024);

    REQUIRE (rig.ends.size() == 1);
    CHECK (rig.ends[0].end.noteId == 9);
    CHECK (rig.ends[0].end.key == 60);
    CHECK (rig.ends[0].time == 592);        // the release ends inside the tick from 576; ends are decided on the grid

    SECTION ("a note that started no voice ends at its note-off")
    {
        Instrument narrow;
        narrow.groups.push_back (makeGroup ({ makeZone (36, 96) }));
        Rig r;
        r.load (narrow);
        r.run ({ on (0, 20, 1.0f, 0, 4), off (33, 20, 0.0f, 0, 4) }, 64);
        REQUIRE (r.ends.size() == 1);
        CHECK (r.ends[0].time == 33);
        CHECK (r.ends[0].end.noteId == 4);
    }
}

//==============================================================================
TEST_CASE ("Outputs: zones play through their bus; a disabled bus falls back to Main", "[outputs]")
{
    auto i = flatVelocity();
    i.groups[0].output = 3;
    i.groups.push_back (makeGroup ({ makeZone (0, 127), makeZone (0, 127) }));
    i.groups[1].output = 2;
    i.groups[1].zones[1].output = 2;

    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60) }, 64);

    // Every sample of every bus is written: the first voice on a bus replaces, a second adds, the rest are zero.
    CHECK (juce::exactlyEqual (rig.buffers[3][0][10], 1.0f));
    CHECK (juce::exactlyEqual (rig.buffers[2][1][10], 2.0f));
    CHECK (juce::exactlyEqual (rig.buffers[0][0][10], 0.0f));
    CHECK (juce::exactlyEqual (rig.buffers[1][0][10], 0.0f));
    CHECK (juce::exactlyEqual (rig.buffers[8][1][63], 0.0f));
    CHECK (juce::exactlyEqual (rig.buffers[0][1][0], 0.0f));

    SECTION ("disabled")
    {
        rig.enabledBuses[3] = false;
        rig.run ({}, 64);
        CHECK (juce::exactlyEqual (rig.buffers[0][0][10], 1.0f));
        CHECK (juce::exactlyEqual (rig.buffers[2][0][10], 2.0f));
    }

    SECTION ("a group's zones inheriting its output sum on one bus")
    {
        rig.run ({ on (64, 62) }, 64);
        CHECK (juce::exactlyEqual (rig.buffers[3][0][10], 2.0f));
    }
}

TEST_CASE ("Outputs: Volume scales every bus after the voices, through its smoother", "[outputs]")
{
    Rig rig;
    rig.context.parameters.volumeGain = 0.5f;
    rig.load (flatVelocity());
    rig.run ({ on (0, 60) }, 64);
    CHECK (juce::exactlyEqual (rig.buffers[0][0][10], 0.5f));       // the first block takes the value as it is

    rig.context.parameters.volumeGain = 1.0f;
    rig.run ({}, 64);
    CHECK (rig.buffers[0][0][0] < 0.55f);
    rig.run ({}, 2048);
    CHECK (juce::exactlyEqual (rig.buffers[0][0][63], 1.0f));
}

TEST_CASE ("Telemetry: voices, the zones that sound, play positions and the cap", "[outputs]")
{
    auto i = simpleInstrument();
    i.voice.polyphony = 96;
    Rig rig;
    rig.load (i);
    rig.run ({ on (0, 60), on (0, 64), off (32, 64) }, 480);

    const auto& t = rig.engine.telemetry();
    CHECK (t.activeVoices.load() == 2);
    CHECK (t.polyphony.load() == 96);
    CHECK (t.voicesOn (i.groups[0].zones[0].handle) == 2);
    CHECK (t.voicesOn (noHandle) == 0);

    const auto packed = t.voices[(size_t) rig.slotOfStart (0)].zoneAndFrame.load();
    CHECK (VoiceTelemetry::zoneOf (packed) == i.groups[0].zones[0].handle);
    CHECK (VoiceTelemetry::frameOf (packed) == 480);
    CHECK (t.voices[(size_t) rig.slotOfStart (0)].level.load() > t.voices[(size_t) rig.slotOfStart (1)].level.load());
}

//==============================================================================
namespace
{
    std::vector<Event> decode (MidiDecoder& d, std::initializer_list<std::uint8_t> bytes, std::int32_t time = 0)
    {
        std::vector<std::uint8_t> b (bytes);
        std::array<Event, MidiDecoder::maxEventsPerMessage> out {};
        const auto n = d.decode (b.data(), (int) b.size(), time, out);
        return { out.begin(), out.begin() + n };
    }
} // namespace

TEST_CASE ("MIDI: channel messages become events", "[midi]")
{
    MidiDecoder d;

    auto e = decode (d, { 0x93, 60, 127 }, 17);
    REQUIRE (e.size() == 1);
    CHECK (e[0].type == EventType::noteOn);
    CHECK (e[0].channel == 3);
    CHECK (e[0].key == 60);
    CHECK (e[0].time == 17);
    CHECK (juce::exactlyEqual (e[0].value, 1.0f));

    e = decode (d, { 0x90, 60, 0 });
    CHECK (e[0].type == EventType::noteOff);

    e = decode (d, { 0x80, 61, 64 });
    CHECK (e[0].type == EventType::noteOff);
    CHECK (juce::exactlyEqual (e[0].value, 64.0f / 127.0f));

    e = decode (d, { 0xe0, 0x00, 0x40 });
    CHECK (juce::exactlyEqual (e[0].value, 0.0f));
    e = decode (d, { 0xe0, 0x00, 0x00 });
    CHECK (juce::exactlyEqual (e[0].value, -1.0f));
    e = decode (d, { 0xe0, 0x7f, 0x7f });
    CHECK (juce::exactlyEqual (e[0].value, 8191.0f / 8192.0f));

    e = decode (d, { 0xd2, 127 });
    CHECK ((e[0].type == EventType::channelPressure && e[0].channel == 2 && juce::exactlyEqual (e[0].value, 1.0f)));

    e = decode (d, { 0xa0, 50, 127 });
    CHECK ((e[0].type == EventType::polyPressure && e[0].key == 50));

    e = decode (d, { 0xb5, 7, 100 });
    CHECK ((e[0].type == EventType::controlChange && e[0].number == 7 && juce::exactlyEqual (e[0].value, 100.0f)));

    CHECK (decode (d, { 0xc0, 5 }).empty());
    CHECK (decode (d, { 0xf8 }).empty());
    CHECK (decode (d, { 0x90, 60 }).empty());
}

TEST_CASE ("MIDI: RPN 6 on a zone's master channel is an MPE configuration message", "[midi]")
{
    MidiDecoder d;

    CHECK (decode (d, { 0xb0, 101, 0 }).size() == 1);
    CHECK (decode (d, { 0xb0, 100, 6 }).size() == 1);
    auto e = decode (d, { 0xb0, 6, 7 });
    REQUIRE (e.size() == 2);
    CHECK (e[0].type == EventType::controlChange);
    CHECK ((e[1].type == EventType::mpeLayout && e[1].number == 0 && juce::exactlyEqual (e[1].value, 7.0f)));

    decode (d, { 0xbf, 101, 0 });
    decode (d, { 0xbf, 100, 6 });
    e = decode (d, { 0xbf, 6, 4 });
    REQUIRE (e.size() == 2);
    CHECK (e[1].number == 1);

    SECTION ("not on a member channel, not after an NRPN, not for another RPN")
    {
        decode (d, { 0xb3, 101, 0 });
        decode (d, { 0xb3, 100, 6 });
        CHECK (decode (d, { 0xb3, 6, 4 }).size() == 1);

        decode (d, { 0xb0, 101, 0 });
        decode (d, { 0xb0, 100, 6 });
        decode (d, { 0xb0, 99, 1 });
        CHECK (decode (d, { 0xb0, 6, 4 }).size() == 1);

        decode (d, { 0xb0, 101, 0 });
        decode (d, { 0xb0, 100, 0 });
        CHECK (decode (d, { 0xb0, 6, 4 }).size() == 1);
    }
}
