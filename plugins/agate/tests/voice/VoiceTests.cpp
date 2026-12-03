// The voice as the engine drives it (../../src/dsp/engine/NOTES.md, The voice, Gains and pan,
// Click-free events): neutral stages pass the player's samples through to the bit under FTZ and
// DAZ (Gate 1), replace and add, the gain smoothers, the start ramp and the kill fade with their
// clicks, a render that does not depend on how the engine splits it (Gate 7), the filter type
// crossfade at a snapshot swap, and the legato hand-over.

#include "VoiceHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <bit>
#include <cstdio>

using namespace agate::voice;
using namespace agate::voice::testing;
using agate::engine::ModSource;
using agate::engine::ModTarget;

namespace
{
    bool sameBits (float a, float b) { return std::bit_cast<std::uint32_t> (a) == std::bit_cast<std::uint32_t> (b); }

    /** Every kind of float a decoded file can hold: denormals, both zeros, full scale, noise. */
    Samples awkward (int n, std::uint32_t seed)
    {
        myzel::dsp::Rng rng (seed);
        Samples x ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            switch (i % 7)
            {
                case 0:  x[(size_t) i] = 1.0e-40f * (float) (1 + i % 5); break;
                case 1:  x[(size_t) i] = -0.0f; break;
                case 2:  x[(size_t) i] = -3.0e-42f; break;
                case 3:  x[(size_t) i] = i % 2 == 0 ? 1.0f : -1.0f; break;
                default: x[(size_t) i] = rng.bipolar(); break;
            }
        }
        return x;
    }

    /** The default instrument's three slots (NOTES.md, Mod matrix): amount 0, silent. */
    void addDefaultSlots (VoiceRig& rig)
    {
        rig.addSlot (ModSource::env2, ModTarget::filter1Cutoff, 0.0f);
        rig.addSlot (ModSource::lfo1, ModTarget::pitch, 0.0f).via.source = ModSource::modWheel;
        rig.addSlot (ModSource::velocity, ModTarget::filter1Cutoff, 0.0f);
        rig.recompile();
    }

    constexpr double rmsOfSine = 0.5 / 1.4142135623730951;
} // namespace

TEST_CASE ("Voice: neutral stages pass every sample through to the bit under FTZ and DAZ", "[voice][identity]")
{
    const juce::ScopedNoDenormals noDenormals;
    const auto channels = GENERATE (1, 2);
    const auto segment = GENERATE (1, 7, 16);
    const auto replace = GENERATE (true, false);

    VoiceRig rig (48000.0);
    addDefaultSlots (rig);
    rig.start (channels);

    const auto n = 48000;
    const auto inL = awkward (n, 1), inR = awkward (n, 2);
    const float* in[2] = { inL.data(), channels == 2 ? inR.data() : inL.data() };
    const auto bus = awkward (n, 3);
    auto left = bus, right = bus;
    rig.run (in, left.data(), right.data(), n, replace, segment);

    for (int i = 0; i < n; ++i)
    {
        const auto l = inL[(size_t) i], r = channels == 2 ? inR[(size_t) i] : inL[(size_t) i];
        const auto expectL = replace ? l : bus[(size_t) i] + l;
        const auto expectR = replace ? r : bus[(size_t) i] + r;
        INFO ("sample " << i);
        REQUIRE (sameBits (left[(size_t) i], expectL));
        REQUIRE (sameBits (right[(size_t) i], expectR));
    }
}

TEST_CASE ("Voice: an ended voice writes silence when it replaces and nothing when it adds", "[voice]")
{
    VoiceRig rig;
    rig.start();
    rig.voice.fadeOut (16);
    const auto x = constant (0.5f, 64);
    Samples l, r;
    rig.runMono (x, l, r);
    REQUIRE (rig.voice.ended());

    Samples bus (32, 0.25f), busR (32, 0.25f);
    const float* in[2] = { x.data(), x.data() };
    rig.voice.render (in, bus.data(), busR.data(), 32, false);
    REQUIRE (std::all_of (bus.begin(), bus.end(), [] (float v) { return juce::exactlyEqual (v, 0.25f); }));
    rig.voice.render (in, bus.data(), busR.data(), 32, true);
    REQUIRE (std::all_of (bus.begin(), bus.end(), [] (float v) { return sameBits (v, 0.0f); }));
}

