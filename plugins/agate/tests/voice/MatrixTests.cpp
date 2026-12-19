// The mod matrix (../../src/dsp/engine/NOTES.md, Mod matrix): the slot formula with its curves,
// inversions and Via range; breakpoints; what compiling drops and clamps; group scope; every
// source's value; the lists by rate; the targets the voice applies itself (cutoff, resonance,
// drive, blend, envelope times and sustain) with their clamps; the sums it hands the engine; and the
// note-on evaluation.

#include "VoiceHarness.h"

#include "common/dsp/Filters.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace agate::voice;
using namespace agate::voice::testing;
using agate::engine::CurvePreset;
using agate::engine::ModSource;
using agate::engine::ModTarget;

namespace
{
    constexpr double fs = 48000.0;

    /** The NOTES' formula, written out on its own. */
    float expected (const agate::engine::MatrixSlot& slot, float x, float v)
    {
        const auto bipolar = agate::engine::infoOf (slot.source.source).bipolar;
        const auto a = bipolar ? std::abs (x) : x;
        float s = a;
        switch (slot.source.curve)
        {
            case CurvePreset::linear:     break;
            case CurvePreset::slowStart:  s = a * a; break;
            case CurvePreset::fastStart:  s = 1.0f - (1.0f - a) * (1.0f - a); break;
            case CurvePreset::step:       s = a >= 0.5f ? 1.0f : 0.0f; break;
        }
        if (bipolar && x < 0.0f)
            s = -s;
        if (slot.source.invert)
            s = bipolar ? -s : 1.0f - s;

        if (slot.via.source == ModSource::none)
            return slot.amount * s;

        auto vv = agate::engine::infoOf (slot.via.source).bipolar ? (v + 1.0f) / 2.0f : v;
        if (slot.via.invert)
            vv = 1.0f - vv;
        return (slot.amountAtViaMin + (slot.amount - slot.amountAtViaMin) * vv) * s;
    }

    std::shared_ptr<const CompiledMatrix> compileOne (const agate::engine::MatrixSlot& slot, std::vector<juce::String> groups = {})
    {
        agate::engine::Instrument instrument;
        instrument.matrix.push_back (slot);
        return CompiledMatrix::compile (instrument, groups);
    }
} // namespace

TEST_CASE ("Matrix: one slot's m is curve, inversion, then the amount scaled by the Via range", "[matrix]")
{
    const auto curve = GENERATE (CurvePreset::linear, CurvePreset::slowStart, CurvePreset::fastStart, CurvePreset::step);
    const auto source = GENERATE (ModSource::modWheel, ModSource::bend);     // unipolar, bipolar
    const auto via = GENERATE (ModSource::none, ModSource::aftertouch, ModSource::lfo2);
    const auto invertSource = GENERATE (false, true);
    const auto invertVia = GENERATE (false, true);

    agate::engine::MatrixSlot slot;
    slot.source.source = source;
    slot.source.curve = curve;
    slot.source.invert = invertSource;
    slot.via.source = via;
    slot.via.invert = invertVia;
    slot.target = ModTarget::pitch;
    slot.amount = 7.0f;
    slot.amountAtViaMin = -3.0f;
    const auto matrix = compileOne (slot);
    REQUIRE (matrix->slots.size() == 1);

    agate::engine::InstrumentSources instrument;
    agate::engine::NoteSources note;
    SourceValues values;

    for (auto x : { -1.0f, -0.6f, -0.2f, 0.0f, 0.3f, 0.5f, 0.8f, 1.0f })
    {
        for (auto v : { -1.0f, -0.25f, 0.0f, 0.4f, 1.0f })
        {
            const auto bipolarSource = source == ModSource::bend;
            const auto sx = bipolarSource ? x : std::abs (x);
            const auto vx = via == ModSource::lfo2 ? v : std::abs (v);
            instrument.modWheel = sx;
            instrument.bend = sx;
            instrument.aftertouch = vx;
            fillEngineSources (values, { &instrument, &note });
            values.fixed[(size_t) ModSource::lfo2] = vx;

            auto reference = slot;
            if (via == ModSource::none)
                reference.amountAtViaMin = 0.0f;
            INFO ("x " << sx << " v " << vx);
            REQUIRE (std::abs (matrix->evaluate (matrix->slots[0], values) - expected (reference, sx, vx)) < 1.0e-6f);
        }
    }
}

