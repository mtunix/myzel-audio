#pragma once

#include "formats/BrowserFiles.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

// The browser's listing (NOTES.md, Browser back end): a folder's entries, or a search over the
// places, walked on a background thread with juce::RangedDirectoryIterator (names, sizes, kinds and
// dates only, no file opened) and handed to the message thread in batches of at most 256, which
// it takes one per frame. Files of a kind Agate does not open, and hidden files, are not listed.

namespace agate::formats::browser
{

class Listing
{
public:
    static constexpr int maxBatch = 256;

    /** A search stops after this many matches and says so (truncated()). */
    static constexpr int maxSearchResults = 10000;

    Listing();
    ~Listing();

    /** Message thread: a folder's own files and subfolders, replacing whatever ran before. Returns its generation. */
    std::uint64_t list (const juce::File& folder);

    /**
        Message thread: every file under `roots` (recursively; symbolic links followed without
        cycles) that matches the query, replacing whatever ran before. `knownRoots` maps full paths
        to root keys the header reads found, for the key words.
    */
    std::uint64_t search (std::vector<juce::File> roots, Query, bool middleCIsC3 = true, std::map<juce::String, int> knownRoots = {});

    /** Message thread: stops the walk; nothing more arrives for it. */
    void cancel();

    /** Message thread: the next batch of the current walk (at most maxBatch, in listOrder), empty when none is waiting. */
    std::vector<Entry> takeBatch();

    /** The current walk has ended and every batch was taken. */
    bool finished() const;

    /** A search stopped at maxSearchResults. */
    bool truncated() const noexcept { return wasTruncated.load (std::memory_order_relaxed); }

    std::uint64_t generation() const noexcept { return current.load (std::memory_order_relaxed); }

    /** Folders first, then names in natural order (2 before 10), case ignored: the order the list shows. Entries
        the listing made compare their orderKey, the others their names (String::compareNatural). */
    static bool listOrder (const Entry&, const Entry&);

private:
    struct Job
    {
        std::uint64_t generation = 0;
        bool searching = false;
        std::vector<juce::File> roots;
        Query query;
        bool middleCIsC3 = true;
        std::map<juce::String, int> knownRoots;
    };

    struct Batch
    {
        std::uint64_t generation = 0;
        std::vector<Entry> entries;
    };

    class Worker;

    std::uint64_t start (Job);
    void run (const Job&);
    bool stale (std::uint64_t g) const noexcept { return current.load (std::memory_order_relaxed) != g; }
    void push (std::uint64_t g, std::vector<Entry>&);

    std::atomic<std::uint64_t> current { 0 };
    std::atomic<std::uint64_t> walked { 0 };       // the generation whose walk ended
    std::atomic<bool> wasTruncated { false };

    mutable std::mutex lock;
    std::deque<Batch> batches;
    Job pending;
    bool hasPending = false;

    std::unique_ptr<Worker> worker;
};

} // namespace agate::formats::browser