TEST_CASE ("Voice: the static gains glide through two one-poles of 1 ms, then hold exactly", "[voice]")
{
    constexpr double fs = 48000.0;
    VoiceRig rig (fs);
    rig.start();

    const auto x = constant (1.0f, 4800);
    Samples l, r;
    rig.runFrom (x, l, r, 0, 32);
    rig.gainLeft = 0.25f;
    rig.gainRight = 0.0f;
    rig.runFrom (x, l, r, 32, 4800 - 32);

    const auto a = 1.0 - std::exp (-1.0 / (0.001 * fs));
    double first = 1.0, second = 1.0, worst = 0.0;
    for (int i = 32; i < 4800; ++i)
    {
        first += (0.25 - first) * a;
        second += (first - second) * a;
        worst = std::max (worst, std::abs ((double) l[(size_t) i] - second));
    }
    REQUIRE (worst < 1.0e-6);
    REQUIRE (juce::exactlyEqual (l[4799], 0.25f));
    REQUIRE (sameBits (r[4799], 0.0f));
}

TEST_CASE ("Voice: the start ramp is a raised cosine over its length", "[voice][clicks]")
{
    VoiceRig rig;
    rig.start (1, 96);
    const auto x = constant (1.0f, 256);
    Samples l, r;
    rig.runMono (x, l, r);

    for (int i = 0; i < 96; ++i)
        REQUIRE (std::abs ((double) l[(size_t) i] - (0.5 - 0.5 * std::cos (std::numbers::pi * (i + 1) / 96.0))) < 1.0e-7);
    for (int i = 96; i < 256; ++i)
        REQUIRE (juce::exactlyEqual (l[(size_t) i], 1.0f));
}

TEST_CASE ("Voice: a second fade only shortens the first, from the gain it reached", "[voice]")
{
    VoiceRig rig;
    rig.start();
    const auto x = constant (1.0f, 1024);
    Samples l, r;
    rig.runFrom (x, l, r, 0, 16);
    rig.voice.fadeOut (288);
    rig.runFrom (x, l, r, 16, 96);
    const auto reached = l[111];
    rig.voice.fadeOut (1000);       // longer: ignored
    rig.voice.fadeOut (48);         // shorter: from the reached gain to 0 over 48 samples
    rig.runFrom (x, l, r, 112, 1024 - 112);

    for (int i = 0; i < 48; ++i)
    {
        const auto expect = (double) reached * (1.0 - (0.5 - 0.5 * std::cos (std::numbers::pi * (i + 1) / 48.0)));
        REQUIRE (std::abs ((double) l[(size_t) (112 + i)] - expect) < 1.0e-6);
    }
    REQUIRE (rig.voice.ended());
    REQUIRE (std::all_of (l.begin() + 160, l.end(), [] (float v) { return sameBits (v, 0.0f); }));
}