TEST_CASE ("Matrix: breakpoints read MIDI-scaled sources on 0..127, bipolar ones on -1..+1", "[matrix]")
{
    agate::engine::MatrixSlot slot;
    slot.source.source = ModSource::cc;
    slot.source.number = 74;
    slot.source.points = { { 127.0f, 1.0f }, { 0.0f, 0.0f }, { 64.0f, 0.8f } };      // unsorted on purpose
    slot.target = ModTarget::filter1Cutoff;
    slot.amount = 10.0f;
    const auto matrix = compileOne (slot);

    agate::engine::InstrumentSources instrument;
    SourceValues values;
    auto at = [&] (float cc)
    {
        instrument.cc[74] = cc;
        fillEngineSources (values, { &instrument, nullptr });
        return matrix->evaluate (matrix->slots[0], values);
    };

    REQUIRE (std::abs (at (0.0f)) < 1.0e-6f);
    REQUIRE (std::abs (at (32.0f / 127.0f) - 4.0f) < 1.0e-5f);
    REQUIRE (std::abs (at (64.0f / 127.0f) - 8.0f) < 1.0e-5f);
    REQUIRE (std::abs (at (1.0f) - 10.0f) < 1.0e-5f);

    slot.source.source = ModSource::key;
    slot.source.points = { { -1.0f, 1.0f }, { 0.0f, 0.0f }, { 1.0f, 0.5f } };
    const auto bipolar = compileOne (slot);
    agate::engine::NoteSources note;
    note.key = -0.5f;
    fillEngineSources (values, { &instrument, &note });
    REQUIRE (std::abs (bipolar->evaluate (bipolar->slots[0], values) - 5.0f) < 1.0e-5f);
    note.key = 0.5f;
    fillEngineSources (values, { &instrument, &note });
    REQUIRE (std::abs (bipolar->evaluate (bipolar->slots[0], values) - 2.5f) < 1.0e-5f);
}

TEST_CASE ("Matrix: compiling drops silent slots and clamps amounts to the target's limit", "[matrix]")
{
    agate::engine::Instrument instrument;
    auto add = [&] (ModSource s, ModTarget t, float amount) -> agate::engine::MatrixSlot&
    {
        agate::engine::MatrixSlot m;
        m.source.source = s;
        m.target = t;
        m.amount = amount;
        instrument.matrix.push_back (m);
        return instrument.matrix.back();
    };

    add (ModSource::env2, ModTarget::filter1Cutoff, 0.0f);                 // default slot 1: amount 0
    add (ModSource::lfo1, ModTarget::pitch, 0.0f).via.source = ModSource::modWheel;    // default slot 2
    add (ModSource::velocity, ModTarget::filter1Cutoff, 0.0f);             // default slot 3
    add (ModSource::none, ModTarget::pitch, 5.0f);
    add (ModSource::velocity, ModTarget::none, 5.0f);
    add (ModSource::velocity, ModTarget::pitch, 5.0f).bypass = true;
    add (ModSource::velocity, ModTarget::pitch, 5.0f).scopeGroupId = "gGone";

    const auto silent = CompiledMatrix::compile (instrument, std::vector<juce::String> { "gA" });
    REQUIRE (silent->slots.empty());
    REQUIRE (silent->sourcesRead == 0);

    add (ModSource::velocity, ModTarget::pitch, 500.0f);
    add (ModSource::velocity, ModTarget::filter2Resonance, -3.0f);
    auto& via = add (ModSource::random, ModTarget::sampleStart, 0.5f);
    via.via.source = ModSource::modWheel;
    via.amountAtViaMin = -9.0f;
    add (ModSource::velocity, ModTarget::pitch, 2.0f).scopeGroupId = "gB";
    add (ModSource::velocity, ModTarget::flexSpeed, 9.0f);

    const std::vector<juce::String> groups { "gA", "gB" };
    const auto m = CompiledMatrix::compile (instrument, groups);
    REQUIRE (m->slots.size() == 5);
    REQUIRE (juce::exactlyEqual (m->slots[4].amount, 2.0f));
    REQUIRE (juce::exactlyEqual (m->slots[0].amount, 96.0f));
    REQUIRE (juce::exactlyEqual (m->slots[1].amount, -1.0f));
    REQUIRE (juce::exactlyEqual (m->slots[2].amountAtViaMin, -1.0f));
    REQUIRE (m->slots[3].scope == 1);
    REQUIRE (m->reads (ModSource::velocity));
    REQUIRE (m->reads (ModSource::modWheel));
    REQUIRE_FALSE (m->reads (ModSource::lfo1));
    REQUIRE (m->noteOnSlots.size() == 1);
    REQUIRE (m->tickSlots.size() == 4);
}

TEST_CASE ("Matrix: a scoped slot reaches only its group's voices", "[matrix]")
{
    agate::engine::MatrixSlot slot;
    slot.source.source = ModSource::constant;
    slot.target = ModTarget::pitch;
    slot.amount = 3.0f;
    slot.scopeGroupId = "gB";
    const auto m = compileOne (slot, { "gA", "gB", "gC" });

    SourceValues values;
    fillEngineSources (values, {});
    for (int g = 0; g < 3; ++g)
    {
        agate::engine::TargetSums sums;
        m->accumulate (m->tickSlots, values, g, sums);
        REQUIRE (juce::exactlyEqual (sums[ModTarget::pitch], g == 1 ? 3.0f : 0.0f));
    }
}

