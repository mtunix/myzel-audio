#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <vector>

/**
    The Groups sidebar's edits on a copy of the instrument (src/ui/DESIGN.md, Sidebar): each is what one
    EditorModel::edit or one gesture does, so each is one undo step. Message thread; no I/O.
*/
namespace agate::ui::groupsEdit
{

/** A new empty group after `afterIndex` (−1: at the end), named "Group n", its tint the next after its neighbour's. Returns its ID, empty at 512 groups. */
juce::String addGroup (engine::Instrument&, juce::Random&, int afterIndex = -1);

/** Copies of these groups and their zones, each right after its original with new IDs and the next tint. Returns the copies' IDs. */
std::vector<juce::String> duplicateGroups (engine::Instrument&, const std::vector<juce::String>& ids, juce::Random&);

/** Removes these groups and their zones (a matrix slot scoped to one is left to the snapshot build, which bypasses it). Returns how many. */
int deleteGroups (engine::Instrument&, const std::vector<juce::String>& ids);

/** Removes these zones from their groups. */
int deleteZones (engine::Instrument&, const std::vector<juce::String>& ids);

bool renameGroup (engine::Instrument&, const juce::String& id, const juce::String& name);

/** Calls `change` on each of these groups that exists, in the instrument's order. */
void forGroups (engine::Instrument&, const std::vector<juce::String>& ids, const std::function<void (engine::Group&)>& change);

/** A chain of these groups, positions 1…n in the order given (engine NOTES.md, Round robin: the editor writes 1…k). */
void makeRoundRobinChain (engine::Instrument&, const std::vector<juce::String>& ids, engine::RoundRobinMode);

/** The chain names in use, for a new one. */
juce::String newChainName (const engine::Instrument&);

/** What a relative drag on the zone list moves. */
enum class Field
{
    keys,       // the key range and the root together: the zone moves along the keyboard
    root,       // the root alone
    velocity    // the velocity range
};

/** The zones of these groups, in order. */
std::vector<juce::String> zonesOfGroups (const engine::Instrument&, const std::vector<juce::String>& groupIds);

/** The part of `delta` every one of these zones can take, so the move stays relative (each keeps its distance to the others). */
int clampShift (const engine::Instrument&, const std::vector<juce::String>& zoneIds, Field, int delta);

/** Moves the field of these zones by `delta` (clamped by clampShift). */
void shiftZones (engine::Instrument&, const std::vector<juce::String>& zoneIds, Field, int delta);

/** "C3" (middle C, 60, is C3 by default; C4 otherwise). */
juce::String noteName (int key, bool middleCIsC3 = true);

/** "C3–G4", or one note where lo equals hi. */
juce::String keyRange (int lo, int hi, bool middleCIsC3 = true);

/** A note name read back: "C3", "F#2", "Bb-1", or a number 0…127; none for anything else. */
std::optional<int> parseNote (const juce::String&, bool middleCIsC3 = true);

/** "C1-C2", "36-48" or one note; none if it does not read. */
std::optional<std::pair<int, int>> parseKeyRange (const juce::String&, bool middleCIsC3 = true);

/** The keys and velocities a group's zones cover (the union of their ranges); none for an empty group. */
struct Extent
{
    int keyLo = 127, keyHi = 0, velLo = 127, velHi = 1;
};
std::optional<Extent> extentOf (const engine::Group&);

} // namespace agate::ui::groupsEdit
