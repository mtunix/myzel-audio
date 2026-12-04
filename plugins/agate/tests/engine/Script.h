#pragma once

#include "EngineRig.h"

#include <algorithm>
#include <random>

// A seeded event script and an instrument that uses every rule the engine has: the determinism and
// real-time tests run it (NOTES.md, Gate 7's event script, at the engine's level: the doubles stand
// in for the player and the voice DSP).

namespace agate::testing
{

struct Script
{
    Instrument instrument;
    std::vector<ResolvedSample> samples;
    std::vector<Event> events;
    std::int64_t frames = 0;
};

enum class ScriptFlavour
{
    poly,
    mpe
};

inline Script makeScript (std::uint32_t seed, std::int64_t frames = 96000, ScriptFlavour flavour = ScriptFlavour::poly)
{
    Script s;
    s.frames = frames;
    s.samples = { makeSample ("s1", 24000, 48000.0, 1), makeSample ("s2", 30000, 44100.0, 2) };

    auto& i = s.instrument;
    i.voice.polyphony = 24;
    i.voice.keySwitch = KeySwitchRange { 22, 23, 22, {} };
    i.voice.mpe = flavour == ScriptFlavour::mpe ? MpeMode::lower : MpeMode::off;
    i.voice.articulationCc = 32;

    auto layers = [] (int lo, int hi, const juce::String& sample)
    {
        auto soft = makeZone (lo, hi, 1, 80, 60, sample);
        auto loud = makeZone (lo, hi, 61, 127, 60, sample);
        soft.velFadeOut = 20;
        loud.velFadeIn = 20;
        soft.keyFadeOut = 4;
        return std::vector<Zone> { soft, loud };
    };

    for (int p = 1; p <= 2; ++p)
    {
        i.groups.push_back (makeGroup (layers (24, 108, "s1")));
        i.groups.back().rules.roundRobin = RoundRobinRule { "cycle", p, 2, RoundRobinMode::cycle };
    }

    for (int p = 1; p <= 3; ++p)
    {
        i.groups.push_back (makeGroup ({ makeZone (24, 60, 1, 127, 48, "s2") }));
        i.groups.back().rules.roundRobin = RoundRobinRule { "random", p, 3, RoundRobinMode::random };
        i.groups.back().output = 1;
    }

    i.groups.push_back (makeGroup ({ makeZone (24, 108) }));
    i.groups.back().rules.trigger = Trigger::release;
    i.groups.back().rules.releaseDecay = 6.0f;

    i.groups.push_back (makeGroup ({ makeZone (46, 46) }));
    i.groups.back().choke.chokedBy = 1u;
    i.groups.push_back (makeGroup ({ makeZone (42, 42) }));
    i.groups.back().choke.chokeClass = 1;
    i.groups.back().choke.fade = 0.02f;

    auto xfade = layers (61, 108, "s2");
    xfade[0].velHi = xfade[1].velHi = 127;
    xfade[0].velLo = xfade[1].velLo = 1;
    xfade[0].velFadeOut = xfade[1].velFadeIn = 127;
    i.groups.push_back (makeGroup (xfade));
    i.groups.back().crossfadeSource = CrossfadeSource::cc;
    i.groups.back().crossfadeNumber = 1;
    i.groups.back().notePolyphony = 2;
    i.groups.back().output = 2;

    i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
    i.groups.back().rules.keySwitch = KeySwitchRule { 22, 22, KeySwitchMode::last };
    i.groups.back().rules.trigger = Trigger::first;
    i.groups.push_back (makeGroup ({ makeZone (36, 96) }));
    i.groups.back().rules.keySwitch = KeySwitchRule { 23, 23, KeySwitchMode::last };
    i.groups.back().rules.trigger = Trigger::legato;
    i.groups.back().voiceLimit = 3;

    i.groups.push_back (makeGroup());
    for (int r = 0; r < 4; ++r)
    {
        auto z = makeZone (60, 84);
        z.randomLo = 0.25f * (float) r;
        z.randomHi = 0.25f * (float) (r + 1);
        z.reverse = r == 2;
        z.start = 1000 * r;
        i.groups.back().zones.push_back (z);
    }
    i.groups.back().rules.bend = FloatRange { -0.5f, 1.0f };
    i.groups.back().rules.cc.push_back ({ 74, 0, 100 });

    std::mt19937 rng (seed);
    auto uniform = [&] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
    auto at = [&] { return uniform (0, (int) frames - 1); };
    auto& e = s.events;

    for (int n = 0; n < 400; ++n)
    {
        const auto t = at();
        const auto key = n % 17 == 0 ? (n % 2 == 0 ? 42 : 46) : uniform (24, 108);
        const auto channel = flavour == ScriptFlavour::mpe ? 1 + n % 15 : uniform (0, 1);
        const auto velocity = (float) uniform (1, 127) / 127.0f;

        if (flavour == ScriptFlavour::mpe)
        {
            e.push_back (bend (t, (float) uniform (-8192, 8191) / 8192.0f, channel));
            e.push_back (pressure (t, (float) uniform (0, 127) / 127.0f, channel));
        }

        e.push_back (on (t, key, velocity, channel, n));
        if (n % 5 == 0)
            e.push_back (expression (t, Expression::volume, (float) uniform (1, 400) / 100.0f, key, channel, n));
        if (n % 7 == 0)
            e.push_back (expression (std::min<int> ((int) frames - 1, t + uniform (0, 3000)), Expression::tuning, (float) uniform (-200, 200) / 100.0f, -1, -1, n));
        if (n % 31 == 0)
            e.push_back (choke (std::min<int> ((int) frames - 1, t + uniform (0, 2000)), -1, -1, n));

        e.push_back (off (std::min<int> ((int) frames - 1, t + uniform (16, 20000)), key, (float) uniform (0, 127) / 127.0f, channel, n));
    }

    for (int t = 0; t < frames; t += 300)
        e.push_back (cc (t, 1, (t / 300 * 13) % 128));
    for (int t = 0; t < frames; t += 2000)
    {
        e.push_back (cc (t + 7, 7, uniform (40, 127)));
        e.push_back (cc (t + 11, 11, uniform (40, 127)));
        e.push_back (cc (t + 13, 74, uniform (0, 127)));
        e.push_back (cc (t + 17, 32, uniform (0, 3)));
        e.push_back (cc (t + 19, 10, uniform (0, 127)));
    }
    for (int t = 0; t < frames; t += 500)
        e.push_back (bend (t, (float) uniform (-8192, 8191) / 8192.0f, 0));
    for (int t = 250; t < frames; t += 900)
    {
        e.push_back (pressure (t, (float) uniform (0, 127) / 127.0f, 0));
        e.push_back (polyPressure (t + 3, uniform (24, 108), (float) uniform (0, 127) / 127.0f, 0));
    }
    for (int t = 0; t < frames; t += 7000)
    {
        e.push_back (cc (t + 1, 64, 127));
        e.push_back (cc (t + 4500, 64, 0));
    }
    for (int t = 3000; t < frames; t += 16000)
    {
        e.push_back (cc (t, 66, 127));
        e.push_back (cc (t + 5000, 66, 0));
    }
    for (int t = 100; t < frames; t += 9600)
    {
        const auto key = (t / 9600) % 2 == 0 ? 23 : 22;
        e.push_back (on (t, key, 1.0f));
        e.push_back (off (t + 50, key));
    }

    std::stable_sort (e.begin(), e.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
    return s;
}

} // namespace agate::testing
