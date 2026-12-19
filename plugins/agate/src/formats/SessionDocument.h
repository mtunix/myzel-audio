#pragma once

#include "formats/AgateDocument.h"

#include "formats/SampleFiles.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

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

//==============================================================================
// Embed samples in the session (NOTES.md, Host session state): the state becomes a stored zip of
// `session.xml` (the plain blob, unchanged), `manifest.json` and each sample file once as
// `samples/<xxh64>-<file name>`. Restoring writes each sample to embeddedFolder() once per
// fingerprint, where locateSamples() finds it; the document's own paths stay as they were.

inline constexpr const char* stateXmlEntry = "session.xml";
inline constexpr const char* stateManifestEntry = "manifest.json";
inline constexpr int stateManifestVersion = 1;

/** `<user cache>/Myzel Audio/Agate/embedded/` (zip::cacheRoot()). */
juce::File embeddedFolder();

/** The embedded form starts `PK\3\4`, which no binary XML blob does. */
bool isEmbeddedState (const void* data, std::size_t size) noexcept;

/** Whether a document text asks for embedding, without parsing it unless it may. */
bool wantsEmbedding (const juce::String& document);

/** The samples of a document as the embedding writes them: each found sample's file. */
struct EmbeddedSample
{
    juce::String id;
    juce::File file;
    engine::Fingerprint fingerprint;
};

/** One entry per found sample of `locations`; missing and changed samples are never embedded, each listed in `items` as notEmbedded. */
std::vector<EmbeddedSample> embeddedSamplesOf (const std::vector<SampleLocation>& locations, std::vector<ReportItem>* items = nullptr);

/**
    Writes the embedded form. Keeps the sample files' bytes and CRCs between calls (rebuilt when the
    set of files changes), so a save costs one copy of the samples plus the document. Thread-safe;
    any thread but the audio thread.
*/
class Embedder
{
public:
    /** `items` gets the samples left out (unreadable, or changed on disk since they were located). */
    juce::Result write (const juce::MemoryBlock& stateXml, const std::vector<EmbeddedSample>&, juce::MemoryBlock& destination,
                        std::vector<ReportItem>& items);

    /** The bytes held for the next save. */
    std::int64_t heldBytes() const;
    void clear();

private:
    struct Held
    {
        std::shared_ptr<const juce::MemoryBlock> bytes;
        std::uint32_t crc = 0;
        std::int64_t size = 0;
        juce::Time modified;
    };

    mutable std::mutex lock;
    std::map<juce::String, Held> held;      // by entry name
};

struct StateRead
{
    juce::Result result = juce::Result::ok();   // failed: the blob is damaged; nothing may be applied
    juce::MemoryBlock stateXml;                 // `session.xml`, for sessionState::read
    std::vector<ReportItem> items;              // samples not restored (damaged entry, no room on disk)
    int samplesRestored = 0;                    // written to the cache now, or already there
};

/**
    Reads the embedded form: refuses it whole when its directory, `session.xml` or the manifest is
    damaged; a sample entry that fails its CRC or fingerprint is left out and reported (its zones
    load silent and marked unless the original is found). Writes the samples to embeddedFolder().
*/
StateRead readEmbedded (const void* data, std::size_t size);

} // namespace agate::formats::session
