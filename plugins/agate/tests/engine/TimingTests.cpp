#include "Script.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstring>

using namespace agate::testing;

namespace
{
    struct Render
    {
        std::vector<VoiceEvent> events;
        std::array<std::array<std::vector<float>, 2>, numOutputBuses> buses;
        std::vector<Rig::TimedEnd> ends;
        std::uint32_t steals = 0;
    };

    Render render (const Script& s, const std::vector<int>& blockSizes, VoiceMode mode = VoiceMode::poly, float glide = 0.0f)
    {
        Rig rig;
        rig.record = true;
        rig.context.parameters.voiceMode = mode;
        rig.context.parameters.glide = glide;
        rig.context.transport.hasTempo = true;
        rig.context.transport.tempoBpm = 120.0;
        rig.load (s.instrument, s.samples);
        rig.runSizes (s.events, s.frames, blockSizes);
        return { rig.log.events, rig.recorded, rig.ends, rig.engine.telemetry().steals.load() };
    }

    bool sameBits (const std::vector<float>& a, const std::vector<float>& b)
    {
        return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
    }

    std::vector<int> randomSizes (std::uint32_t seed)
    {
        std::mt19937 rng (seed);
        std::vector<int> sizes;
        for (int n = 0; n < 1000; ++n)
            sizes.push_back (std::uniform_int_distribution<int> (1, 512) (rng));
        return sizes;
    }

    void requireSame (const Render& a, const Render& b)
    {
        REQUIRE (a.events.size() == b.events.size());
        for (size_t n = 0; n < a.events.size(); ++n)
        {
            INFO ("voice event " << n << " at " << a.events[n].time);
            REQUIRE (sameEvent (a.events[n], b.events[n]));
        }

        REQUIRE (a.ends.size() == b.ends.size());
        for (size_t n = 0; n < a.ends.size(); ++n)
            REQUIRE ((a.ends[n].time == b.ends[n].time && a.ends[n].end.noteId == b.ends[n].end.noteId));

        for (size_t bus = 0; bus < (size_t) numOutputBuses; ++bus)
            for (size_t c = 0; c < 2; ++c)
            {
                const auto& x = a.buses[bus][c];
                const auto& y = b.buses[bus][c];
                size_t first = 0;
                while (first < std::min (x.size(), y.size()) && std::memcmp (&x[first], &y[first], sizeof (float)) == 0)
                    ++first;
                INFO ("bus " << bus << " channel " << c << ", first difference at " << first << ": "
                             << (first < x.size() ? x[first] : 0.0f) << " vs " << (first < y.size() ? y[first] : 0.0f));
                CHECK (sameBits (x, y));
            }
    }
} // namespace

TEST_CASE ("Timing: ticks sit on the absolute 16-sample grid, whatever the block size", "[timing]")
{
    const auto blockSize = GENERATE (1, 7, 13, 64, 512);
    Rig rig;
    rig.load (simpleInstrument());
    rig.run ({ on (37, 60), on (48, 62), on (1000, 64) }, 1100, blockSize);

    const auto starts = rig.log.of (VoiceEvent::Kind::start);
    REQUIRE (starts.size() == 3);
    CHECK (rig.player (starts[0].slot).firstTickAt == 11);     // off the grid at 37: its first tick is at 48
    CHECK (rig.player (starts[1].slot).firstTickAt == 16);     // on the grid: the tick at 48 ran before the note
    CHECK (rig.player (starts[2].slot).firstTickAt == 8);
    CHECK (rig.voices->instrumentModulation->lastTick == 1088);
    CHECK (rig.voices->instrumentModulation->ticks == 69);
}

TEST_CASE ("Timing: events at every offset of a tick land at their sample", "[timing]")
{
    const auto blockSize = GENERATE (1, 7, 512);
    std::vector<Event> events;
    for (int k = 0; k < 16; ++k)
        events.push_back (on (160 + 17 * k, 30 + k));

    Rig rig;
    rig.load (simpleInstrument());
    rig.run (events, 600, blockSize);

    const auto starts = rig.log.of (VoiceEvent::Kind::start);
    REQUIRE (starts.size() == 16);
    for (int k = 0; k < 16; ++k)
    {
        CHECK (starts[(size_t) k].time == 160 + 17 * k);
        CHECK (rig.player (starts[(size_t) k].slot).rendered == 600 - (160 + 17 * k));
    }
}

TEST_CASE ("Timing: the same decisions and the same output at block sizes 1, 7, 64, 512 and random sizes", "[timing]")
{
    const auto script = makeScript (20261203u);
    const auto reference = render (script, { 64 });

    // The script exercises what it is meant to.
    CHECK (reference.events.size() > 1500);
    CHECK (reference.steals > 0);
    CHECK (std::count_if (reference.events.begin(), reference.events.end(), [] (const VoiceEvent& e) { return e.reason == VoiceEvent::Reason::choke; }) > 0);
    CHECK (std::count_if (reference.events.begin(), reference.events.end(), [] (const VoiceEvent& e) { return e.reason == VoiceEvent::Reason::noteChoke; }) > 0);
    CHECK (std::count_if (reference.events.begin(), reference.events.end(), [] (const VoiceEvent& e) { return e.reason == VoiceEvent::Reason::sampleEnd; }) > 0);

    SECTION ("1") { requireSame (reference, render (script, { 1 })); }
    SECTION ("7") { requireSame (reference, render (script, { 7 })); }
    SECTION ("512") { requireSame (reference, render (script, { 512 })); }
    SECTION ("random") { requireSame (reference, render (script, randomSizes (5u))); }
}

TEST_CASE ("Timing: Mono with glide, Legato and MPE are block-size independent too", "[timing]")
{
    SECTION ("mono")
    {
        const auto script = makeScript (77u, 48000);
        requireSame (render (script, { 512 }, VoiceMode::mono, 0.05f), render (script, randomSizes (6u), VoiceMode::mono, 0.05f));
    }

    SECTION ("legato")
    {
        const auto script = makeScript (78u, 48000);
        const auto reference = render (script, { 512 }, VoiceMode::legato, 0.05f);
        CHECK (std::count_if (reference.events.begin(), reference.events.end(), [] (const VoiceEvent& e) { return e.kind == VoiceEvent::Kind::legato; }) > 0);
        requireSame (reference, render (script, { 7 }, VoiceMode::legato, 0.05f));
    }

    SECTION ("MPE")
    {
        const auto script = makeScript (79u, 48000, ScriptFlavour::mpe);
        requireSame (render (script, { 64 }), render (script, randomSizes (7u)));
    }
}
