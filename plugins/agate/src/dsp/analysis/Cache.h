#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <list>
#include <map>
#include <mutex>
#include <optional>
#include <tuple>

// The analysis cache (NOTES.md, The cache): results that do not depend on the options, keyed by the
// sample's fingerprint, the region, the kind and the analysis version. M2 keeps them in memory; M3's
// browser back end implements ResultCache on disk with the same key and file name.

namespace agate::analysis
{

struct CacheKey
{
    engine::Fingerprint fingerprint;
    std::int64_t start = 0, end = engine::endOfSample;
    JobKind kind = JobKind::pitch;
    std::uint16_t version = analysisVersion;

    bool valid() const noexcept { return fingerprint.known(); }
    /** `<first 2 hex>/<xxh64>-<size>-<region>.agac`, the region as `<start>_<end>` (`0_-1` for the whole file), with the kind before the extension. */
    juce::String fileName() const;
    bool operator< (const CacheKey& o) const noexcept
    {
        return std::tie (fingerprint.xxh64, fingerprint.size, start, end, kind, version)
             < std::tie (o.fingerprint.xxh64, o.fingerprint.size, o.start, o.end, o.kind, o.version);
    }
};

/**
    A sample's own identity for the cache: its fingerprint, and for one inside a container, whose
    fingerprint every sample in there shares, where it sits mixed in.
*/
engine::Fingerprint cacheFingerprint (const engine::SampleRef&);

/** The kinds whose results do not depend on the options. */
inline constexpr std::uint32_t cacheableKinds = JobKind::pitch | JobKind::loudness;

/** Thread-safe store for one kind's fields of a JobResult. */
class ResultCache
{
public:
    virtual ~ResultCache() = default;

    /** A result with only the key's kind filled (and the file's rate, channels, frames), or nullopt. */
    virtual std::optional<JobResult> find (const CacheKey&) = 0;
    /** Stores the key's kind from `result`. */
    virtual void store (const CacheKey&, const JobResult& result) = 0;
};

/** Least recently used first out, at most `capacity` entries. */
class MemoryCache final : public ResultCache
{
public:
    explicit MemoryCache (std::size_t maxEntries = 4096) : capacity (maxEntries) {}

    std::optional<JobResult> find (const CacheKey&) override;
    void store (const CacheKey&, const JobResult&) override;
    std::size_t size() const;

private:
    mutable std::mutex lock;
    std::size_t capacity;
    std::list<CacheKey> recency;
    std::map<CacheKey, std::pair<JobResult, std::list<CacheKey>::iterator>> entries;
};

/** The result's fields of one kind alone, as a cache stores them. */
JobResult fieldsOf (const JobResult&, JobKind);

} // namespace agate::analysis
