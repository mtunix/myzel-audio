#include "dsp/analysis/Cache.h"

namespace agate::analysis
{

juce::String CacheKey::fileName() const
{
    const auto hex = juce::String::toHexString ((juce::int64) fingerprint.xxh64).paddedLeft ('0', 16);
    const auto kindName = kind == JobKind::pitch ? "pitch" : kind == JobKind::loudness ? "loudness" : kind == JobKind::onsets ? "onsets" : kind == JobKind::loop ? "loop" : "crop";
    return hex.substring (0, 2) + "/" + hex + "-" + juce::String (fingerprint.size) + "-" + juce::String (start) + "_" + juce::String (end) + "-" + kindName + ".agac";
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
