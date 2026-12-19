#pragma once

#include "formats/AgateDocument.h"
#include "formats/SampleFiles.h"

#include <juce_core/juce_core.h>

#include <vector>

// `.agatepack` (NOTES.md, `.agatepack`): a stored zip with `manifest.json` first, one or more `.agate`
// documents at its root whose sample paths are relative to the pack's root, the samples under
// `Samples/` with their original bytes and names, and optional `Licences/`. A pack is read in place:
// its documents load with every sample pointing into the pack (a zip container), and the loader
// streams the stored entries without unpacking. Background thread, never the audio thread.

namespace agate::formats::pack
{

inline constexpr const char* manifestEntry = "manifest.json";
inline constexpr const char* samplesFolder = "Samples/";
inline constexpr const char* licencesFolder = "Licences/";
inline constexpr int manifestVersion = 1;

struct Contents
{
    juce::Result result = juce::Result::ok();  // failed: not a pack, damaged, or from a newer Agate
    juce::StringArray instruments;              // the documents' entry names, in the manifest's order
    int version = 0;
    LoadReport report;
};

/** Reads and checks a pack's directory and manifest. */
Contents readContents (const juce::File& pack);
Contents readContents (juce::InputStream&);

/**
    One instrument of a pack. Each sample whose `path` names an entry of the pack becomes a zip
    container sample: `path` the pack's file name, `absolutePath` the pack, the fingerprint the pack's
    (NOTES.md, Fingerprint: inside a container, the container's). A SoundFont inside the pack is
    extracted once to the cache (a container inside a container is not read in place).
*/
DocumentRead readInstrument (const juce::File& pack, const juce::String& documentEntry);
DocumentRead readInstrument (juce::InputStream&, const juce::File& pack, const juce::String& documentEntry);

//==============================================================================
struct Member
{
    engine::Instrument instrument;
    std::vector<SampleLocation> locations;      // where each sample is now (locateSamples)
};

struct Written
{
    juce::Result result = juce::Result::ok();
    std::vector<ReportItem> items;              // samples left out (not found), names changed for a clash
};

/**
    Writes a pack of one or more instruments sharing one sample set: each file once under `Samples/`
    with its own name (a clash gets " (2)"), an entry of another archive copied out as a file, each
    document's paths rewritten to the pack-relative ones and its fingerprints kept (those of the
    files as packed). Refused before anything is written above 4 GiB or 65,534 entries
    (zip::maxArchiveBytes, zip::maxEntries: save as a folder instead). `licences` go under `Licences/`.
*/
Written write (const std::vector<Member>&, const juce::File& destination, const juce::Array<juce::File>& licences = {});

/** Copies every entry of a pack into a folder: the documents there keep working, beside their samples. */
juce::Result unpack (const juce::File& pack, const juce::File& folder);

} // namespace agate::formats::pack
