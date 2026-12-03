#pragma once

#include "dsp/stream/Loader.h"

#include <juce_core/juce_core.h>

#include <map>
#include <memory>
#include <mutex>
#include <vector>

// The sample store (NOTES.md, The sample store): per file its live SampleData versions, each loaded
// by the loader pool for a plan. Any thread but the audio thread; its own lock guards the lists.

namespace agate::stream
{

class Store final : public SampleStore
{
public:
    /**
        deliverAsync: the loader asks the message thread to run deliver() (MessageManager::callAsync)
        when a version finishes. Tests and tools pass false and call deliver() themselves.
    */
    Store (std::shared_ptr<Loader>, std::shared_ptr<ReaderSource>, bool deliverAsync);
    ~Store() override;

    std::shared_ptr<const SampleData> request (const SampleSource&, const SamplePlan&, std::function<void()> onReady) override;

    /**
        Runs the onReady callbacks of the versions finished since the last call, on the calling thread
        and outside the store's lock; forgets files no version of which is alive. The number of versions.
    */
    int deliver();

    /** The load error of a version that failed, empty otherwise (for the load report). */
    juce::String errorOf (const SampleData&) const;

    /** Versions alive for this file, loading or ready. */
    int liveVersions (const SampleSource&) const;

    Loader& loader() noexcept { return *pool; }

private:
    struct Completion
    {
        std::uint64_t serial = 0;
        juce::String error;
    };

    /** What the loader threads hand back; outlives the store while a load is in flight. */
    struct Inbox
    {
        std::mutex lock;
        std::vector<Completion> done;
        bool deliverAsync = false;
        Store* owner = nullptr;                 // message thread only
    };

    struct Version
    {
        std::weak_ptr<SampleData> data;
        const SampleData* id = nullptr;
        std::uint64_t serial = 0;
        std::vector<FrameRange> plan;
        bool wholeFile = false;
        std::int64_t wholeFileUpTo = 0;
        bool finished = false;
        juce::String error;
        std::vector<std::function<void()>> waiting;
    };

    struct Entry
    {
        std::uint64_t fileId = 0;
        std::weak_ptr<FileEntry> file;
        std::vector<Version> versions;          // oldest first
    };

    static juce::String keyOf (const SampleSource&);
    void prune();                               // under `lock`
    static bool covers (const Version&, const SampleData&, const SamplePlan&);

    std::shared_ptr<Loader> pool;
    std::shared_ptr<ReaderSource> readers;
    std::shared_ptr<Inbox> inbox;
    mutable std::mutex lock;
    std::map<juce::String, Entry> entries;
    std::uint64_t nextFileId = 1, nextSerial = 1;
};

/**
    The process-wide store every instance shares, created with its first user and destroyed with its
    last, so the loader's threads stop when the last instance closes (../../plugin/NOTES.md, Threads).
    Finished loads reach the message thread through MessageManager::callAsync. Any thread but the
    audio thread.
*/
std::shared_ptr<Store> sharedStore();

} // namespace agate::stream
