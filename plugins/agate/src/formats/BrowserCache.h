#pragma once

#include "dsp/analysis/Cache.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <mutex>

// The on-disk analysis cache (NOTES.md, Browser back end; ../dsp/analysis/NOTES.md, The cache): one
// file per key under the user's cache folder, named by CacheKey::fileName(), shared by every instance
// and format. Small and bounded (256 MB, oldest-used out), written to a temporary name and renamed,
// and safe against a damaged entry, which is deleted and reads as a miss.

namespace agate::formats::browser
{

/** The entry format; a file of another format version or analysis version is a miss and is replaced. */
inline constexpr std::uint16_t cacheFormatVersion = 1;

/** Entries larger than this are refused on read and never written: a pitch or loudness entry is a few kB. */
inline constexpr std::int64_t maxCacheEntryBytes = std::int64_t (8) << 20;

/** One entry's bytes, and back; nullopt for anything damaged, of another version or for another key. */
juce::MemoryBlock encodeCacheEntry (const analysis::CacheKey&, const analysis::JobResult&);
std::optional<analysis::JobResult> decodeCacheEntry (const analysis::CacheKey&, const void* data, std::size_t size);

class DiskCache final : public analysis::ResultCache
{
public:
    static constexpr std::int64_t defaultMaxBytes = std::int64_t (256) << 20;
    static constexpr int writesBetweenTrims = 100;

    /** userCacheFolder()/AnalysisCache. */
    static juce::File defaultFolder();

    explicit DiskCache (juce::File folder = defaultFolder(), std::int64_t maxBytes = defaultMaxBytes);

    /** Any thread but the audio thread; a hit touches the file's date, so the trim keeps what is used. */
    std::optional<analysis::JobResult> find (const analysis::CacheKey&) override;

    /** Any thread but the audio thread (the analysis workers); the first write and every 100th trim the folder. */
    void store (const analysis::CacheKey&, const analysis::JobResult&) override;

    /** Deletes the least recently used entries until the folder holds at most maxBytes; returns the bytes left. */
    std::int64_t trim();

    /** `v<analysis version>/<key's file name>`: builds with different analysis versions keep their own entries instead of deleting each other's. */
    juce::File fileFor (const analysis::CacheKey& key) const
    {
        return folder.getChildFile ("v" + juce::String (key.version)).getChildFile (key.fileName());
    }
    const juce::File& location() const noexcept { return folder; }

private:
    juce::File folder;
    std::int64_t maxBytes;
    std::atomic<int> writes { 0 };
    std::mutex trimLock;
};

/** The memory cache in front of the disk: a hit in memory never touches the disk. */
class TieredCache final : public analysis::ResultCache
{
public:
    explicit TieredCache (std::shared_ptr<DiskCache> disk, std::size_t memoryEntries = 4096);

    std::optional<analysis::JobResult> find (const analysis::CacheKey&) override;
    void store (const analysis::CacheKey&, const analysis::JobResult&) override;

    DiskCache& diskCache() noexcept { return *disk; }

private:
    analysis::MemoryCache memory;
    std::shared_ptr<DiskCache> disk;
};

/** The process-wide cache every instance shares (memory over disk, in defaultFolder()), alive while one holds it. */
std::shared_ptr<TieredCache> sharedAnalysisCache();

} // namespace agate::formats::browser
