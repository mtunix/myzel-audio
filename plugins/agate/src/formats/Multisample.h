#pragma once

#include "formats/AgateDocument.h"
#include "formats/SampleFiles.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <vector>

// Bitwig's `.multisample` (NOTES.md, Import: Bitwig `.multisample`; Export: Bitwig `.multisample`):
// a stored zip, or a folder, with `multisample.xml` at its root. Import maps every attribute of the
// format's XSD and reports what Agate cannot play; samples are read in place from the zip (the
// sample's container is the archive). Export writes a stored zip with Agate's writer, the samples as
// WAV, and reports what the format cannot hold. Background thread, never the audio thread.

namespace agate::formats::multisample
{

inline constexpr const char* xmlEntry = "multisample.xml";

/** The XML is a few kB in practice; larger is refused as damaged. */
inline constexpr std::int64_t maxXmlBytes = 16 * 1024 * 1024;

struct Import
{
    juce::Result result = juce::Result::ok();   // failed: not a .multisample, or damaged
    engine::Instrument instrument;              // handles assigned, validated
    LoadReport report;
};

/** A `.multisample` file (a zip) or a folder holding `multisample.xml`. */
Import importFile (const juce::File&);

/**
    A `.multisample` zip from any seekable stream (a file, or bytes in memory for the fuzz tests).
    `archiveFile` is where the zip lives: the samples' container and the base of their paths; its
    fingerprint is taken from the stream.
*/
Import importArchive (juce::InputStream&, const juce::File& archiveFile);

//==============================================================================
struct Export
{
    juce::Result result = juce::Result::ok();
    std::vector<ReportItem> items;              // what the format cannot hold, and the conversions made
};

/**
    Opens a sample's audio for export when the built-in opener cannot (a SoundFont sample): the
    integrator passes the stream area's decoder. Nullptr: the sample is left out and reported.
*/
using SampleDecoder = std::function<std::unique_ptr<juce::AudioFormatReader> (const engine::SampleRef&, const SampleLocation&)>;

/**
    What an export would lose or convert, without reading or writing a file: shown before the
    export runs (NOTES.md, Export). Grouped by `what`, counted.
*/
std::vector<ReportItem> exportLosses (const engine::Instrument&);

/**
    Writes the instrument as a `.multisample` zip. `locations` (locateSamples) say where each sample
    is; a sample without a found location is tried at its absolute path. WAV files and WAV entries are
    copied byte for byte; FLAC, AIFF and Ogg are converted to WAV at their own bit depth (Ogg and
    float sources to 32-bit float). The result's items are exportLosses() plus the conversions and
    the samples left out.
*/
Export exportFile (const engine::Instrument&, const std::vector<SampleLocation>& locations, const juce::File& destination,
                   const SampleDecoder& decoder = {});

} // namespace agate::formats::multisample
