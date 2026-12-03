#pragma once

#include "dsp/engine/Instrument.h"
#include "dsp/engine/Modulation.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cstdint>
#include <memory>
#include <span>

// The voice DSP as the engine drives it (../NOTES.md, The voice, Envelopes, LFOs, Filters, Drive, Mod
// matrix): one VoiceProcessor per pool voice, the instrument's mono LFOs, and the matrix's compile
// and evaluation, all made by the VoiceFactory. Interfaces only; the voice area implements them
// in src/dsp/engine/voice/ (INTERFACES.md).

namespace agate::voice
{

/** The voice area's compiled form of the instrument's 24 slots; built on the message thread, held by the snapshot. */
class CompiledMatrix;
class VoiceProcessor;

/** One envelope's base values for a tick: instrument plus offsets, clamped to the field ranges (s, level). */
struct EnvelopeControl
{
    float delay = 0.0f, attack = 0.0f, hold = 0.0f, decay = 0.5f, sustain = 1.0f, release = 0.15f;
};

/**
    The base values of a voice's controls before the matrix, computed by the engine at each tick
    (../NOTES.md, Offsets, Global parameters): the instrument's value (the host parameter where
    there is one) plus the group's and the zone's offsets. The voice adds its targets' sums,
    applies 2^Σm to times, clamps, and updates coefficients.
*/
struct VoiceControl
{
    std::array<float, engine::numFilters> cutoffSt {};      // p(cutoffHz) + offsets + keyTrack·(key − keyCenter), unclamped
    std::array<float, engine::numFilters> resonance {};     // unclamped
    float drive = 0.0f;                                     // unclamped
    float blend = 1.0f;
    std::array<EnvelopeControl, engine::numEnvelopes> envelopes {};     // ENV 1's A, D, S, R from the host parameters
    double tempoBpm = 120.0;                                // the host's, or 120 (synced poly LFOs)
};

/** How a voice starts (NOTES.md, Note-on, step 8). */
struct VoiceStart
{
    const engine::VoiceSettings* settings = nullptr;   // the snapshot's; alive while the voice is
    int groupIndex = 0;                     // the slot scopes' reference
    float velocity = 0.0f;                  // 0…1
    float ampVelocityGain = 1.0f;           // velocityCurve (v)^s of ENV 1, the engine's gStatic factor; ENV 1's source is scaled by it
    int key = 60;
    std::uint32_t seed = 1;                 // the voice's draw: random LFO phase, sample and hold (≠ 0)
    int inputChannels = 1;                  // the player's: 1 or 2
    int startRampSamples = 0;               // 0: the file's own onset (Gate 1); else max (fadeIn, 2 ms), raised cosine
    VoiceControl control;                   // the first values, at the note-on sample
    const VoiceProcessor* handOver = nullptr;     // legato: copy this voice's envelope stages and levels
};

/**
    One voice's processing after the player (NOTES.md, The voice): drive, the two filters and their
    blend, ENV 1 and its smoother, the gain smoothers, the pan to stereo, the start ramp and the
    fades. Envelopes 2 and 3 and the poly LFOs run here too and are its matrix sources. ENV 1's
    2 ms floors on decay and release and its 0.5 ms smoother are applied here (NOTES.md, Envelopes).

    Per voice and tick the engine calls tick() then setGains(), then renders segments that never
    cross a tick start. At the note-on: start(), tick(), setGains() at the note-on sample (off the
    grid), then the grid. Audio thread for every call but prepare(); nothing allocates or locks.
    A stage at its neutral setting is skipped, never multiplied by 1 (Gate 1).
*/
class VoiceProcessor
{
public:
    virtual ~VoiceProcessor() = default;

    /** Message thread: the rate's coefficients and any buffer up to maxBlockSize. */
    virtual void prepare (double sampleRate, int maxBlockSize) = 0;

    virtual void start (const VoiceStart&) noexcept = 0;

    /**
        Evaluates the matrix for this voice against its own sources and the engine's, applies the
        targets the voice owns (cutoff, resonance, drive, blend, LFO rate and depth, envelope times
        and sustain) to control, and writes Σm of every target into sums for the engine's own
        (pitch, loop, level, volume, pan, glide).
    */
    virtual void tick (const VoiceControl& control, const engine::ModSources&, const CompiledMatrix&,
                       engine::TargetSums& sums) noexcept = 0;

