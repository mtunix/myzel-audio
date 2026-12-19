#pragma once

#include "dsp/build/Operation.h"

#include <cstdint>
#include <memory>
#include <vector>

// Analysis on zones that already exist (NOTES.md, Zone analysis; ../analysis/NOTES.md, Where the root
// key comes from, Auto-loop, Crop and fades, Normalise): the inspector's and the Map menu's Find root
// key, Auto-loop (the next candidate on repeat), Crop and Normalise. One job per zone, one edit when
// the last has reported, and a field group the user edited meanwhile is left as the user set it.
// Message thread.

namespace agate::build
{

enum class ZoneJob
{
    rootKey,            // root and fine tune from the user-set order of sources (header, name, analysis)
    autoLoop,           // the next ranked loop candidate after the one the zone loops on now
    crop,               // the file's audible part, 1 ms fades
    normalise           // the zone's region to the target loudness
};

struct ZoneJobSettings
{
    bool keepStackBalance = false;          // Normalise: one gain per stack (a key range in one group), set by its loudest zone
};

/** The analysis::FieldGroup bits of `now` that differ from `atSubmission`: what the user changed while a job ran. */
std::uint32_t editedGroups (const engine::Zone& atSubmission, const engine::Zone& now) noexcept;

/** Index of the candidate after the one the zone loops on now (start and end equal), wrapping; 0 when it loops on none. */
std::size_t nextLoopCandidate (const engine::Zone&, const analysis::LoopResult&) noexcept;

/**
    Starts `job` on the zones; zones that are missing or whose file is missing are skipped with a note,
    none left fails it. With `after` running, the job waits for it: a second Auto-loop on the same zone
    then sees the first one's loop and takes the next candidate.
*/
std::shared_ptr<Operation> startZoneAnalysis (Context&, const std::vector<juce::String>& zoneIds, ZoneJob, const ZoneJobSettings& = {},
                                              std::shared_ptr<Operation> after = {});

/** Where Crop to new file writes: `<instrument name> Cropped/<zone name> <zone id>.wav` beside the document, else under ~/Music/Agate. */
juce::File croppedFileFor (const juce::File& documentFile, const engine::Zone&);

/**
    Crop to new file: the zone's [start, end) with its fades baked in, written as a new WAV beside the
    instrument on the io thread (../analysis/Crop.h, writeCroppedFile); the zone then plays it from 0
    with no fades, its loop shifted. The source file is never changed. A zone whose region, loop or
    root changed meanwhile fails: the file is stale.
*/
std::shared_ptr<Operation> startCropToFile (Context&, const juce::String& zoneId);

} // namespace agate::build
