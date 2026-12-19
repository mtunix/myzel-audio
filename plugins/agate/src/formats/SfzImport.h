#pragma once

#include "formats/AgateDocument.h"
#include "formats/SfzParser.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

// SFZ import (NOTES.md, Import, SFZ): the text layer's regions mapped onto the instrument data, every
// opcode either mapped or listed in the load report once per kind with its count. Background thread;
// reads the .sfz, its includes and the samples' headers, never the audio.

namespace agate::formats
{

/** What the importer reads from a sample file's header: its length, rate and the root and loop a format may leave to the file. */
struct SfzSampleHeader
{
    engine::SampleInfo info;
    std::optional<int> unityNote;                               // smpl or inst MidiUnityNote, 0…127
    std::optional<std::pair<std::int64_t, std::int64_t>> loop;  // the first loop, [start, end)
};

struct SfzImportOptions
{
    /** Reads `#include` files; empty: files on disk, each at most 64 MiB. */
    sfz::FileReader includeReader;

    /** Reads a sample's header; nullopt when the file is missing. Empty: JUCE's readers on disk. */
    std::function<std::optional<SfzSampleHeader> (const juce::File&)> sampleReader;

    /** Fingerprints the samples that exist (two reads of 64 KiB each); off for mapping tests and the cost row. */
    bool fingerprints = true;

    sfz::Limits limits;
};

/** Imports a .sfz file. The report's format is "sfz"; meta.importedFrom records the file and its fingerprint. */
DocumentRead importSfz (const juce::File& sfzFile, const SfzImportOptions& = {});

/** Imports SFZ text as if read from `sfzFile` (its folder resolves includes and samples). */
DocumentRead importSfzText (std::string_view text, const juce::File& sfzFile, const SfzImportOptions& = {});

/** The default sample reader: JUCE's WAV, AIFF, FLAC and Ogg readers; smpl/inst unity note and first loop (end inclusive in the file). */
std::optional<SfzSampleHeader> readSfzSampleHeader (const juce::File&);

/** The CC values the file's `set_ccN` asks for (extensions `sfz.setCc`), as 0…1: the processor applies them to the engine's CC state at load. */
std::vector<std::pair<int, float>> sfzInitialCcValues (const engine::Instrument&);

/** The resonance conversion shared with the exporter: SFZ dB above the Butterworth peak ↔ the engine's 0…1 (20·log10 (20/0.7071) = 29.03 dB at 1). */
inline constexpr float sfzResonanceDbAtFull = 29.0309f;

/** When a sample's rate is unknown, loop crossfades in seconds convert at this rate (reported). */
inline constexpr double sfzAssumedRate = 48000.0;

} // namespace agate::formats
