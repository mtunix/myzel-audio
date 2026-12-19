#pragma once

#include "formats/AgateDocument.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

// SFZ export (NOTES.md, Export, SFZ): one .sfz beside the samples, written from the instrument; what
// SFZ cannot hold is listed in a report shown before the file is written. Message or background
// thread.

namespace agate::formats
{

struct SfzExportOptions
{
    /** Where a sample's audio is; empty: its absolute path, else its path relative to the .sfz. */
    std::function<juce::File (const engine::SampleRef&)> sampleFile;

    /**
        Copy the samples into `<Name> Samples/` beside the .sfz and point `default_path` there. A
        sample inside a container (a zip entry, a SoundFont's sample) is always written there as a
        WAV, collecting or not: SFZ names plain files only.
    */
    bool collectSamples = false;
};

struct SfzExport
{
    std::string text;                                       // UTF-8, `\n` line ends
    std::vector<ReportItem> report;                         // what the file does not carry, grouped by what
    std::vector<std::pair<juce::File, juce::File>> copies;  // collect: from, to
    std::vector<std::pair<engine::SampleRef, juce::File>> decodes;  // a sample inside a zip or a bank: written as a WAV here
};

/** The SFZ text for the instrument as it would be written to `sfzFile` (paths are relative to its folder). */
SfzExport exportSfz (const engine::Instrument&, const juce::File& sfzFile, const SfzExportOptions& = {});

/** Writes the .sfz (through a temporary file), decodes container samples to WAV and, when collecting, copies the others; the report as exportSfz's. */
juce::Result writeSfz (const engine::Instrument&, const juce::File& sfzFile, const SfzExportOptions& = {},
                       std::vector<ReportItem>* report = nullptr);

} // namespace agate::formats
