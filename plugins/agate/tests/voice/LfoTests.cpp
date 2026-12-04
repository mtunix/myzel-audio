// The LFOs (../../src/dsp/engine/NOTES.md, LFOs): each shape at its phase points, free and synced
// rates, the rate and depth targets, the poly phase at the note-on and the random phase from the
// voice's draw, delay and fade, and the mono LFOs: free running from the reset, or locked to the
// song position through the engine's anchor.

#include "VoiceHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace agate::voice;
using namespace agate::voice::testing;
using agate::engine::LfoShape;
using agate::engine::ModSource;
using agate::engine::ModTarget;

namespace
{
    constexpr double fs = 48000.0;

    /** A voice whose LFO 1 drives Pitch by 1 st, so sums[pitch] is LFO 1's value at each tick. */
    VoiceRig lfoRig()
    {
        VoiceRig rig (fs);
        rig.addSlot (ModSource::lfo1, ModTarget::pitch, 1.0f);
        rig.recompile();
        return rig;
    }

    /** LFO 1 at the note-on tick and the ticks after it. */
    std::vector<double> lfoTicks (VoiceRig& rig, int ticks, std::uint32_t seed = 1)
    {
        rig.start (1, 0, seed);
        std::vector<double> v { (double) rig.sums[ModTarget::pitch] };
        for (int i = 1; i < ticks; ++i)
        {
            rig.nextTick();
            v.push_back ((double) rig.sums[ModTarget::pitch]);
        }
        return v;
    }

    double sinAt (double hz, double phase, int tick) { return std::sin (2.0 * std::numbers::pi * (phase + hz * 16.0 * tick / fs)); }
} // namespace

TEST_CASE ("LFO: the shapes at their phase points", "[lfo]")
{
    auto at = [] (LfoShape s, double phase) { return lfoShape (s, phase, 0.0, 0.0); };
    auto near = [] (double a, double b) { return std::abs (a - b) < 1.0e-12; };

    REQUIRE (near (at (LfoShape::sine, 0.0), 0.0));
    REQUIRE (near (at (LfoShape::sine, 0.25), 1.0));
    REQUIRE (near (at (LfoShape::sine, 0.75), -1.0));

    // Every shape but the random ones and the square starts at 0 rising.
    REQUIRE (near (at (LfoShape::triangle, 0.0), 0.0));
    REQUIRE (near (at (LfoShape::triangle, 0.125), 0.5));
    REQUIRE (near (at (LfoShape::triangle, 0.25), 1.0));
    REQUIRE (near (at (LfoShape::triangle, 0.5), 0.0));
    REQUIRE (near (at (LfoShape::triangle, 0.75), -1.0));

    REQUIRE (near (at (LfoShape::sawUp, 0.0), 0.0));
    REQUIRE (near (at (LfoShape::sawUp, 0.25), 0.5));
    REQUIRE (at (LfoShape::sawUp, 0.4999) > 0.999);
    REQUIRE (near (at (LfoShape::sawUp, 0.5), -1.0));
    REQUIRE (near (at (LfoShape::sawUp, 0.75), -0.5));

    for (auto p : { 0.0, 0.1, 0.3, 0.6, 0.9 })
        REQUIRE (near (at (LfoShape::sawDown, p), -at (LfoShape::sawUp, p)));

    REQUIRE (near (at (LfoShape::square, 0.0), 1.0));
    REQUIRE (near (at (LfoShape::square, 0.4999), 1.0));
    REQUIRE (near (at (LfoShape::square, 0.5), -1.0));

    REQUIRE (near (lfoShape (LfoShape::sampleHold, 0.3, 0.7, -0.2), 0.7));
    REQUIRE (near (lfoShape (LfoShape::smoothRandom, 0.0, 0.7, -0.2), -0.2));
    REQUIRE (near (lfoShape (LfoShape::smoothRandom, 0.5, 0.7, -0.2), 0.25));
}