    /** The static gains' targets, pan law applied (NOTES.md, Gains and pan): two-pole smoothers, τ 1 ms each. */
    virtual void setGains (float left, float right) noexcept = 0;

    /**
        Processes numSamples of the player's output (inputChannels channels) and writes the voice into
        the stereo bus: replace writes (the first voice on a bus in a segment, so a −0.0 or a denormal
        sample survives), else adds.
    */
    virtual void render (const float* const* input, float* left, float* right, int numSamples, bool replace) noexcept = 0;

    /** The gate closes: every envelope enters its release. Never called for one-shot and release voices. */
    virtual void release() noexcept = 0;

    /** A raised-cosine fade to silence over numSamples (kill 6 ms, choke, underrun 2 ms); ended() once it is done. */
    virtual void fadeOut (int numSamples) noexcept = 0;

    /** ENV 1 reached 0 at the end of its release, or a fade finished. */
    virtual bool ended() const noexcept = 0;

    /** ENV 1's value at the last tick, after velocity scaling: the stealing estimate is this times the voice's static gain. */
    virtual float amplitudeEnvelope() const noexcept = 0;

    /**
        At a snapshot swap, for a voice whose zone survived (../NOTES.md, Edits during playback): the
        new snapshot's settings, alive while the voice is, and the voice's group index in it (the
        slot scopes' reference). A changed filter type, slope or routing crossfades over 5 ms; the
        rest applies at the next tick. Test doubles may ignore it.
    */
    virtual void remap (const engine::VoiceSettings& settings, int groupIndex) noexcept
    {
        juce::ignoreUnused (settings, groupIndex);
    }
};

//==============================================================================
/** Where a synced mono LFO's phase is anchored (../NOTES.md, Event timing, Tempo): φ = beats + (t − sample)·bpm/60/fs. */
struct TempoAnchor
{
    std::int64_t sample = 0;                // absolute sample on the engine's clock
    double beats = 0.0;                     // song position there, quarter notes
    double bpm = 120.0;
};

/** The instrument's mono LFOs (NOTES.md, LFOs: Mono). Audio thread but prepare(). */
class InstrumentModulation
{
public:
    virtual ~InstrumentModulation() = default;

    virtual void prepare (double sampleRate) = 0;
    virtual void reset() noexcept = 0;

    /**
        At each tick start t: advances the mono LFOs and writes their values into sources.monoLfo
        (0 for poly ones). Their rate and depth targets read instrument sources only. firstNote: a
        note started since the last tick after all notes were released (their delay and fade restart).
    */
    virtual void tick (std::int64_t t, const engine::VoiceSettings&, const CompiledMatrix&, const TempoAnchor&,
                       bool firstNote, engine::InstrumentSources& sources) noexcept = 0;
};

//==============================================================================
class VoiceFactory
{
public:
    virtual ~VoiceFactory() = default;

    /** Message thread. */
    virtual void prepare (double sampleRate, int maxBlockSize) = 0;
    virtual std::unique_ptr<VoiceProcessor> createVoice() = 0;
    virtual std::unique_ptr<InstrumentModulation> createInstrumentModulation() = 0;

    /**
        Message thread: the instrument's slots in a form the audio thread evaluates without lookups.
        groupIds are the snapshot's groups in order: a slot's scope becomes an index; a scope whose
        group is gone bypasses the slot. Slots on unknown or M2 targets compile as bypassed.
    */
    virtual std::shared_ptr<const CompiledMatrix> compileMatrix (const engine::Instrument&,
                                                                 std::span<const juce::String> groupIds) const = 0;

    /**
        Audio thread, at a note-on, before any voice exists: Σm of the note-on targets (Sample select,
        Sample start) for a voice of this group, with envelopes at their start level and LFOs at their
        start phase (NOTES.md, Targets).
    */
    virtual void evaluateNoteOn (const CompiledMatrix&, const engine::ModSources&, const engine::VoiceSettings&,
                                 int groupIndex, engine::TargetSums& sums) const noexcept = 0;
};

std::unique_ptr<VoiceFactory> makeVoiceFactory();

} // namespace agate::voice
