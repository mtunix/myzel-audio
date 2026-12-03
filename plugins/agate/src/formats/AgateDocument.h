#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// The `.agate` document (NOTES.md, `.agate`: the instrument document, schema v1): JSON text to and
// from the instrument data, with the load report every reader returns (NOTES.md, Import). Message or
// background thread, never the audio thread. The instrument area implements it (INTERFACES.md).

namespace agate::formats
{

inline constexpr int documentVersion = 1;
inline constexpr int minReaderVersion = 1;

/** Larger documents are refused as damaged (NOTES.md, `.agate`). */
inline constexpr std::size_t maxDocumentBytes = 64 * 1024 * 1024;

struct ReportItem
{
    enum class Severity { info, approximated, unsupported, error };

    Severity severity = Severity::info;
    juce::String code;                      // stable, for tests
    juce::String what;                      // the key, opcode, generator or element
    juce::String where;                     // a file and line, or a JSON path
    int count = 1;                          // items of the same `what` are grouped
    juce::String message;
};

struct LoadReport
{
    juce::String format;                    // "agate", "sfz", …
    juce::String file;
    int groups = 0, zones = 0;
    std::vector<ReportItem> items;

    /** The item with this code and `what`, or nullptr. */
    const ReportItem* find (const juce::String& code, const juce::String& what = {}) const noexcept
    {
        for (const auto& item : items)
            if (item.code == code && (what.isEmpty() || item.what == what))
                return &item;
        return nullptr;
    }
};

struct DocumentRead
{
    juce::Result result = juce::Result::ok();   // failed: the document was refused (not JSON, not "agate", too new)
    engine::Instrument instrument;              // run-time handles assigned
    LoadReport report;
};

/**
    Parses a document; unknown keys and enumeration values are kept, out-of-range numbers clamped
    and reported, the relations between fields repaired (engine::validate) (NOTES.md,
    Compatibility). Refuses text that is not JSON, nested deeper than 64, larger than
    maxDocumentBytes, not `"format": "agate"`, or needing a newer reader.
*/
DocumentRead readDocument (const juce::String& json);

/** The same over UTF-8 bytes (a BOM is skipped); never reads outside [data, data + size). */
DocumentRead readDocument (const void* data, std::size_t size);

/** Reads a file; report.file is its path. */
DocumentRead readDocumentFile (const juce::File&);

/** The document's text: deterministic, so save → load → save is byte-identical (Gate 10). */
juce::String writeDocument (const engine::Instrument&);

/** The text as UTF-8 bytes, what a file holds. */
std::string writeDocumentUtf8 (const engine::Instrument&);

/** Sets meta's generator to this build (Agate and AGATE_VERSION_STRING); the processor calls it before every save. */
void stampGenerator (engine::Instrument&);

/** Writes the document to a file through a temporary file, so a failed save leaves the old file. */
juce::Result writeDocumentFile (const engine::Instrument&, const juce::File&);

//==============================================================================
/** The `globals` keys: the instrument's host parameter IDs (all but Quality), in the parameters' order. */
const juce::StringArray& globalIds();

/** A host parameter's value in `globals`, in the parameter's own unit (polyMode: the choice index); nullopt for any other ID. */
std::optional<float> globalValue (const engine::Globals&, const juce::String& parameterId);

/** Sets one; false for an ID that is not an instrument parameter. polyMode takes the choice index, rounded. */
bool setGlobalValue (engine::Globals&, const juce::String& parameterId, float value);

} // namespace agate::formats