TEST_CASE ("LFO: a free LFO follows its rate from the note-on", "[lfo]")
{
    auto rig = lfoRig();
    rig.instrument.voice.lfo[0].rateHz = 5.0f;
    const auto v = lfoTicks (rig, 3000);

    auto worst = 0.0;
    for (int k = 0; k < (int) v.size(); ++k)
        worst = std::max (worst, std::abs (v[(size_t) k] - sinAt (5.0, 0.0, k)));
    REQUIRE (worst < 1.0e-6);
}

TEST_CASE ("LFO: synced rates at the host tempo: straight, dotted, triplet", "[lfo]")
{
    struct Case
    {
        agate::engine::SyncDivision division;
        agate::engine::SyncFeel feel;
        double bpm, hz;
    };

    using agate::engine::SyncDivision;
    using agate::engine::SyncFeel;
    const auto c = GENERATE (Case { SyncDivision::quarter, SyncFeel::straight, 120.0, 2.0 },
                             Case { SyncDivision::quarter, SyncFeel::dotted, 120.0, 4.0 / 3.0 },
                             Case { SyncDivision::eighth, SyncFeel::triplet, 120.0, 6.0 },
                             Case { SyncDivision::bar1, SyncFeel::straight, 90.0, 0.375 },
                             Case { SyncDivision::sixtyFourth, SyncFeel::straight, 140.0, 37.333333333333333 });

    auto rig = lfoRig();
    rig.instrument.voice.lfo[0].sync = true;
    rig.instrument.voice.lfo[0].syncRate = { c.division, c.feel };
    rig.control.tempoBpm = c.bpm;
    const auto v = lfoTicks (rig, 1500);

    auto worst = 0.0;
    for (int k = 0; k < (int) v.size(); ++k)
        worst = std::max (worst, std::abs (v[(size_t) k] - sinAt (c.hz, 0.0, k)));
    INFO (c.hz << " Hz");
    REQUIRE (worst < 1.0e-6);
}

TEST_CASE ("LFO: the rate target multiplies by 2^m, clamped to 0.01..100 Hz", "[lfo][matrix]")
{
    const auto octaves = GENERATE (1.0f, -2.0f, 5.0f);
    auto rig = lfoRig();
    rig.instrument.voice.lfo[0].rateHz = 5.0f;
    rig.addSlot (ModSource::constant, ModTarget::lfo1Rate, octaves);
    rig.recompile();
    const auto v = lfoTicks (rig, 1000);

    const auto hz = std::min (100.0, 5.0 * std::exp2 ((double) octaves));
    auto worst = 0.0;
    for (int k = 0; k < (int) v.size(); ++k)
        worst = std::max (worst, std::abs (v[(size_t) k] - sinAt (hz, 0.0, k)));
    REQUIRE (worst < 1.0e-5);
}

TEST_CASE ("LFO: the depth target scales the output, clamped to 0..2", "[lfo][matrix]")
{
    const auto amount = GENERATE (-0.5f, 0.75f, 3.0f, -2.0f);
    auto rig = lfoRig();
    rig.instrument.voice.lfo[0].phase = 0.25f;
    rig.addSlot (ModSource::constant, ModTarget::lfo1Depth, amount);
    rig.recompile();
    rig.start();

    // Depth amounts are clamped to their limit ±2 on compile, the depth to 0…2.
    const auto depth = std::clamp (1.0 + std::clamp ((double) amount, -2.0, 2.0), 0.0, 2.0);
    REQUIRE (std::abs (rig.sums[ModTarget::pitch] - depth) < 1.0e-6);
    REQUIRE (std::abs (rig.voice.lfoOutput (0) - depth) < 1.0e-6);
}

