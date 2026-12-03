#pragma once

#include "dsp/engine/Instrument.h"
#include "dsp/engine/Modulation.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

// The mod matrix as the audio thread evaluates it (../NOTES.md, Mod matrix): the instrument's slots
// compiled on the message thread into plain records, split by when their target is read, so a
// tick runs straight down a list with no lookups.

namespace agate::voice
{

/** What the slots read in one evaluation: a voice at a tick, a note-on, or the instrument's mono LFOs. */
struct SourceValues
{
    std::array<float, engine::numModSources> fixed {};          // by ModSource; cc and macro are read below
    const std::array<float, engine::numCcs>* cc = nullptr;
    std::array<float, engine::numMacros> macro {};              // the note's CLAP offset added, clamped to 0…1

    float get (engine::ModSource s, int number) const noexcept;
};

/** The sources the engine owns: the instrument's, and the note's when there is one; constant is 1. Envelopes and LFOs stay the caller's. */
void fillEngineSources (SourceValues&, const engine::ModSources&) noexcept;

class CompiledMatrix
{
public:
    struct Slot
    {
        engine::ModSource source = engine::ModSource::none;
        int number = 0;                     // CC 0…127, or macro index 0…7
        bool bipolar = false, invert = false;
        engine::CurvePreset curve = engine::CurvePreset::linear;
        std::uint16_t firstPoint = 0, numPoints = 0;   // breakpoints in points; none: the preset

        engine::ModSource via = engine::ModSource::none;
        int viaNumber = 0;
        bool viaBipolar = false, invertVia = false;

        engine::ModTarget target = engine::ModTarget::none;
        float amount = 0.0f, amountAtViaMin = 0.0f;
        int scope = -1;                     // a group index, −1 every voice
    };

    /**
        Message thread. Dropped: bypassed slots, slots without a source or target, slots on targets
        M1 does not run (Flex speed), slots whose scope group is gone, and slots with both amounts 0.
        Amounts are clamped to the target's limit.
    */
    static std::shared_ptr<const CompiledMatrix> compile (const engine::Instrument&, std::span<const juce::String> groupIds);

    /** One slot's m: curve, inversion, then the amount scaled by the via range. */
    float evaluate (const Slot&, const SourceValues&) const noexcept;

    /** Adds Σm of the listed slots that reach a voice of groupIndex. */
    void accumulate (std::span<const std::uint8_t> list, const SourceValues&, int groupIndex, engine::TargetSums&) const noexcept;

    /** Some slot reads the source (as its source or its via): a voice skips the LFOs no slot reads. */
    bool reads (engine::ModSource s) const noexcept { return ((sourcesRead >> (unsigned) s) & 1u) != 0; }

    std::vector<Slot> slots;
    std::vector<std::pair<float, float>> points;
    std::uint32_t sourcesRead = 0;

    std::vector<std::uint8_t> depthSlots;       // LFO depth: evaluated first, so this tick's LFO values carry them
    std::vector<std::uint8_t> tickSlots;        // every other per-tick and loop-pass target
    std::vector<std::uint8_t> noteOnSlots;      // Sample select, Sample start
    std::vector<std::uint8_t> monoLfoSlots;     // LFO rate and depth slots a mono LFO takes: unscoped, instrument-wide source and via
};

} // namespace agate::voice