TEST_CASE ("Matrix: every source reads its value", "[matrix]")
{
    agate::engine::InstrumentSources instrument;
    instrument.bend = -0.5f;
    instrument.modWheel = 0.25f;
    instrument.aftertouch = 0.75f;
    instrument.cc[7] = 0.125f;
    instrument.macro[2] = 0.6f;
    agate::engine::NoteSources note;
    note.velocity = 0.9f;
    note.releaseVelocity = 0.3f;
    note.key = -0.2f;
    note.random = 0.42f;
    note.pressure = 0.11f;
    note.slide = 0.66f;
    note.expression = 0.77f;
    note.vibrato = 0.88f;
    note.macroOffset[2] = 0.7f;

    SourceValues v;
    fillEngineSources (v, { &instrument, &note });
    REQUIRE (juce::exactlyEqual (v.get (ModSource::velocity, 0), 0.9f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::releaseVelocity, 0), 0.3f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::key, 0), -0.2f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::random, 0), 0.42f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::bend, 0), -0.5f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::modWheel, 0), 0.25f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::aftertouch, 0), 0.75f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::notePressure, 0), 0.11f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::noteSlide, 0), 0.66f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::noteExpression, 0), 0.77f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::noteVibrato, 0), 0.88f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::cc, 7), 0.125f));
    REQUIRE (juce::exactlyEqual (v.get (ModSource::constant, 0), 1.0f));

    // The macro's per-note CLAP offset is added before the clamp to 0…1 (macro 3 is index 2).
    REQUIRE (juce::exactlyEqual (v.get (ModSource::macro, 2), 1.0f));
    note.macroOffset[2] = -0.25f;
    fillEngineSources (v, { &instrument, &note });
    REQUIRE (std::abs (v.get (ModSource::macro, 2) - 0.35f) < 1.0e-7f);

    // A slot's macro number is 1…8, its CC number 0…127.
    agate::engine::MatrixSlot slot;
    slot.source.source = ModSource::macro;
    slot.source.number = 3;
    slot.target = ModTarget::pitch;
    slot.amount = 1.0f;
    const auto m = compileOne (slot);
    REQUIRE (std::abs (m->evaluate (m->slots[0], v) - 0.35f) < 1.0e-7f);
}

TEST_CASE ("Matrix: the voice applies its own targets with their clamps and units", "[matrix][voice]")
{
    VoiceRig rig (fs);
    auto& voice = rig.instrument.voice;
    voice.filters[0].mode = agate::engine::FilterMode::lowpass;
    voice.filters[1].mode = agate::engine::FilterMode::highpass;
    voice.routing = agate::engine::FilterRouting::parallel;
    rig.control.cutoffSt = { 60.0f, 70.0f };
    rig.control.resonance = { 0.2f, 0.9f };
    rig.control.drive = 0.25f;
    rig.control.blend = 0.5f;
    rig.control.envelopes[1] = { 0.01f, 0.2f, 0.03f, 0.4f, 0.5f, 0.3f };

    rig.addSlot (ModSource::modWheel, ModTarget::filter1Cutoff, 24.0f);
    rig.addSlot (ModSource::modWheel, ModTarget::filter2Resonance, 1.0f);
    rig.addSlot (ModSource::modWheel, ModTarget::drive, 0.5f);
    rig.addSlot (ModSource::modWheel, ModTarget::blend, -0.25f);
    rig.addSlot (ModSource::modWheel, ModTarget::env2Attack, 1.0f);
    rig.addSlot (ModSource::modWheel, ModTarget::env2Release, -2.0f);
    rig.addSlot (ModSource::modWheel, ModTarget::env2Sustain, 0.25f);
    rig.recompile();

    rig.sources.modWheel = 0.5f;
    rig.start();

    // Cutoff in st: 60 + 12; F2's resonance 0.9 + 0.5 clamped at 1 (Q 20); drive 0.25 + 0.25; blend 0.5 − 0.125.
    REQUIRE (std::abs (rig.voice.filters().slot (0).first().g / myzel::dsp::prewarp (semitonesToHz (72.0), fs) - 1.0) < 1.0e-6);
    REQUIRE (std::abs (rig.voice.filters().slot (1).first().k - 1.0 / 20.0) < 1.0e-9);
    REQUIRE (std::abs (rig.voice.driveAmount() - driveFactor (0.5)) < 1.0e-6);
    REQUIRE (std::abs (rig.voice.blendValue() - 0.375) < 1.0e-6);

    // ENV 2's attack is 0.2·2^0.5 s: it reaches 1 after that many samples.
    const auto attackSamples = 0.2 * std::sqrt (2.0) * fs, delaySamples = 0.01 * fs;
    for (int i = 0; i < (int) (delaySamples + attackSamples) / 16 + 1; ++i)
        rig.nextTick();
    REQUIRE (rig.voice.envelope (1).currentStage() != agate::voice::Envelope::Stage::attack);

    // Sustain 0.5 + 0.125.
    for (int i = 0; i < 3 * 48000 / 16; ++i)
        rig.nextTick();
    REQUIRE (std::abs (rig.voice.envelope (1).get() - 0.625) < 1.0e-9);

    // The cutoff stops at min (20 kHz, 0.45·fs).
    rig.sources.modWheel = 1.0f;
    rig.control.cutoffSt[0] = 140.0f;
    rig.nextTick();
    REQUIRE (std::abs (rig.voice.filters().slot (0).first().g - myzel::dsp::prewarp (20000.0, fs)) < 1.0e-9);
}

