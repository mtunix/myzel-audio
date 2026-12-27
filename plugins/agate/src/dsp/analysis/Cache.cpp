#include "dsp/analysis/Cache.h"

namespace agate::analysis
{

juce::String CacheKey::fileName() const
{
    const auto hex = juce::String::toHexString ((juce::int64) fingerprint.xxh64).paddedLeft ('0', 16);
    const auto kindName = kind == JobKind::pitch ? "pitch" : kind == JobKind::loudness ? "loudness" : kind == JobKind::onsets ? "onsets" : kind == JobKind::loop ? "loop" : "crop";
    return hex.substring (0, 2) + "/" + hex + "-" + juce::String (fingerprint.size) + "-" + juce::String (start) + "_" + juce::String (end) + "-" + kindName + ".agac";
}

engine::Fingerprint cacheFingerprint (const engine::SampleRef& sample)
{
    auto f = sample.fingerprint;
    const auto& c = sample.container;
    if (! f.known() || c.type == engine::SampleContainer::Type::none)
        return f;

    // FNV-1a over the container's hash and the place in it: part of the disk cache's file names, so never changed.
    auto hash = std::uint64_t { 0xcbf29ce484222325 };
    const auto add = [&hash] (std::uint8_t byte) { hash = (hash ^ byte) * std::uint64_t { 0x100000001b3 }; };
    const auto add64 = [&add] (std::uint64_t v) { for (int i = 0; i < 8; ++i) add ((std::uint8_t) (v >> (8 * i))); };
    add64 (f.xxh64);
    add64 (c.type == engine::SampleContainer::Type::zip ? 1u : 2u);
    add64 ((std::uint64_t) (std::int64_t) c.index);
    add64 ((std::uint64_t) (std::int64_t) c.pair);
    for (const auto* p = c.entry.toRawUTF8(); *p != 0; ++p)
        add ((std::uint8_t) *p);
    f.xxh64 = hash;
    return f;
}

JobResult fieldsOf (const JobResult& r, JobKind kind)
{
    JobResult out;
    out.status = JobResult::Status::done;
    out.kinds = kind;
    out.rate = r.rate;
    out.channels = r.channels;
    out.frames = r.frames;
    switch (kind)
    {
        case JobKind::pitch: out.pitch = r.pitch; break;
        case JobKind::loudness: out.loudness = r.loudness; break;
        case JobKind::onsets: out.onsets = r.onsets; break;
        case JobKind::loop: out.loop = r.loop; break;
        case JobKind::crop: out.crop = r.crop; break;
    }
    return out;
}

std::optional<JobResult> MemoryCache::find (const CacheKey& key)
{
    const std::lock_guard<std::mutex> guard (lock);
    const auto it = entries.find (key);
    if (it == entries.end())
        return std::nullopt;
    recency.splice (recency.begin(), recency, it->second.second);
    return it->second.first;
}

void MemoryCache::store (const CacheKey& key, const JobResult& result)
{
    const std::lock_guard<std::mutex> guard (lock);
    if (auto it = entries.find (key); it != entries.end())
    {
        it->second.first = fieldsOf (result, key.kind);
        recency.splice (recency.begin(), recency, it->second.second);
        return;
    }
    recency.push_front (key);
    entries.emplace (key, std::make_pair (fieldsOf (result, key.kind), recency.begin()));
    while (entries.size() > capacity)
    {
        entries.erase (recency.back());
        recency.pop_back();
    }
}

std::size_t MemoryCache::size() const
{
    const std::lock_guard<std::mutex> guard (lock);
    return entries.size();
}

} // namespace agate::analysis
