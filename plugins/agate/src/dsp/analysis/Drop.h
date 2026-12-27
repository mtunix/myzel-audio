#pragma once

#include "dsp/analysis/AnalysisJobs.h"
#include "dsp/analysis/Names.h"

#include <optional>
#include <vector>

// The drop-level steps that run once every file of a drop has reported (NOTES.md, The drop pipeline):
// the root key from the user-set order of sources with the octave-convention vote, key ranges, velocity
// layers and their ranges, normalise, and writing the results into zones. Message thread; pure
// functions of the job results.

namespace agate::analysis
{

/** What one file brings to the drop's decisions. */
struct DropFile
{
    juce::String name;                                  // the file name (a path is fine)
    HeaderData header;
    std::optional<PitchResult> pitch;
    std::optional<LoudnessResult> loudness;
};

struct RootChoice
{
    int rootKey = 60;
    float fineTune = 0.0f;                              // cents
    std::optional<RootSource> source;                   // none: no source was valid, root 60
    bool unconfident = false;                           // analysis ran without a confident result (the zone shows ?)
    bool disagree = false;                              // confident analysis and the chosen source differ by > 1 semitone
    std::optional<int> headerKey, nameKey, analysisKey; // every source's answer, for the inspector
};

/** Semitones from a note name read with C3 = 60 to its key under a convention. */
constexpr int shiftOf (MiddleC convention) noexcept { return convention == MiddleC::c3 ? 0 : -12; }

/** The same for a drop's note names, whole octaves (NOTES.md, Resolution per drop): the analysis's vote, else the setting. */
int voteNameShift (const std::vector<DropFile>&, MiddleC setting);

/** Each file's name key under the drop's resolution: note names by the voted convention, numbers by their rules. */
std::vector<std::optional<int>> resolveNameKeys (const std::vector<DropFile>&, MiddleC setting);

/** Root and fine tune per file, from the first valid source in options.rootOrder. */
std::vector<RootChoice> chooseRoots (const std::vector<DropFile>&, const Options&);

/** Key ranges for distinct roots: each root to the midpoints to its neighbours, 0 … 127 overall. Index-aligned with `roots`. */
std::vector<engine::IntRange> chromaticKeyRanges (const std::vector<int>& roots);

/** A velocity stack: the files sharing one root, in layer order, with their velocity ranges. */
struct Layering
{
    std::vector<int> order;                             // indices into the stack's files, quietest first
    std::vector<engine::IntRange> ranges;               // velocity range per file (index-aligned with the input)
    std::optional<LayerSource> source;                  // what decided the order
    bool orderUncertain = false;                        // loudness spans < 2 LU: ordered by spectral centroid
};

/** Orders `files` (one stack) by options.layerOrder and gives them ranges (NOTES.md, Velocity layers). */
Layering layerStack (const std::vector<DropFile>& files, const Options&);

/** Normalise: per zone, or one gain for a whole stack set by its loudest layer. Index-aligned level in dB. */
std::vector<float> normaliseLevels (const std::vector<double>& integrated, double target, bool keepStackBalance);

/** The same, each gain solved on the layer's block powers (normaliseGainDb): within 0.1 LU where the one-step form is not. */
std::vector<float> normaliseLevels (const std::vector<LoudnessResult>& layers, double target, bool keepStackBalance);

/** Writes a root choice into a zone unless the root group is locked or no source answered (the zone keeps its root). */
void applyRoot (engine::Zone&, const RootChoice&, std::uint32_t lockedGroups);

/** Writes crop's ends and fades unless the region group is locked; a loop outside the new range is dropped. Returns true if it dropped one. */
bool applyCrop (engine::Zone&, const CropResult&, std::uint32_t lockedGroups);

/** A header loop sets the zone's loop unless the loop group is locked. */
void applyHeaderLoop (engine::Zone&, const HeaderData&, std::uint32_t lockedGroups);

} // namespace agate::analysis