TEST_CASE ("LFO: a poly LFO starts at its phase, or at a random phase from the voice's draw", "[lfo]")
{
    {
        auto rig = lfoRig();
        rig.instrument.voice.lfo[0].phase = 0.25f;
        REQUIRE (std::abs (lfoTicks (rig, 1)[0] - 1.0) < 1.0e-6);
    }

    auto rig = lfoRig();
    rig.instrument.voice.lfo[0].randomPhase = true;
    const auto a = lfoTicks (rig, 1, 12345)[0];
    const auto b = lfoTicks (rig, 1, 12345)[0];
    const auto c = lfoTicks (rig, 1, 777)[0];
    REQUIRE (juce::exactlyEqual (a, b));
    REQUIRE_FALSE (juce::exactlyEqual (a, c));

    // The first uniform of the voice's draw is LFO 1's phase.
    myzel::dsp::Rng draw (12345);
    REQUIRE (std::abs (a - std::sin (2.0 * std::numbers::pi * (double) draw.uniform())) < 1.0e-6);
}

TEST_CASE ("LFO: delay holds 0, then the fade ramps in linearly from the note-on", "[lfo]")
{
    auto rig = lfoRig();
    auto& l = rig.instrument.voice.lfo[0];
    l.rateHz = 5.0f;
    l.delay = 0.1f;
    l.fade = 0.2f;
    const auto v = lfoTicks (rig, 1500);

    auto worst = 0.0;
    for (int k = 0; k < (int) v.size(); ++k)
    {
        const auto t = 16.0 * k / fs;
        const auto gain = t < 0.1 ? 0.0 : std::min (1.0, (t - 0.1) / 0.2);
        worst = std::max (worst, std::abs (v[(size_t) k] - gain * sinAt (5.0, 0.0, k)));
    }
    REQUIRE (worst < 1.0e-6);
}

TEST_CASE ("LFO: sample and hold draws at every wrap; smooth random glides between the draws", "[lfo]")
{
    auto rig = lfoRig();
    rig.instrument.voice.lfo[0].rateHz = 10.0f;
    rig.instrument.voice.lfo[0].shape = LfoShape::sampleHold;
    const auto held = lfoTicks (rig, 3000);

    // 10 Hz: 300 ticks per cycle. Constant inside a cycle, a new value at each wrap (the phase sums
    // 1/300 per tick, so a wrap may land one tick either side of the exact one).
    std::vector<size_t> wraps;
    for (size_t k = 1; k < held.size(); ++k)
    {
        REQUIRE (held[k] >= -1.0);
        REQUIRE (held[k] < 1.0);
        if (! juce::exactlyEqual (held[k], held[k - 1]))
        {
            wraps.push_back (k);
            const auto offset = (k + 1) % 300;
            REQUIRE (offset <= 2);
        }
    }
    REQUIRE (wraps.size() >= 8);

    rig.instrument.voice.lfo[0].shape = LfoShape::smoothRandom;
    const auto smooth = lfoTicks (rig, 3000);
    auto steepest = 0.0;
    for (size_t k = 1; k < smooth.size(); ++k)
        steepest = std::max (steepest, std::abs (smooth[k] - smooth[k - 1]));

    // A cosine glide over 300 ticks between values at most 2 apart moves at most π/300 per tick.
    REQUIRE (steepest <= std::numbers::pi / 300.0 + 1.0e-6);

    // It passes through the held values at the wraps (same seed, same draws): the first tick after
    // a wrap is within one tick's cosine glide, (π/300)²/4 of the gap, of the value it left.
    for (auto k : wraps)
        REQUIRE (std::abs (smooth[k] - held[k - 1]) < 2.0 * std::pow (std::numbers::pi / 300.0, 2) / 4.0 + 1.0e-6);
}