TEST_CASE ("Voice: start, release, kill and gain steps pass the click gate at unit level", "[voice][clicks]")
{
    // NOTES.md, Click-free events: a 220 Hz sine at 0.5, the third-difference crest ≤ −60 dB, at
    // 44.1, 48 and 96 kHz, segments of 1 and 16 samples. Note-on cases start at the sine's peak.
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    const auto segment = GENERATE (1, 16);
    const auto n = (int) (0.3 * rate);
    const auto window = [rate] (double ms) { return (int) (ms * 0.001 * rate); };

    auto render = [&] (auto setUp, auto during, int eventAt, double phase)
    {
        VoiceRig rig (rate);
        setUp (rig);
        const auto x = sine (220.0, 0.5, rate, n, phase);
        Samples l, r;
        l.resize ((size_t) n);
        r.resize ((size_t) n);
        const float* in[2] = { x.data(), x.data() };
        rig.run (in, l.data(), r.data(), eventAt, true, segment);
        during (rig);
        const float* rest[2] = { x.data() + eventAt, x.data() + eventAt };
        rig.run (rest, l.data() + eventAt, r.data() + eventAt, n - eventAt, true, segment);
        return l;
    };

    const auto at = window (100.0) / 16 * 16;
    const auto nothing = [] (VoiceRig&) {};

    // Start at the peak with the 2 ms ramp.
    const auto ramp = (int) std::lround (0.002 * rate);
    const auto started = render ([&] (VoiceRig& v) { v.start (1, ramp); }, nothing, 0, std::numbers::pi / 2.0);
    const auto startCrest = clickCrestDb (started, 0, ramp + window (50.0), rmsOfSine);

    // Release with ENV 1's release at 0, floored at 2 ms, through its smoother.
    const auto released = render ([] (VoiceRig& v) { v.control.envelopes[0].release = 0.0f; v.start(); },
                                  [] (VoiceRig& v) { v.voice.release(); }, at, 0.0);
    const auto releaseCrest = clickCrestDb (released, at - window (5.0), at + window (52.0), rmsOfSine);

    // A 6 ms kill fade.
    const auto killed = render ([] (VoiceRig& v) { v.start(); },
                                [&] (VoiceRig& v) { v.voice.fadeOut ((int) std::lround (0.006 * rate)); }, at, 0.0);
    const auto killCrest = clickCrestDb (killed, at - window (5.0), at + window (56.0), rmsOfSine);

    // A full-scale gain step at a tick, through the two-pole smoother.
    const auto stepped = render ([] (VoiceRig& v) { v.start(); }, [] (VoiceRig& v) { v.gainLeft = 0.0f; }, at, 0.0);
    const auto stepCrest = clickCrestDb (stepped, at - window (5.0), at + window (50.0), rmsOfSine);

    INFO (rate << " Hz, segment " << segment << ": start " << startCrest << ", release " << releaseCrest << ", kill "
               << killCrest << ", gain step " << stepCrest << " dB");
    CHECK (startCrest <= -60.0);
    CHECK (releaseCrest <= -60.0);
    CHECK (killCrest <= -60.0);
    CHECK (stepCrest <= -60.0);
}

TEST_CASE ("Voice: a busy voice renders the same bits however the engine splits its ticks", "[voice][timing]")
{
    // Gate 7 rests on this: every control change lands on the absolute tick grid, and nothing in the
    // per-sample path depends on where a segment ends.
    const juce::ScopedNoDenormals noDenormals;

    auto render = [] (int segment)
    {
        VoiceRig rig (48000.0);
        auto& v = rig.instrument.voice;
        v.filters[0] = { agate::engine::FilterMode::lowpass, true, 0.0f, 60 };
        v.filters[1] = { agate::engine::FilterMode::ladder, false, 0.0f, 60 };
        v.blend = 0.7f;
        v.lfo[0].rateHz = 3.7f;
        v.lfo[1].shape = agate::engine::LfoShape::smoothRandom;
        v.lfo[1].rateHz = 11.0f;
        v.lfo[2].shape = agate::engine::LfoShape::sampleHold;
        v.lfo[2].rateHz = 23.0f;
        v.env[1].attackCurve = -0.6f;
        rig.control.drive = 0.2f;
        rig.control.resonance = { 0.4f, 0.7f };
        rig.control.cutoffSt = { 90.0f, 100.0f };
        rig.control.envelopes[0] = { 0.0f, 0.03f, 0.0f, 0.2f, 0.6f, 0.05f };
        rig.control.envelopes[1] = { 0.01f, 0.1f, 0.02f, 0.3f, 0.2f, 0.1f };
        rig.addSlot (ModSource::lfo1, ModTarget::filter1Cutoff, 24.0f);
        rig.addSlot (ModSource::env2, ModTarget::filter2Cutoff, 30.0f);
        rig.addSlot (ModSource::lfo2, ModTarget::drive, 0.3f);
        rig.addSlot (ModSource::lfo3, ModTarget::blend, 0.2f);
        rig.addSlot (ModSource::modWheel, ModTarget::lfo1Rate, 1.0f);
        rig.recompile();
        rig.sources.modWheel = 0.4f;
        rig.start (2, 96, 99);

        const auto inL = awkward (24000, 5), inR = awkward (24000, 6);
        const float* in[2] = { inL.data(), inR.data() };
        Samples l (24000), r (24000);
        rig.run (in, l.data(), r.data(), 12000, true, segment);
        rig.gainLeft = 0.5f;
        rig.voice.release();
        const float* rest[2] = { inL.data() + 12000, inR.data() + 12000 };
        rig.run (rest, l.data() + 12000, r.data() + 12000, 12000, true, segment);
        l.insert (l.end(), r.begin(), r.end());
        return l;
    };

    const auto reference = render (16);
    for (auto segment : { 1, 3, 7, 13 })
    {
        const auto other = render (segment);
        const auto first = std::mismatch (reference.begin(), reference.end(), other.begin(), sameBits).first - reference.begin();
        INFO ("segment " << segment << ": first difference at " << first);
        REQUIRE (std::equal (reference.begin(), reference.end(), other.begin(), sameBits));
    }
}

