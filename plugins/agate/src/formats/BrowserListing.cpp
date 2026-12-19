#include "formats/BrowserListing.h"

#include <algorithm>

namespace agate::formats::browser
{

class Listing::Worker final : public juce::Thread
{
public:
    explicit Worker (Listing& l) : juce::Thread ("Agate browser listing"), owner (l) {}

    void run() override
    {
        while (! threadShouldExit())
        {
            Job job;
            {
                const std::lock_guard<std::mutex> guard (owner.lock);
                if (owner.hasPending)
                {
                    job = std::move (owner.pending);
                    owner.hasPending = false;
                }
            }

            if (job.generation == 0)
            {
                wake.wait (-1);
                continue;
            }

            owner.run (job);
        }
    }

    juce::WaitableEvent wake;

private:
    Listing& owner;
};

Listing::Listing() : worker (std::make_unique<Worker> (*this))
{
    worker->startThread (juce::Thread::Priority::background);
}

Listing::~Listing()
{
    current.fetch_add (1);
    worker->signalThreadShouldExit();
    worker->wake.signal();
    worker->stopThread (10000);
}

std::uint64_t Listing::list (const juce::File& folder)
{
    Job job;
    job.roots = { folder };
    return start (std::move (job));
}

std::uint64_t Listing::search (std::vector<juce::File> roots, Query query, bool middleCIsC3, std::map<juce::String, int> knownRoots)
{
    Job job;
    job.searching = true;
    job.roots = std::move (roots);
    job.query = std::move (query);
    job.middleCIsC3 = middleCIsC3;
    job.knownRoots = std::move (knownRoots);
    return start (std::move (job));
}

std::uint64_t Listing::start (Job job)
{
    const auto g = current.fetch_add (1) + 1;
    job.generation = g;
    wasTruncated.store (false);
    {
        const std::lock_guard<std::mutex> guard (lock);
        batches.clear();
        pending = std::move (job);
        hasPending = true;
    }
    worker->wake.signal();
    return g;
}

void Listing::cancel()
{
    const auto g = current.fetch_add (1) + 1;
    walked.store (g);
    const std::lock_guard<std::mutex> guard (lock);
    batches.clear();
    hasPending = false;
}

std::vector<Entry> Listing::takeBatch()
{
    const std::lock_guard<std::mutex> guard (lock);
    while (! batches.empty())
    {
        auto b = std::move (batches.front());
        batches.pop_front();
        if (! stale (b.generation))
            return std::move (b.entries);
    }
    return {};
}

bool Listing::finished() const
{
    const auto g = current.load();
    if (walked.load() != g)
        return false;
    const std::lock_guard<std::mutex> guard (lock);
    return batches.empty();
}

void Listing::push (std::uint64_t g, std::vector<Entry>& entries)
{
    if (entries.empty())
        return;

    // Sorted here, so the message thread only merges.
    std::sort (entries.begin(), entries.end(), listOrder);

    const std::lock_guard<std::mutex> guard (lock);
    if (! stale (g))
        batches.push_back ({ g, std::move (entries) });
    entries.clear();
    entries.reserve ((size_t) maxBatch);
}

void Listing::run (const Job& job)
{
    const auto g = job.generation;
    std::vector<Entry> entries;
    entries.reserve ((size_t) maxBatch);
    int found = 0;

    const auto what = juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles;

    for (const auto& root : job.roots)
    {
        if (stale (g))
            return;
        if (! root.isDirectory())
            continue;

        for (const auto& d : juce::RangedDirectoryIterator (root, job.searching, "*", what, juce::File::FollowSymlinks::noCycles))
        {
            if (stale (g))
                return;

            const auto file = d.getFile();
            Entry e;
            e.name = file.getFileName();
            e.kind = d.isDirectory() ? FileKind::folder : kindOfName (e.name);
            if (e.kind == FileKind::other || e.name.startsWithChar ('.'))
                continue;
            if (job.searching && e.kind == FileKind::folder)
                continue;

            e.file = file;
            e.order = orderKey (e.name);
            e.size = d.isDirectory() ? 0 : d.getFileSize();
            e.modified = d.getModificationTime().toMilliseconds();

            if (job.searching)
            {
                const auto known = job.knownRoots.find (file.getFullPathName());
                if (! matches (job.query, e, known != job.knownRoots.end() ? std::optional<int> (known->second) : std::nullopt, job.middleCIsC3))
                    continue;

                if (++found > maxSearchResults)
                {
                    wasTruncated.store (true);
                    push (g, entries);
                    walked.store (g);
                    return;
                }
            }

            entries.push_back (std::move (e));
            if ((int) entries.size() >= maxBatch)
                push (g, entries);
        }
    }

    push (g, entries);
    if (! stale (g))
        walked.store (g);
}

bool Listing::listOrder (const Entry& a, const Entry& b)
{
    const auto af = a.kind == FileKind::folder, bf = b.kind == FileKind::folder;
    if (af != bf)
        return af;
    if (! a.order.empty() && ! b.order.empty())
    {
        if (const auto c = a.order.compare (b.order); c != 0)
            return c < 0;
        return a.name < b.name;
    }
    const auto c = a.name.compareNatural (b.name, false);
    return c != 0 ? c < 0 : a.name < b.name;
}

} // namespace agate::formats::browser
