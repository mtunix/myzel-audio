#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <vector>

// Where each sample of the table is on disk (NOTES.md, Relink, steps 1a and 1b; the search of steps
// 1c to 5 is M3's): the path relative to the document's folder, then the absolute path, each taken
// only if its size and XXH64 match. A sample that does not resolve leaves its zones silent and marked,
// and the document keeps its references, so a re-save loses nothing. Background thread: each
// candidate costs two reads of at most 64 KiB.

namespace agate::formats
{

enum class SampleStatus
{
    found,          // a candidate matched (or the document had no fingerprint and the file exists)
    changed,        // a file is where the document says, with another fingerprint: never used silently
    missing         // no candidate exists, or the sample's ID is not in the table
};

struct SampleLocation
{
    juce::String sampleId;
    SampleStatus status = SampleStatus::missing;
    juce::File file;                        // found: the file to play; changed: the file that differs
    engine::Fingerprint fingerprint;        // the fingerprint read from `file`
};

/** One entry per sample, in table order. `documentFile` may be none: then only absolute paths resolve. */
std::vector<SampleLocation> locateSamples (const engine::Instrument&, const juce::File& documentFile);

/** Marks every zone whose sample is missing or changed (or whose sample ID dangles); clears the mark on the others. */
void markMissingZones (engine::Instrument&, const std::vector<SampleLocation>&);

/**
    Before a save to `documentFile`: each found sample's `path` becomes relative to the document's
    folder (`/`-separated) and `absolutePath` the file's, and its fingerprint is refreshed (a
    *changed* sample the user accepted is passed as found). Samples not found keep their references.
*/
void rebaseSamplePaths (engine::Instrument&, const std::vector<SampleLocation>&, const juce::File& documentFile);

} // namespace agate::formats