TEST_CASE ("Voice: a filter type change at a swap crossfades into the new filter over 5 ms", "[voice][filter]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    VoiceRig rig (rate);
    rig.instrument.voice.filters[0].mode = agate::engine::FilterMode::lowpass;
    rig.control.cutoffSt[0] = (float) hzToSemitones (1000.0);
    rig.start();

    const auto n = (int) (0.2 * rate);
    const auto x = sine (220.0, 0.5, rate, n);
    Samples l, r;
    const auto swap = (int) (0.1 * rate) / 16 * 16;
    rig.runFrom (x, l, r, 0, swap);

    auto next = rig.instrument.voice;
    next.filters[0].mode = agate::engine::FilterMode::highpass;
    rig.voice.remap (next, 0);
    rig.runFrom (x, l, r, swap, n - swap);

    // After the fade the voice is the new filter alone, started from zero state at the swap.
    FilterSlot fresh;
    fresh.setKind (FilterKind::highpass12);
    std::vector<double> y (x.begin() + swap, x.end());
    for (size_t i = 0; i < y.size(); i += 16)
    {
        fresh.setControl (semitonesToHz ((double) rig.control.cutoffSt[0]), 0.0, rate);
        fresh.process (y.data() + i, nullptr, (int) std::min<size_t> (16, y.size() - i));
    }

    const auto fade = (int) std::lround (0.005 * rate);
    for (int i = fade; i < n - swap; ++i)
        REQUIRE (std::abs ((double) l[(size_t) (swap + i)] - y[(size_t) i]) < 1.0e-6);

    const auto crest = clickCrestDb (l, swap - (int) (0.005 * rate), swap + fade + (int) (0.05 * rate), rmsOfSine);
    std::printf ("Filter type change LP 12 → HP 12 at 1 kHz, 220 Hz sine, %.1f kHz: crest %.1f dB (reported)\n", rate / 1000.0, crest);
}

TEST_CASE ("Voice: a legato hand-over goes on with the old voice's envelopes and LFOs", "[voice]")
{
    VoiceRig rig;
    rig.instrument.voice.lfo[0].rateHz = 4.0f;
    rig.addSlot (ModSource::lfo1, ModTarget::pitch, 1.0f);
    rig.recompile();
    rig.control.envelopes[0] = { 0.0f, 0.1f, 0.0f, 0.3f, 0.5f, 0.2f };
    rig.start();

    Samples l, r;
    const auto x = constant (1.0f, 2400);
    rig.runFrom (x, l, r, 0, 2400);
    rig.flushTick();
    const auto level = rig.voice.envelope (0).get();
    const auto lfo = rig.sums[ModTarget::pitch];
    REQUIRE (level > 0.4);

    SamplerVoice next;
    next.prepare (rig.rate, 512);
    VoiceStart s;
    s.settings = &rig.instrument.voice;
    s.control = rig.control;
    s.startRampSamples = 96;
    s.handOver = &rig.voice;
    next.start (s);
    agate::engine::TargetSums sums;
    next.tick (rig.control, { &rig.sources, &rig.note }, *rig.matrix, sums);

    REQUIRE (juce::exactlyEqual (next.envelope (0).get(), level));
    REQUIRE (next.envelope (0).currentStage() == agate::voice::Envelope::Stage::attack);
    REQUIRE (juce::exactlyEqual (sums[ModTarget::pitch], lfo));
}
