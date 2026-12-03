#pragma once

#include "formats/AgateDocument.h"

#include <juce_core/juce_core.h>

// The session's `Instrument` child (NOTES.md, Host session state; PLAN.md Settled 15): the `.agate`
// text and the path of the document it was last loaded from or saved to, as two properties. The
// processor copies them in and out of its state tree; nothing here touches the tree, so src/formats
// stays free of juce_data_structures. Message or background thread.

namespace agate::formats::session
{

/** The `Instrument` child's properties: frozen, sessions depend on them (../plugin/NOTES.md, State). */
inline constexpr const char* documentProperty = "document";
inline constexpr const char* documentPathProperty = "documentPath";

struct Stored
{
    juce::String document;                  // the `.agate` text
    juce::String documentPath;              // native absolute path; empty for an instrument never saved
};

/** What to put in the child. The parameters' truth in a session is their PARAM children; `globals` is written for files and presets. */
Stored store (const engine::Instrument&, const juce::File& documentFile);

struct Restored
{
    bool empty = true;                      // no document: an M0 session, or a new instance
    DocumentRead read;                      // when not empty; read.result failed: keep the child's text as it is
    juce::File documentFile;                // the base for relative sample paths; none if never saved
};

/**
    Parses the child's two properties. A session restores the parameters from its PARAM children, so
    the caller ignores read.instrument.globals; a refused document (damaged, or from a newer Agate)
    leaves the caller's current instrument and the child's text untouched (NOTES.md, Restore).
*/
Restored restore (const juce::String& document, const juce::String& documentPath);

} // namespace agate::formats::session
