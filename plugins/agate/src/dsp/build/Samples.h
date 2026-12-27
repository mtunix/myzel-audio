#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

// Audio files into the sample table (NOTES.md, Samples): what a file is, and the reference zones use.

namespace agate::build
{

/** One audio file as a drop sees it before analysis. */
struct ProbedFile
{
    juce::File file;
    bool ok = false;
    juce::String why;                       // not ok: why it was skipped, for the user
    engine::Fingerprint fingerprint;
    engine::SampleInfo info;
};

/** Background thread: the fingerprint and the header (frames, rate, channels, bits, format) through JUCE's readers. */
ProbedFile probeFile (const juce::File&);

/**
    The sample table's entry for the file, adding one when the table has none with the same file and
    fingerprint; returns its ID. A new entry's path is relative to the document's folder when there is
    a document, its absolute path always set (../../formats/SampleFiles.h rebases both on save).
*/
juce::String addSample (engine::Instrument&, const ProbedFile&, const juce::File& documentFile, juce::Random&);

/** The analysis request's sample: the path and fingerprint the job reads and keys its cache by. */
engine::SampleRef requestSample (const ProbedFile&);

/** Drops the table's entries no zone refers to and no Quick stash keeps (NOTES.md, Quick). */
void dropUnusedSamples (engine::Instrument&);

inline constexpr int maxFolderFiles = 2048;

/**
    Background thread: a dropped folder's audio files (every format JUCE reads here), its subfolders
    included, hidden ones not, in natural order of their path below the folder; at most maxFolderFiles.
*/
std::vector<juce::File> audioFilesIn (const juce::File& folder, bool* truncated = nullptr);

/** The audio's own file name, which roots and tempos are read from: a sample inside a container goes by its name in there. */
juce::String audioName (const engine::SampleRef&, const juce::File&);

/** A file's name without its extension: the zone, group and slice names. */
juce::String displayName (const juce::File&);

} // namespace agate::build