TEST_CASE ("Matrix: the sums of the engine's targets come back unclamped, in their units", "[matrix][voice]")
{
    VoiceRig rig (fs);
    rig.addSlot (ModSource::velocity, ModTarget::pitch, 12.0f);
    rig.addSlot (ModSource::velocity, ModTarget::level, -0.5f);
    rig.addSlot (ModSource::constant, ModTarget::volume, -6.0f);
    rig.addSlot (ModSource::key, ModTarget::pan, 1.0f);
    rig.addSlot (ModSource::constant, ModTarget::glide, 1.0f);
    rig.addSlot (ModSource::constant, ModTarget::loopPosition, 0.25f);
    rig.addSlot (ModSource::constant, ModTarget::loopLength, -0.5f);
    rig.addSlot (ModSource::constant, ModTarget::pitch, 1.0f);
    rig.recompile();
    rig.note.velocity = 0.5f;
    rig.note.key = -0.25f;
    rig.start();

    REQUIRE (std::abs (rig.sums[ModTarget::pitch] - 7.0f) < 1.0e-6f);
    REQUIRE (std::abs (rig.sums[ModTarget::level] + 0.25f) < 1.0e-6f);
    REQUIRE (std::abs (rig.sums[ModTarget::volume] + 6.0f) < 1.0e-6f);
    REQUIRE (std::abs (rig.sums[ModTarget::pan] + 0.25f) < 1.0e-6f);
    REQUIRE (std::abs (rig.sums[ModTarget::glide] - 1.0f) < 1.0e-6f);
    REQUIRE (std::abs (rig.sums[ModTarget::loopPosition] - 0.25f) < 1.0e-6f);
    REQUIRE (std::abs (rig.sums[ModTarget::loopLength] + 0.5f) < 1.0e-6f);
    REQUIRE (juce::exactlyEqual (rig.sums[ModTarget::sampleStart], 0.0f));
}

TEST_CASE ("Matrix: note-on targets read envelopes at their start and LFOs at their start phase", "[matrix]")
{
    agate::engine::Instrument instrument;
    instrument.voice.lfo[1].phase = 0.25f;
    instrument.voice.lfo[1].shape = agate::engine::LfoShape::sine;

    auto add = [&] (ModSource s, ModTarget t, float amount)
    {
        agate::engine::MatrixSlot m;
        m.source.source = s;
        m.target = t;
        m.amount = amount;
        instrument.matrix.push_back (m);
    };
    add (ModSource::velocity, ModTarget::sampleSelect, -40.0f);
    add (ModSource::lfo2, ModTarget::sampleStart, 0.5f);
    add (ModSource::env2, ModTarget::sampleStart, 1.0f);
    add (ModSource::constant, ModTarget::lfo2Depth, -0.5f);
    add (ModSource::constant, ModTarget::pitch, 3.0f);          // a tick target: not part of the note-on sums
    const auto matrix = CompiledMatrix::compile (instrument, {});

    VoiceDspFactory factory;
    factory.prepare (fs, 512);
    agate::engine::InstrumentSources sources;
    agate::engine::NoteSources note;
    note.velocity = 0.5f;
    agate::engine::TargetSums sums;
    sums[ModTarget::pitch] = 99.0f;
    factory.evaluateNoteOn (*matrix, { &sources, &note }, instrument.voice, 0, sums);

    REQUIRE (std::abs (sums[ModTarget::sampleSelect] + 20.0f) < 1.0e-6f);
    REQUIRE (std::abs (sums[ModTarget::sampleStart] - 0.25f) < 1.0e-6f);     // LFO 2 at phase 0.25 (1) × depth 0.5 × 0.5
    REQUIRE (juce::exactlyEqual (sums[ModTarget::pitch], 0.0f));
}
