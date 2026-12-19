#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <utility>
#include <vector>

// Where each sample of the table is on disk (NOTES.md, Relink, step 1; the search of steps 2 to 5 is
// Relink.h): the path relative to the document's folder, the absolute path, the absolute path through
// each remembered prefix remap, the path relative to each remembered relink folder, then the
// embedded-sample cache (Host session state), each taken only if its size and XXH64 match. A sample that does not resolve leaves its zones silent and marked,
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

/** The places tried after the document's own paths (Relink 1c, 1d; the embedded cache). */
struct SearchPlaces
{
    std::vector<std::pair<juce::String, juce::String>> remaps;     // (from, to) native path prefixes, tried in order
    juce::Array<juce::File> folders;
    juce::File embedded;                    // files named `<xxh64>-<name>`; none: not tried
};

/** One entry per sample, in table order, over the user's places (relink::userPlaces()). `documentFile` may be none: then only absolute paths and the places resolve. */
std::vector<SampleLocation> locateSamples (const engine::Instrument&, const juce::File& documentFile);

/** The same over given places (tests, and the relink search's own first pass). */
std::vector<SampleLocation> locateSamples (const engine::Instrument&, const juce::File& documentFile, const SearchPlaces&);

/**
    The sample's location for an exporter (`.agatepack`, `.multisample`, SFZ with collected samples):
    its location, the file's fingerprint read again; when no location names it, its absolute path if
    that file's fingerprint matches the document's. A changed file is never exported silently (Gate
    11 d): it comes back with status `changed`, and a sample with no usable file as `missing`.
*/
SampleLocation exportLocationOf (const engine::SampleRef&, const std::vector<SampleLocation>&);

/** Marks every zone whose sample is missing or changed (or whose sample ID dangles); clears the mark on the others. */
void markMissingZones (engine::Instrument&, const std::vector<SampleLocation>&);

/**
    Before a save to `documentFile`: each found sample's `path` becomes relative to the document's
    folder (`/`-separated) and `absolutePath` the file's, and its fingerprint is refreshed (a
    *changed* sample the user accepted is passed as found). Samples not found keep their references.
*/
void rebaseSamplePaths (engine::Instrument&, const std::vector<SampleLocation>&, const juce::File& documentFile);

} // namespace agate::formats
