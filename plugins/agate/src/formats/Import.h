#pragma once

#include "formats/AgateDocument.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

// The one way in for every instrument Agate opens (NOTES.md, Import, *The entry point*): the format
// told by the file's content where its head says (a zip's directory, RIFF `sfbk`, JSON, XML), else by
// its extension, then that format's importer. The processor's load, the presets, the browser (its
// Load and its instrument preview) and drops all go through here. Background thread for the import;
// the sniff and the list read only a file's head or a zip's directory.

namespace agate::formats
{

enum class InstrumentFormat
{
    agate,
    agatepack,
    sfz,
    soundFont,              // SF2 and SF3
    decentPreset,           // .dspreset
    decentLibrary,          // .dslibrary
    multisample             // a .multisample zip, or a folder holding multisample.xml
};

/** By extension only, either case; nullopt for anything else. No file is opened. */
std::optional<InstrumentFormat> instrumentFormatOfName (const juce::String& fileName) noexcept;

/**
    The format a file holds: its content decides where its head is unambiguous (an `.sfz` that is a
    SoundFont opens as one), else its extension. Reads at most 4 KiB of the head and, for a zip, its
    central directory. Nullopt for audio files, folders without multisample.xml and anything else.
*/
std::optional<InstrumentFormat> sniffInstrumentFormat (const juce::File&);

/** One instrument inside a file, as listInstruments names it. */
struct InstrumentChoice
{
    juce::String item;                      // what importInstrument takes: an SF2 preset index, a library's or pack's entry
    juce::String name;                      // SF2: `bank:program Name`
};

struct InstrumentList
{
    juce::Result result = juce::Result::ok();
    std::optional<InstrumentFormat> format;
    std::vector<InstrumentChoice> instruments;  // one with an empty item for a file that holds one instrument
};

/** The instruments a file holds: an SF2 bank's presets (by bank, then program), a library's presets, a pack's documents. */
InstrumentList listInstruments (const juce::File&);

/**
    Reads one instrument of any format Agate opens into the engine's data with its load report.
    `item` picks one of listInstruments' choices; empty takes the first. The samples are referred to
    where they are (beside the file, inside its zip or its bank), never copied. Refuses a file of no
    format Agate reads.
*/
DocumentRead importInstrument (const juce::File&, const juce::String& item = {});

} // namespace agate::formats