TEST_CASE ("LFO: mono LFOs run free from the reset and lock to the song position when synced", "[lfo]")
{
    agate::engine::Instrument instrument;
    auto& lfo = instrument.voice.lfo;
    lfo[0].poly = false;
    lfo[0].rateHz = 3.0f;
    lfo[1].poly = false;
    lfo[1].sync = true;
    lfo[1].syncRate = { agate::engine::SyncDivision::half, agate::engine::SyncFeel::straight };
    lfo[1].phase = 0.1f;
    const auto matrix = CompiledMatrix::compile (instrument, {});

    MonoLfos mono;
    mono.prepare (fs);
    mono.reset();
    agate::engine::InstrumentSources sources;
    TempoAnchor anchor { 1000, 3.0, 120.0 };

    const std::int64_t start = 4096;
    for (std::int64_t t = start; t < start + 48000; t += 16)
    {
        if (t == start + 24000)
            anchor = { t, 0.0, 120.0 };      // the transport jumped to bar 1

        mono.tick (t, instrument.voice, *matrix, anchor, false, sources);

        const auto free = std::sin (2.0 * std::numbers::pi * 3.0 * (double) (t - start) / fs);
        const auto beats = anchor.beats + (double) (t - anchor.sample) * 2.0 / fs;
        const auto synced = std::sin (2.0 * std::numbers::pi * (0.1 + beats / 2.0));

        REQUIRE (std::abs (sources.monoLfo[0] - free) < 1.0e-6);
        REQUIRE (std::abs (sources.monoLfo[1] - synced) < 1.0e-6);
        REQUIRE (juce::exactlyEqual (sources.monoLfo[2], 0.0f));
    }
}

TEST_CASE ("LFO: a mono LFO's rate takes instrument sources only", "[lfo][matrix]")
{
    agate::engine::Instrument instrument;
    instrument.voice.lfo[0].poly = false;
    instrument.voice.lfo[0].rateHz = 2.0f;

    auto slot = [&] (ModSource s, float amount)
    {
        agate::engine::MatrixSlot m;
        m.source.source = s;
        m.target = ModTarget::lfo1Rate;
        m.amount = amount;
        instrument.matrix.push_back (m);
    };
    slot (ModSource::modWheel, 1.0f);       // global: applies
    slot (ModSource::velocity, 3.0f);       // per note: inactive for a mono LFO
    const auto matrix = CompiledMatrix::compile (instrument, {});
    REQUIRE (matrix->monoLfoSlots.size() == 1);

    MonoLfos mono;
    mono.prepare (fs);
    mono.reset();
    agate::engine::InstrumentSources sources;
    sources.modWheel = 1.0f;
    const TempoAnchor anchor;

    // 2 Hz × 2^1 = 4 Hz once the first tick has read the mod wheel.
    std::vector<double> v;
    for (std::int64_t t = 0; t < 24000; t += 16)
    {
        mono.tick (t, instrument.voice, *matrix, anchor, false, sources);
        v.push_back (sources.monoLfo[0]);
    }

    for (int k = 1; k < (int) v.size(); ++k)
        REQUIRE (std::abs (v[(size_t) k] - std::sin (2.0 * std::numbers::pi * 4.0 * 16.0 * k / fs)) < 1.0e-6);
}

TEST_CASE ("LFO: a mono LFO's delay and fade restart at the first note after silence", "[lfo]")
{
    agate::engine::Instrument instrument;
    auto& l = instrument.voice.lfo[0];
    l.poly = false;
    l.shape = LfoShape::square;
    l.rateHz = 0.5f;
    l.delay = 0.05f;
    l.fade = 0.1f;
    const auto matrix = CompiledMatrix::compile (instrument, {});

    MonoLfos mono;
    mono.prepare (fs);
    mono.reset();
    agate::engine::InstrumentSources sources;
    const TempoAnchor anchor;

    const std::int64_t note = 16000;
    for (std::int64_t t = 0; t < 32000; t += 16)
    {
        mono.tick (t, instrument.voice, *matrix, anchor, t == note, sources);

        if (t >= note)
        {
            const auto age = (double) (t - note) / fs;
            const auto gain = age < 0.05 ? 0.0 : std::min (1.0, (age - 0.05) / 0.1);
            REQUIRE (std::abs (std::abs (sources.monoLfo[0]) - gain) < 1.0e-6);
        }
    }
}

TEST_CASE ("LFO: a poly LFO reading a mono one sees the instrument's value", "[lfo][matrix]")
{
    auto rig = lfoRig();
    rig.instrument.voice.lfo[0].poly = false;
    rig.sources.monoLfo[0] = -0.375f;
    rig.start();
    REQUIRE (juce::exactlyEqual (rig.sums[ModTarget::pitch], -0.375f));
}
