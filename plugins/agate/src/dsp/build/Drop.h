#pragma once

#include "dsp/analysis/AnalysisJobs.h"
#include "dsp/analysis/Drop.h"
#include "dsp/analysis/ZonePerNote.h"
#include "dsp/build/Operation.h"
#include "dsp/build/Samples.h"

#include <memory>
#include <optional>
#include <vector>

// The five drop targets (NOTES.md, Drop targets; PLAN.md, UI and Browser): files dropped on the map
// or sent from the browser become one group of zones, analysed first where the target needs it, and
// land as one InstrumentEdit. The drop-level decisions (roots, key ranges, layers, normalise) are
// the analysis area's (../analysis/Drop.h); this file runs the jobs and builds the zones.

namespace agate::build
{

enum class DropTarget
{
    chromatic,          // one key per file from the start key, in name order
    optimized,          // roots, layers by loudness, auto-loop for what sustains, balanced gain, crop
    velocityStack,      // every file on one key, layered by loudness
    slice,              // one file cut at its transients, one slice per key
    zonePerNote         // one long file split at its notes, each on its own root
};

struct DropSettings
{
    DropTarget target = DropTarget::optimized;
    std::optional<int> key;                 // the key under the pointer; none from the browser's Send to
    bool crop = true;                       // Optimized
    bool autoLoop = true;                   // Optimized
    bool normalise = true;                  // Optimized: one gain per stack to the target loudness
    std::optional<double> hostTempo;        // Slice: the tempo when the file has none

    /**
        Optimized: an existing group's ID (the browser's Load into the selected group). Each zone
        then lands there on its root key alone, never spread over the keys between roots; a group
        gone meanwhile gives a new one, with a note.
    */
    juce::String intoGroup;
};

/** An auto-loop candidate as the zone's loop: forward, its crossfade correlated with the candidate's r. */
engine::LoopSettings autoLoopOf (const analysis::LoopCandidate&);

/** The key a target uses when the drop gives none (NOTES.md, Drop targets). */
int defaultDropKey (DropTarget, const engine::Instrument&) noexcept;

/** Message thread. Files that are not audio are skipped with a note; none left fails the operation. */
std::shared_ptr<Operation> startDrop (Context&, std::vector<juce::File>, const DropSettings&);

//==============================================================================
/** One file of a drop with what the jobs found; the assembly functions below are pure, for the tests. */
struct DroppedFile
{
    ProbedFile probe;
    analysis::HeaderData header;
    std::optional<analysis::JobResult> result;
    std::vector<float> levelDb;             // Optimized with auto-loop: RMS per envelopeHop seconds, for the decay
};

inline constexpr double envelopeHop = 0.05;

/** The file's RMS level in dBFS per envelopeHop, over all channels. Background thread. */
std::vector<float> levelEnvelope (const analysis::Audio&);

/**
    A sustaining file gets an auto-loop (NOTES.md, Optimized): a loop candidate, a stable pitch of
    ≥ 0.3 s whose tail to the crop end is no longer than itself, and a level that falls by no more than
    maxSustainDecayDb from the first to the last quarter of the stable part.
*/
bool sustains (const analysis::JobResult&, const std::vector<float>& levelDb);

inline constexpr float maxSustainDecayDb = 6.0f;

/** The level's fall in dB from the first to the last quarter of [start, end) (frames at `rate`); 0 when too short to tell. */
float decayDb (const std::vector<float>& levelDb, std::int64_t start, std::int64_t end, double rate);

/** Says that a set's names are whole octaves off the pitch its roots follow, empty where they are not (Settled 113). */
juce::String nameShiftNote (const std::vector<analysis::DropFile>&, const std::vector<analysis::RootChoice>&, analysis::MiddleC setting);

/**
    The group a drop adds, given the instrument it lands in: an empty instrument (one group, no
    zones) has its group filled, any other gets a new group named after the drop.
*/
engine::Instrument assembleChromatic (engine::Instrument, const std::vector<DroppedFile>&, int startKey, const juce::File& documentFile,
                                      juce::Random&, juce::StringArray& notes);
engine::Instrument assembleOptimized (engine::Instrument, const std::vector<DroppedFile>&, const DropSettings&, const analysis::Options&,
                                      const juce::File& documentFile, juce::Random&, juce::StringArray& notes);
engine::Instrument assembleVelocityStack (engine::Instrument, const std::vector<DroppedFile>&, int key, const analysis::Options&,
                                          const juce::File& documentFile, juce::Random&, juce::StringArray& notes);
engine::Instrument assembleSlice (engine::Instrument, const DroppedFile&, const std::vector<std::int64_t>& markers,
                                  const engine::FlexSettings& sliceFlex, std::optional<int> startKey, const juce::File& documentFile,
                                  juce::Random&, juce::StringArray& notes);

/** The notes the analysis area's zonePerNote found (../analysis/ZonePerNote.h), one zone each; unpitched ones on `unpitchedKey`. */
engine::Instrument assembleZonePerNote (engine::Instrument, const DroppedFile&, const std::vector<analysis::NoteZone>&, int unpitchedKey,
                                        const juce::File& documentFile, juce::Random&, juce::StringArray& notes);

} // namespace agate::build
