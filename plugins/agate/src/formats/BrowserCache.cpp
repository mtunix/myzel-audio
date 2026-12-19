#include "formats/BrowserCache.h"

#include "formats/BrowserFiles.h"

#include <algorithm>
#include <cstring>

namespace agate::formats::browser
{

namespace
{
    constexpr char magic[4] = { 'A', 'G', 'A', 'C' };

    constexpr std::uint32_t tagOf (const char (&s)[5]) noexcept
    {
        return (std::uint32_t) (unsigned char) s[0] | (std::uint32_t) (unsigned char) s[1] << 8 | (std::uint32_t) (unsigned char) s[2] << 16
             | (std::uint32_t) (unsigned char) s[3] << 24;
    }

    constexpr auto pitchTag = tagOf ("PTCH");
    constexpr auto loudnessTag = tagOf ("LOUD");
    constexpr auto onsetsTag = tagOf ("ONST");
    constexpr auto loopTag = tagOf ("LOOP");
    constexpr auto cropTag = tagOf ("CROP");

    class Writer
    {
    public:
        template <typename T>
        void put (T v)
        {
            static_assert (std::is_trivially_copyable_v<T>);
            unsigned char bytes[sizeof (T)];
            std::memcpy (bytes, &v, sizeof (T));
#if JUCE_BIG_ENDIAN
            std::reverse (bytes, bytes + sizeof (T));
#endif
            out.write (bytes, sizeof (T));
        }

        /** A tagged section: its length is written once the payload is. */
        template <typename Body>
        void section (std::uint32_t tag, Body&& body)
        {
            put (tag);
            const auto at = out.getPosition();
            put<std::uint32_t> (0);
            body();
            const auto end = out.getPosition();
            const auto length = (std::uint32_t) (end - at - 4);
            out.setPosition (at);
            put (length);
            out.setPosition (end);
        }

        juce::MemoryOutputStream out;
    };

    class Reader
    {
    public:
        Reader (const unsigned char* d, std::size_t n) : data (d), size (n) {}

        template <typename T>
        bool get (T& v)
        {
            static_assert (std::is_trivially_copyable_v<T>);
            if (size - at < sizeof (T))
                return false;
            unsigned char bytes[sizeof (T)];
            std::memcpy (bytes, data + at, sizeof (T));
#if JUCE_BIG_ENDIAN
            std::reverse (bytes, bytes + sizeof (T));
#endif
            std::memcpy (&v, bytes, sizeof (T));
            at += sizeof (T);
            return true;
        }

        /** A count of records of `recordBytes` each, refused when they cannot fit in what is left. */
        bool count (std::uint32_t& n, std::size_t recordBytes)
        {
            return get (n) && (std::size_t) n <= (size - at) / std::max<std::size_t> (1, recordBytes);
        }

        std::size_t remaining() const noexcept { return size - at; }
        std::size_t position() const noexcept { return at; }
        void skip (std::size_t n) noexcept { at += std::min (n, size - at); }
        Reader sub (std::size_t n) const noexcept { return Reader (data + at, std::min (n, size - at)); }

    private:
        const unsigned char* data;
        std::size_t size, at = 0;
    };

    template <typename T>
    bool finite (T v) noexcept
    {
        return ! std::isnan (v);
    }

    bool readPitch (Reader r, analysis::PitchResult& p)
    {
        std::uint8_t voiced = 0, confident = 0, mpm = 0;
        std::int32_t root = 0;
        const auto ok = r.get (voiced) && r.get (confident) && r.get (mpm) && r.get (p.f0) && r.get (p.trackerF0) && r.get (p.octaveFactor) && r.get (root)
                     && r.get (p.cents) && r.get (p.fineTune) && r.get (p.stableStart) && r.get (p.stableEnd) && r.get (p.stableSeconds)
                     && r.get (p.meanDPrime);
        if (! ok || root < 0 || root > 127 || voiced > 1 || confident > 1 || mpm > 1)
            return false;
        p.voiced = voiced != 0;
        p.confident = confident != 0;
        p.fromMpm = mpm != 0;
        p.rootKey = root;
        return finite (p.f0) && finite (p.cents) && finite (p.fineTune);
    }

    bool readLoudness (Reader r, analysis::LoudnessResult& l)
    {
        std::uint32_t n = 0;
        if (! (r.get (l.integrated) && r.get (l.attack) && r.get (l.peakDb) && r.get (l.centroid) && r.count (n, sizeof (float))))
            return false;
        l.blockPowers.resize (n);
        for (auto& v : l.blockPowers)
            if (! r.get (v))
                return false;
        return true;
    }

    bool readOnsets (Reader r, analysis::OnsetResult& o)
    {
        std::uint32_t n = 0;
        if (! r.count (n, 12))
            return false;
        o.peaks.resize (n);
        for (auto& p : o.peaks)
            if (! (r.get (p.frame) && r.get (p.height)))
                return false;
        return true;
    }

