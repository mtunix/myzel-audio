#pragma once

#include "formats/AgateDocument.h"
#include "formats/SampleFiles.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

// Finding moved samples (NOTES.md, Relink, steps 1c to 5): the prefix remaps and relink folders the
// user's settings remember, the search of chosen folders by name, size and fingerprint, the remap
// learnt from each file found, and the *changed* offers the user decides on. One answer fixes every
// zone, since zones refer to the sample table. The search lists each folder once (names and sizes,
// no file opened) and hashes only candidates of the right size. Background thread for the search,
// cancellable; its outcome is applied on the message thread by the caller.

namespace agate::formats::relink
{

/** A moved folder: an absolute path starting with `from` is tried with `to` in its place. Native paths, each ending in a separator. */
struct PrefixRemap
{
    juce::String from, to;
    bool operator== (const PrefixRemap&) const = default;
};

/** What relinking remembers between sessions, in the user's settings, never the session or the document. */
struct Memory
{
    static constexpr int maxRemaps = 64, maxFolders = 64;

    std::vector<PrefixRemap> remaps;        // newest first
    juce::StringArray folders;              // newest first

    void learn (const PrefixRemap&);
    void addFolder (const juce::File&);

    std::string toJson() const;
    static Memory fromJson (const std::string&);
    bool operator== (const Memory&) const = default;
};

/** `<user app data>/Myzel Audio/Agate/Relink.json`, unless a test pointed it elsewhere. */
juce::File memoryFile();
void setMemoryFile (const juce::File&);     // an empty File restores the default

/** The user's memory, read once per process and kept in step with saveMemory(). Any thread but the audio thread. */
Memory loadMemory();
juce::Result saveMemory (const Memory&);

/** Remembers a finished search: its learnt remaps and the folders it searched. */
juce::Result remember (const std::vector<PrefixRemap>& learnt, const juce::Array<juce::File>& searchedFolders);

/** The places locateSamples() tries after the document's own paths: the memory's remaps and folders, and the embedded-sample cache. */
SearchPlaces userPlaces();

/** `path` begins with `prefix`, letter case ignored where the file system ignores it (Windows, macOS), as learnRemap compares folders. */
bool pathStartsWith (const juce::String& path, const juce::String& prefix);

//==============================================================================
/** `path` with the remap applied; empty when it does not start with `from`. */
juce::String applyRemap (const juce::String& absolutePath, const PrefixRemap&);

/**
    The remap one found file teaches (NOTES.md, Relink 4): the longest common run of trailing folder
    names of the old and the new path is kept, the folders before it are swapped. Nullopt when the
    two folders are the same.
*/
std::optional<PrefixRemap> learnRemap (const juce::String& oldAbsolutePath, const juce::File& found);

//==============================================================================
struct Listing
{
    struct Item
    {
        juce::File file;
        juce::String lowerName;             // the file name, lower case
        std::int64_t size = 0;
    };

    std::vector<Item> items;
    bool cancelled = false;
    double seconds = 0.0;
};

/** How far a search has come, for a dialog's progress; written by the search's thread, read by any. */
struct Progress
{
    std::atomic<int> listed { 0 };          // files listed so far
    std::atomic<int> toCheck { 0 };         // samples the listing is searched for, once listed
    std::atomic<int> checked { 0 };

    /** 0 … 1: a tenth for the listing, the rest by samples checked. */
    float fraction() const noexcept;
};

/** Every file under the folders, recursively: names and sizes, no file opened. */
Listing list (const juce::Array<juce::File>& folders, const std::atomic<bool>* cancel = nullptr, Progress* = nullptr);

/** A file named like a missing sample but with another size or content: shown as *changed*, never taken silently (Relink 5). */
struct Offer
{
    juce::String sampleId;
    juce::File file;
    engine::Fingerprint fingerprint;
};

struct Outcome
{
    std::vector<SampleLocation> locations;  // every sample of the table, updated
    std::vector<Offer> changed;
    std::vector<PrefixRemap> learnt;
    LoadReport report;                      // `renamed` (found under another name), `changedFile`, `notFound`
    int found = 0, stillMissing = 0;
    bool cancelled = false;
    double listingSeconds = 0.0;
};

/**
    Steps 2 to 4 for every sample that is missing or changed in `current`: the memory's remaps and
    those learnt on the way first, then the listing of `folders`: same name and size, then same
    size under any name (a renamed file), each accepted only on a matching XXH64; a sample saved
    without a fingerprint takes the first file of its name. Same name with another size or hash is
    offered, never taken.
*/
Outcome search (const engine::Instrument&, const std::vector<SampleLocation>& current, const juce::Array<juce::File>& folders,
                const Memory&, const std::atomic<bool>* cancel = nullptr, Progress* = nullptr);

/** The user accepted an offer: the sample is found there, its new fingerprint saved with the next save (Relink 5). */
void acceptChanged (std::vector<SampleLocation>&, const Offer&);

//==============================================================================
/** A search on its own thread. `done` runs on that thread; the caller posts it to the message thread. */
class Job
{
public:
    Job();
    ~Job();

    void start (engine::Instrument, std::vector<SampleLocation> current, juce::Array<juce::File> folders, Memory,
                std::function<void (Outcome)> done, std::shared_ptr<Progress> = {});

    /** Asks the search to stop; done() still runs, with `cancelled` set. */
    void cancel();

    /** Cancels and waits for the thread. */
    void stop();

    bool isRunning() const;

private:
    class Runner;
    std::unique_ptr<Runner> runner;
};

} // namespace agate::formats::relink
