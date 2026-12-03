#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <functional>
#include <vector>

// The instrument area's message-thread helpers over the data of Instrument.h (NOTES.md, Data model,
// Identifiers): document IDs, a new instrument, run-time handles, merge and paste, and the
// validation that clamps every field to its range and repairs the relations between fields.
// src/formats calls validate() on every document it reads; the editor may call it after an edit.

namespace agate::engine
{

/** Positions beyond this are clamped: room for any file, far from int64 overflow in end − start. */
inline constexpr std::int64_t maxFrame = std::int64_t (1) << 40;

inline constexpr int maxCurvePoints = 128;

//==============================================================================
enum class IdKind { group, zone, sample, slot };

/** The one-letter prefix of a kind: g, z, s, m (../../formats/NOTES.md, Conventions). */
char idPrefix (IdKind) noexcept;

/** True for the prefix and 8 lowercase hex digits; readers accept any non-empty string. */
bool isCanonicalId (IdKind, const juce::String&);

/** A new ID: the prefix and 8 hex digits of a random 32-bit number, re-drawn while `taken` says so. */
juce::String drawId (IdKind, juce::Random&, const std::function<bool (const juce::String&)>& taken);

/** Every ID of one kind in the instrument (zones across all groups). */
juce::StringArray idsOf (const Instrument&, IdKind);

//==============================================================================
/** A new instrument: one empty group and the three default slots (NOTES.md, Mod matrix), handles assigned. */
Instrument newInstrument (juce::Random&);

/** The default slots: ENV 2 → Filter 1 cutoff, LFO 1 → Pitch via Mod wheel, Velocity → Filter 1 cutoff, each at 0. */
std::vector<MatrixSlot> defaultMatrixSlots (juce::Random&, const std::function<bool (const juce::String&)>& taken);

/** Gives every sample, group, zone and slot without a handle a new one. */
void assignHandles (Instrument&);

/** Clears every run-time field (handles, the missing marks): what a document holds. */
void clearRunTimeFields (Instrument&);

//==============================================================================
struct MergeResult
{
    int idsRedrawn = 0;                     // objects of `from` whose ID collided
    int samplesShared = 0;                  // samples of `from` that were already in the instrument
    int slotsDropped = 0;                   // slots beyond 24
    int groupsDropped = 0;                  // groups beyond 512
};

/**
    Adds another instrument's samples, groups and matrix slots (dropping one instrument onto
    another). An ID that collides is re-drawn and every reference to it follows; a sample with the
    same ID and the same file is shared. The added objects get new handles.
*/
MergeResult mergeInstrument (Instrument& into, Instrument from, juce::Random&);

/** Appends zones to a group, re-drawing the IDs that collide; the zones get new handles. */
void pasteZones (Instrument&, size_t groupIndex, std::vector<Zone>, juce::Random&);

/** Appends a group (with its zones), re-drawing the IDs that collide; new handles. */
void pasteGroup (Instrument&, Group, juce::Random&);

//==============================================================================
/** One repair made by validate(). */
struct ValidationIssue
{
    juce::String code;                      // clamped, reordered, idRedrawn, dropped, danglingReference
    juce::String what;                      // the field's path without indices: groups.zones.loop.start
    juce::String where;                     // with indices: groups[0].zones[3].loop.start
    juce::String message;
};

using IssueSink = std::function<void (const ValidationIssue&)>;

/**
    Brings every field into its range (NOTES.md, Data model) and repairs the relations between
    fields: lo ≤ hi, start < end, a loop inside its zone, crossfades and fades that fit, unique
    non-empty IDs, at most 512 groups and 24 slots. Positions are checked against each other, not
    against the file (unknown here); the snapshot build resolves `end` against the file. A dangling
    reference (a zone's sample, a slot's scope) is kept and reported. Idempotent: a second call
    changes nothing and reports nothing.
*/
void validate (Instrument&, const IssueSink&, juce::Random&);

} // namespace agate::engine