    bool readLoop (Reader r, analysis::LoopResult& l)
    {
        std::uint32_t n = 0;
        if (! r.count (n, 32))
            return false;
        l.candidates.resize (n);
        for (auto& c : l.candidates)
            if (! (r.get (c.start) && r.get (c.end) && r.get (c.ncc) && r.get (c.r) && r.get (c.crossfade)))
                return false;
        return true;
    }

    bool readCrop (Reader r, analysis::CropResult& c)
    {
        std::uint8_t silent = 0;
        if (! (r.get (c.start) && r.get (c.end) && r.get (c.fadeIn) && r.get (c.fadeOut) && r.get (silent)) || silent > 1)
            return false;
        c.silent = silent != 0;
        return true;
    }
}

juce::MemoryBlock encodeCacheEntry (const analysis::CacheKey& key, const analysis::JobResult& result)
{
    Writer w;
    w.out.write (magic, 4);
    w.put (cacheFormatVersion);
    w.put (key.version);
    w.put (key.fingerprint.xxh64);
    w.put (key.fingerprint.size);
    w.put (key.start);
    w.put (key.end);
    w.put ((std::uint32_t) key.kind);
    w.put (result.rate);
    w.put ((std::int32_t) result.channels);
    w.put (result.frames);

    if (key.kind == analysis::JobKind::pitch && result.pitch.has_value())
        w.section (pitchTag, [&]
                   {
                       const auto& p = *result.pitch;
                       w.put ((std::uint8_t) p.voiced);
                       w.put ((std::uint8_t) p.confident);
                       w.put ((std::uint8_t) p.fromMpm);
                       w.put (p.f0);
                       w.put (p.trackerF0);
                       w.put (p.octaveFactor);
                       w.put ((std::int32_t) p.rootKey);
                       w.put (p.cents);
                       w.put (p.fineTune);
                       w.put (p.stableStart);
                       w.put (p.stableEnd);
                       w.put (p.stableSeconds);
                       w.put (p.meanDPrime);
                   });
    if (key.kind == analysis::JobKind::loudness && result.loudness.has_value())
        w.section (loudnessTag, [&]
                   {
                       const auto& l = *result.loudness;
                       w.put (l.integrated);
                       w.put (l.attack);
                       w.put (l.peakDb);
                       w.put (l.centroid);
                       w.put ((std::uint32_t) l.blockPowers.size());
                       for (auto v : l.blockPowers)
                           w.put (v);
                   });
    if (key.kind == analysis::JobKind::onsets && result.onsets.has_value())
        w.section (onsetsTag, [&]
                   {
                       w.put ((std::uint32_t) result.onsets->peaks.size());
                       for (const auto& p : result.onsets->peaks)
                       {
                           w.put (p.frame);
                           w.put (p.height);
                       }
                   });
    if (key.kind == analysis::JobKind::loop && result.loop.has_value())
        w.section (loopTag, [&]
                   {
                       w.put ((std::uint32_t) result.loop->candidates.size());
                       for (const auto& c : result.loop->candidates)
                       {
                           w.put (c.start);
                           w.put (c.end);
                           w.put (c.ncc);
                           w.put (c.r);
                           w.put (c.crossfade);
                       }
                   });
    if (key.kind == analysis::JobKind::crop && result.crop.has_value())
        w.section (cropTag, [&]
                   {
                       const auto& c = *result.crop;
                       w.put (c.start);
                       w.put (c.end);
                       w.put (c.fadeIn);
                       w.put (c.fadeOut);
                       w.put ((std::uint8_t) c.silent);
                   });

    return w.out.getMemoryBlock();
}

std::optional<analysis::JobResult> decodeCacheEntry (const analysis::CacheKey& key, const void* data, std::size_t size)
{
    if (data == nullptr || size < 4 || (std::int64_t) size > maxCacheEntryBytes || std::memcmp (data, magic, 4) != 0)
        return std::nullopt;

    Reader r (static_cast<const unsigned char*> (data), size);
    r.skip (4);

    std::uint16_t format = 0, version = 0;
    std::uint64_t xxh = 0;
    std::int64_t fileSize = 0, start = 0, end = 0;
    std::uint32_t kind = 0;
    analysis::JobResult result;
    std::int32_t channels = 0;

    if (! (r.get (format) && r.get (version) && r.get (xxh) && r.get (fileSize) && r.get (start) && r.get (end) && r.get (kind) && r.get (result.rate)
           && r.get (channels) && r.get (result.frames)))
        return std::nullopt;

    if (format != cacheFormatVersion || version != key.version || xxh != key.fingerprint.xxh64 || fileSize != key.fingerprint.size || start != key.start
        || end != key.end || kind != (std::uint32_t) key.kind)
        return std::nullopt;

    if (! (result.rate >= 0.0 && result.rate < 1.0e7) || channels < 0 || channels > 64 || result.frames < 0)
        return std::nullopt;
    result.channels = channels;

    bool found = false;
    while (r.remaining() > 0)
    {
        std::uint32_t tag = 0, length = 0;
        if (! (r.get (tag) && r.get (length)) || length > r.remaining())
            return std::nullopt;

        const auto body = r.sub (length);
        auto ok = true;
        if (tag == pitchTag && key.kind == analysis::JobKind::pitch)
            ok = readPitch (body, result.pitch.emplace()), found = ok;
        else if (tag == loudnessTag && key.kind == analysis::JobKind::loudness)
            ok = readLoudness (body, result.loudness.emplace()), found = ok;
        else if (tag == onsetsTag && key.kind == analysis::JobKind::onsets)
            ok = readOnsets (body, result.onsets.emplace()), found = ok;
        else if (tag == loopTag && key.kind == analysis::JobKind::loop)
            ok = readLoop (body, result.loop.emplace()), found = ok;
        else if (tag == cropTag && key.kind == analysis::JobKind::crop)
            ok = readCrop (body, result.crop.emplace()), found = ok;

        if (! ok)
            return std::nullopt;
        r.skip (length);
    }

    if (! found)
        return std::nullopt;

    result.status = analysis::JobResult::Status::done;
    result.kinds = key.kind;
    return result;
}

//==============================================================================
juce::File DiskCache::defaultFolder()
{
    return userCacheFolder().getChildFile ("AnalysisCache");
}

DiskCache::DiskCache (juce::File f, std::int64_t max) : folder (std::move (f)), maxBytes (max) {}

std::optional<analysis::JobResult> DiskCache::find (const analysis::CacheKey& key)
{
    if (! key.valid())
        return std::nullopt;

    const auto file = fileFor (key);
    const auto size = file.getSize();
    if (size <= 0)
        return std::nullopt;

    juce::MemoryBlock bytes;
    if (size > maxCacheEntryBytes || ! file.loadFileAsData (bytes))
    {
        file.deleteFile();
        return std::nullopt;
    }

    auto result = decodeCacheEntry (key, bytes.getData(), bytes.getSize());
    if (! result.has_value())
    {
        // Damaged, another version, or another key under this name: it is replaced at the next store.
        file.deleteFile();
        return std::nullopt;
    }

    file.setLastModificationTime (juce::Time::getCurrentTime());
    return result;
}

void DiskCache::store (const analysis::CacheKey& key, const analysis::JobResult& result)
{
    if (! key.valid())
        return;

    const auto bytes = encodeCacheEntry (key, analysis::fieldsOf (result, key.kind));
    if ((std::int64_t) bytes.getSize() > maxCacheEntryBytes)
        return;

    const auto file = fileFor (key);
    if (! file.getParentDirectory().createDirectory())
        return;

    // A unique temporary name beside the target, renamed over it: a reader in another instance sees the old file or the new one.
    juce::TemporaryFile temp (file, juce::TemporaryFile::useHiddenFile);
    if (! temp.getFile().replaceWithData (bytes.getData(), bytes.getSize()))
        return;
    temp.overwriteTargetFileWithTemporary();

    if (writes.fetch_add (1) % writesBetweenTrims == 0)
        trim();
}

std::int64_t DiskCache::trim()
{
    const std::lock_guard<std::mutex> guard (trimLock);

    struct Item
    {
        juce::File file;
        std::int64_t size = 0, used = 0;
    };

    std::vector<Item> items;
    std::int64_t total = 0;
    for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*.agac", juce::File::findFiles))
    {
        items.push_back ({ e.getFile(), e.getFileSize(), e.getModificationTime().toMilliseconds() });
        total += e.getFileSize();
    }

    if (total <= maxBytes)
        return total;

    std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.used < b.used; });
    for (const auto& item : items)
    {
        if (total <= maxBytes)
            break;
        if (item.file.deleteFile())
            total -= item.size;
    }
    return total;
}

//==============================================================================
TieredCache::TieredCache (std::shared_ptr<DiskCache> d, std::size_t memoryEntries) : memory (memoryEntries), disk (std::move (d)) {}

std::optional<analysis::JobResult> TieredCache::find (const analysis::CacheKey& key)
{
    if (auto hit = memory.find (key))
        return hit;
    auto hit = disk->find (key);
    if (hit.has_value())
        memory.store (key, *hit);
    return hit;
}

void TieredCache::store (const analysis::CacheKey& key, const analysis::JobResult& result)
{
    memory.store (key, result);
    disk->store (key, result);
}

std::shared_ptr<TieredCache> sharedAnalysisCache()
{
    static std::mutex lock;
    static std::weak_ptr<TieredCache> shared;

    const std::lock_guard<std::mutex> guard (lock);
    if (auto c = shared.lock())
        return c;
    auto c = std::make_shared<TieredCache> (std::make_shared<DiskCache>());
    shared = c;
    return c;
}

} // namespace agate::formats::browser
