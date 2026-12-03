#include "dsp/stream/Store.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <limits>

namespace agate::stream
{

Store::Store (std::shared_ptr<Loader> loader, std::shared_ptr<ReaderSource> source, bool deliverAsync)
    : pool (std::move (loader)), readers (std::move (source)), inbox (std::make_shared<Inbox>())
{
    inbox->deliverAsync = deliverAsync;
    inbox->owner = this;
}

Store::~Store()
{
    inbox->owner = nullptr;
}

juce::String Store::keyOf (const SampleSource& source)
{
    const auto& c = source.container;
    return source.file.getFullPathName() + "|" + juce::String ((int) c.type) + "|" + c.entry + "|" + juce::String (c.index) + "|"
         + juce::String (c.pair) + "|" + juce::String (source.fingerprint.size) + "|" + juce::String::toHexString ((juce::int64) source.fingerprint.xxh64);
}

bool Store::covers (const Version& version, const SampleData& data, const SamplePlan& plan)
{
    auto within = [] (const FrameRange& r, const std::vector<FrameRange>& sorted)
    {
        for (const auto& s : sorted)
            if (r.first >= s.first && r.end <= s.end)
                return true;
        return false;
    };

    if (data.isReady())
    {
        if (data.wholeFile)
            return true;
        if (plan.wholeFile || data.frames <= plan.wholeFileUpTo)
            return false;

        std::vector<FrameRange> regions;
        for (int i = 0; i < data.numRegions; ++i)
            regions.push_back ({ data.regions[(size_t) i].first, data.regions[(size_t) i].first + data.regions[(size_t) i].count });

        for (auto r : plan.resident)
        {
            r.first = std::clamp<std::int64_t> (r.first, 0, data.frames);
            r.end = std::clamp<std::int64_t> (r.end, 0, data.frames);
            if (r.end > r.first && ! within (r, regions))
                return false;
        }
        return true;
    }

    // Still loading: judged on what it was asked for, before the loader clamps and merges.
    if (version.wholeFile)
        return true;
    if (plan.wholeFile || plan.wholeFileUpTo > version.wholeFileUpTo)
        return false;

    const auto asked = mergeRanges (version.plan, std::numeric_limits<std::int64_t>::max() / 4, 1);
    for (const auto& r : plan.resident)
        if (r.end > r.first && ! within (r, asked))
            return false;
    return true;
}

std::shared_ptr<const SampleData> Store::request (const SampleSource& source, const SamplePlan& plan, std::function<void()> onReady)
{
    const std::lock_guard<std::mutex> guard (lock);
    auto& entry = entries[keyOf (source)];
    if (entry.fileId == 0)
        entry.fileId = nextFileId++;

    std::erase_if (entry.versions, [] (const Version& v) { return v.data.expired(); });

    for (auto it = entry.versions.rbegin(); it != entry.versions.rend(); ++it)
    {
        if (it->finished && it->error.isNotEmpty())
            continue;

        auto data = it->data.lock();
        if (data == nullptr || ! covers (*it, *data, plan))
            continue;

        if (! it->finished && onReady != nullptr)
            it->waiting.push_back (std::move (onReady));
        return data;
    }

    auto file = entry.file.lock();
    if (file == nullptr)
    {
        file = std::make_shared<FileEntry> (source, readers);
        entry.file = file;
        pool->registerFile (file);
    }

    // Not make_shared: the store's weak reference would keep the whole object's memory after the last user.
    std::shared_ptr<SampleData> data (new SampleData());
    data->fileId = entry.fileId;
    auto storage = std::make_shared<SampleStorage>();
    storage->file = file;
    data->storage = storage;

    Version version;
    version.data = data;
    version.id = data.get();
    const auto serial = nextSerial++;
    version.serial = serial;
    version.plan = plan.resident;
    version.wholeFile = plan.wholeFile;
    version.wholeFileUpTo = plan.wholeFileUpTo;
    if (onReady != nullptr)
        version.waiting.push_back (std::move (onReady));
    entry.versions.push_back (std::move (version));

    // Loader thread: hand the result to the message thread, by serial (a freed version's address may be reused).
    std::weak_ptr<Inbox> box = inbox;
    auto done = [box, serial] (std::shared_ptr<SampleData>, juce::String error)
    {
        auto b = box.lock();
        if (b == nullptr)
            return;

        bool post = false;
        {
            const std::lock_guard<std::mutex> inboxGuard (b->lock);
            b->done.push_back ({ serial, std::move (error) });
            post = b->deliverAsync;
        }

        if (post && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
            juce::MessageManager::callAsync ([box]
                                             {
                                                 if (auto inner = box.lock(); inner != nullptr && inner->owner != nullptr)
                                                     inner->owner->deliver();
                                             });
    };

    pool->submit (std::make_shared<LoadTask> (data, plan.resident, plan.wholeFile, plan.wholeFileUpTo, std::move (done)));
    return data;
}

int Store::deliver()
{
    std::vector<Completion> done;
    {
        const std::lock_guard<std::mutex> guard (inbox->lock);
        done.swap (inbox->done);
    }

    // Callbacks run after the walk and outside the lock: one may request again and change the lists.
    std::vector<std::function<void()>> callbacks;
    int count = 0;
    {
        const std::lock_guard<std::mutex> guard (lock);
        for (auto& c : done)
            for (auto& [key, entry] : entries)
                for (auto& v : entry.versions)
                    if (v.serial == c.serial && ! v.finished)
                    {
                        v.finished = true;
                        v.error = c.error;
                        for (auto& f : v.waiting)
                            callbacks.push_back (std::move (f));
                        v.waiting.clear();
                        ++count;
                    }

        prune();
    }

    for (auto& f : callbacks)
        f();

    return count;
}

void Store::prune()
{
    // A file nobody holds a version of is forgotten; asked for again, it gets a new file id, which no voice can compare against.
    for (auto it = entries.begin(); it != entries.end();)
    {
        std::erase_if (it->second.versions, [] (const Version& v) { return v.data.expired(); });
        if (it->second.versions.empty() && it->second.file.expired())
            it = entries.erase (it);
        else
            ++it;
    }
}

juce::String Store::errorOf (const SampleData& data) const
{
    const std::lock_guard<std::mutex> guard (lock);
    for (const auto& [key, entry] : entries)
        for (const auto& v : entry.versions)
            if (v.id == &data)
                return v.error;
    return {};
}

int Store::liveVersions (const SampleSource& source) const
{
    const std::lock_guard<std::mutex> guard (lock);
    const auto it = entries.find (keyOf (source));
    if (it == entries.end())
        return 0;

    return (int) std::count_if (it->second.versions.begin(), it->second.versions.end(), [] (const Version& v) { return ! v.data.expired(); });
}

std::shared_ptr<Store> sharedStore()
{
    static std::mutex lock;
    static std::weak_ptr<Store> shared;

    const std::lock_guard<std::mutex> guard (lock);
    auto store = shared.lock();
    if (store == nullptr)
    {
        store = std::make_shared<Store> (sharedLoader(), makeFileReaderSource(), true);
        shared = store;
    }
    return store;
}

} // namespace agate::stream
