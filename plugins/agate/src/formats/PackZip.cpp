#include "formats/PackZip.h"

#include "formats/Fingerprint.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <set>

namespace agate::formats::zip
{

namespace
{
    constexpr std::uint32_t localSignature = 0x04034b50;
    constexpr std::uint32_t centralSignature = 0x02014b50;
    constexpr std::uint32_t endSignature = 0x06054b50;
    constexpr int localHeaderBytes = 30, centralHeaderBytes = 46, endRecordBytes = 22;
    constexpr int maxCommentBytes = 0xFFFF;
    constexpr std::uint16_t utf8Flag = 0x0800;
    constexpr std::uint16_t versionNeeded = 20;
    constexpr std::uint16_t dosDate = 0x0021;           // 1980-01-01
    constexpr int blockBytes = 1 << 20;

    std::uint16_t get16 (const unsigned char* p) noexcept { return (std::uint16_t) (p[0] | (p[1] << 8)); }
    std::uint32_t get32 (const unsigned char* p) noexcept
    {
        return (std::uint32_t) p[0] | ((std::uint32_t) p[1] << 8) | ((std::uint32_t) p[2] << 16) | ((std::uint32_t) p[3] << 24);
    }

    void put16 (unsigned char*& p, std::uint32_t v) noexcept
    {
        *p++ = (unsigned char) v;
        *p++ = (unsigned char) (v >> 8);
    }

    void put32 (unsigned char*& p, std::uint32_t v) noexcept
    {
        put16 (p, v & 0xffff);
        put16 (p, v >> 16);
    }

    const std::array<std::uint32_t, 256>& crcTable() noexcept
    {
        static const auto table = []
        {
            std::array<std::uint32_t, 256> t {};
            for (std::uint32_t i = 0; i < 256; ++i)
            {
                auto c = i;
                for (int k = 0; k < 8; ++k)
                    c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                t[i] = c;
            }
            return t;
        }();
        return table;
    }

    bool readAt (juce::InputStream& in, std::int64_t position, void* dest, int bytes)
    {
        return in.setPosition (position) && in.read (dest, bytes) == bytes;
    }

    /** UTF-8 when valid (flagged or not: many writers omit the flag); otherwise each byte as its Latin-1 code point (CP437's ASCII half agrees). */
    juce::String decodeName (const unsigned char* bytes, int size)
    {
        const auto* chars = reinterpret_cast<const char*> (bytes);
        if (juce::CharPointer_UTF8::isValidString (chars, size))
            return juce::String::fromUTF8 (chars, size);

        juce::String s;
        s.preallocateBytes ((size_t) size * 2);
        for (int i = 0; i < size; ++i)
            s += (juce::juce_wchar) bytes[i];
        return s;
    }

    Directory refuse (Directory d, const juce::String& why)
    {
        d.result = juce::Result::fail (why);
        d.entries.clear();
        return d;
    }

} // namespace

std::uint32_t crc32 (std::uint32_t crc, const void* data, std::size_t size) noexcept
{
    const auto& table = crcTable();
    auto c = crc ^ 0xFFFFFFFFu;
    const auto* p = static_cast<const unsigned char*> (data);
    for (std::size_t i = 0; i < size; ++i)
        c = table[(c ^ p[i]) & 0xff] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

bool readWhole (juce::InputStream& in, juce::MemoryBlock& out, std::int64_t maxBytes)
{
    const auto size = in.getTotalLength() - in.getPosition();
    if (in.getTotalLength() < 0 || size < 0 || size > maxBytes)
        return false;

    out.setSize ((size_t) size, false);
    for (std::int64_t done = 0; done < size;)
    {
        const auto got = in.read (static_cast<char*> (out.getData()) + done, (int) std::min<std::int64_t> (blockBytes, size - done));
        if (got <= 0)
            return false;
        done += got;
    }
    return true;
}

const Entry* Directory::find (const juce::String& name) const noexcept
{
    for (const auto& e : entries)
        if (e.name == name)
            return &e;
    return nullptr;
}

namespace
{
    bool isDeviceName (const juce::String& component)
    {
        const auto stem = component.upToFirstOccurrenceOf (".", false, false).trimEnd().toUpperCase();
        if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || stem == "CONIN$" || stem == "CONOUT$")
            return true;
        return stem.length() == 4 && (stem.startsWith ("COM") || stem.startsWith ("LPT"))
            && juce::String ("0123456789").containsChar (stem.getLastCharacter());
    }
} // namespace

bool isSafeName (const juce::String& name)
{
    if (name.isEmpty() || name.containsChar ('\\') || name.containsChar (0) || name.startsWithChar ('/'))
        return false;

    for (auto p = name.getCharPointer(); ! p.isEmpty(); ++p)
        if (*p < 0x20 || *p == 0x7f)
            return false;

    if (name.length() >= 2 && juce::CharacterFunctions::isLetter (name[0]) && name[1] == ':')
        return false;

    auto parts = juce::StringArray::fromTokens (name, "/", {});
    if (name.endsWithChar ('/'))
        parts.remove (parts.size() - 1);       // a directory entry

    for (const auto& p : parts)
        if (p.isEmpty() || p == "." || p == ".." || p.containsChar (':') || p.endsWithChar ('.') || p.endsWithChar (' ')
            || isDeviceName (p))
            return false;

    return ! parts.isEmpty();
}

juce::String safeComponent (juce::String name, const juce::String& fallback)
{
    juce::String out;
    for (auto p = name.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        out += (c < 0x20 || c == 0x7f || juce::String ("/\\:*?\"<>|").containsChar (c)) ? (juce::juce_wchar) '_' : c;
    }

    out = out.trim();
    while (out.endsWithChar ('.') || out.endsWithChar (' '))
        out = out.dropLastCharacters (1);
    if (out.isEmpty())
        return fallback;
    return isDeviceName (out) ? "_" + out : out;
}

Directory readDirectory (juce::InputStream& in)
{
    Directory d;
    const auto length = in.getTotalLength();
    d.archiveSize = length;

    if (length < endRecordBytes)
        return refuse (std::move (d), "not a zip archive: too short");

    // The end record sits in the last 22 bytes plus its comment; a damaged size never widens the window.
    const auto window = (int) std::min<std::int64_t> (length, endRecordBytes + maxCommentBytes);
    std::vector<unsigned char> tail ((size_t) window);
    if (! readAt (in, length - window, tail.data(), window))
        return refuse (std::move (d), "could not read the archive");

    int found = -1;
    for (int i = window - endRecordBytes; i >= 0; --i)
        if (get32 (&tail[(size_t) i]) == endSignature && i + endRecordBytes + get16 (&tail[(size_t) i + 20]) <= window)
        {
            found = i;
            break;
        }

    if (found < 0)
        return refuse (std::move (d), "not a zip archive: no end of central directory");

    const auto* end = &tail[(size_t) found];
    const auto endPosition = length - window + found;
    const auto disk = get16 (end + 4), cdDisk = get16 (end + 6);
    const auto onDisk = get16 (end + 8), total = get16 (end + 10);
    const std::int64_t cdSize = get32 (end + 12), cdOffset = get32 (end + 16);

    if (total == 0xFFFF || cdSize == 0xFFFFFFFF || cdOffset == 0xFFFFFFFF)
        return refuse (std::move (d), "a Zip64 archive: not supported in this version");

    if (disk != 0 || cdDisk != 0 || onDisk != total)
        return refuse (std::move (d), "a multi-part archive: not supported");

    if (cdOffset + cdSize > endPosition || (std::int64_t) total * centralHeaderBytes > cdSize)
        return refuse (std::move (d), "damaged zip archive: the central directory lies outside the file");

    std::vector<unsigned char> cd ((size_t) cdSize);
    if (cdSize > 0 && ! readAt (in, cdOffset, cd.data(), (int) cdSize))
        return refuse (std::move (d), "could not read the central directory");

    d.entries.reserve (total);
    std::set<juce::String> names;
    std::int64_t at = 0;

    for (int i = 0; i < total; ++i)
    {
        if (at + centralHeaderBytes > cdSize || get32 (&cd[(size_t) at]) != centralSignature)
            return refuse (std::move (d), "damaged zip archive: entry " + juce::String (i + 1) + " of the central directory");

        const auto* h = &cd[(size_t) at];
        const auto nameBytes = get16 (h + 28), extraBytes = get16 (h + 30), commentBytes = get16 (h + 32);
        const auto recordBytes = (std::int64_t) centralHeaderBytes + nameBytes + extraBytes + commentBytes;

        if (at + recordBytes > cdSize)
            return refuse (std::move (d), "damaged zip archive: entry " + juce::String (i + 1) + " runs past the central directory");

        Entry e;
        e.flags = get16 (h + 8);
        e.method = get16 (h + 10);
        e.crc = get32 (h + 16);
        e.compressedSize = get32 (h + 20);
        e.size = get32 (h + 24);
        e.headerOffset = get32 (h + 42);
        if (std::memchr (h + centralHeaderBytes, 0, nameBytes) != nullptr)
            return refuse (std::move (d), "unsafe entry name refused: it holds a NUL byte");

        e.name = decodeName (h + centralHeaderBytes, nameBytes);

        if (e.compressedSize == 0xFFFFFFFF || e.size == 0xFFFFFFFF || e.headerOffset == 0xFFFFFFFF)
            return refuse (std::move (d), "a Zip64 entry: not supported in this version");

        if (! isSafeName (e.name))
            return refuse (std::move (d), "unsafe entry name refused: " + e.name.quoted());

        // Case-insensitive file systems would unpack two such names onto one file.
        if (! names.insert (e.name.toLowerCase()).second)
            return refuse (std::move (d), "duplicate entry name: " + e.name.quoted());

        if (e.isStored() && e.compressedSize != e.size)
            return refuse (std::move (d), "damaged zip archive: the sizes of " + e.name.quoted() + " differ");

        unsigned char local[localHeaderBytes];
        if (e.headerOffset + localHeaderBytes > cdOffset || ! readAt (in, e.headerOffset, local, localHeaderBytes)
            || get32 (local) != localSignature)
            return refuse (std::move (d), "damaged zip archive: no local header for " + e.name.quoted());

        // The local header names the same entry: a damaged central name would otherwise point at another entry's data.
        std::vector<unsigned char> localName (get16 (local + 26));
        if (localName.size() != (size_t) nameBytes
            || (nameBytes > 0 && (! readAt (in, e.headerOffset + localHeaderBytes, localName.data(), nameBytes)
                                  || std::memcmp (localName.data(), h + centralHeaderBytes, nameBytes) != 0)))
            return refuse (std::move (d), "damaged zip archive: the local header of " + e.name.quoted() + " names another entry");

        e.dataOffset = e.headerOffset + localHeaderBytes + get16 (local + 26) + get16 (local + 28);
        if (e.dataOffset + e.compressedSize > cdOffset)
            return refuse (std::move (d), "damaged zip archive: the data of " + e.name.quoted() + " runs past its place");

        d.entries.push_back (std::move (e));
        at += recordBytes;
    }

    return d;
}

std::unique_ptr<juce::InputStream> openEntry (std::unique_ptr<juce::InputStream> archive, const Entry& e)
{
    if (archive == nullptr || e.isEncrypted())
        return nullptr;

    if (e.isStored())
        return std::make_unique<juce::SubregionStream> (archive.release(), e.dataOffset, e.size, true);

    if (e.method != 8 || ! e.plausibleSize())
        return nullptr;

    auto window = std::make_unique<juce::SubregionStream> (archive.release(), e.dataOffset, e.compressedSize, true);
    return std::make_unique<juce::GZIPDecompressorInputStream> (window.release(), true,
                                                                 juce::GZIPDecompressorInputStream::deflateFormat, e.size);
}

namespace
{
    /** Copies `entry` to `out` in blocks, checking the size and the CRC; the archive stream is left at an unknown position. */
    juce::Result copyEntry (juce::InputStream& archive, const Entry& e, const std::function<bool (const void*, int)>& out)
    {
        if (e.isEncrypted())
            return juce::Result::fail ("an encrypted entry: " + e.name.quoted());

        if (! e.isStored() && e.method != 8)
            return juce::Result::fail ("an entry compressed with method " + juce::String (e.method) + ": " + e.name.quoted());

        if (! e.plausibleSize())
            return juce::Result::fail ("the entry " + e.name.quoted() + " claims " + juce::String (e.size) + " bytes from "
                                       + juce::String (e.compressedSize) + " compressed: refused");

        // A window over the caller's stream that does not own it.
        juce::SubregionStream window (&archive, e.dataOffset, e.compressedSize, false);
        std::unique_ptr<juce::InputStream> inflater;
        juce::InputStream* source = &window;
        if (! e.isStored())
        {
            inflater = std::make_unique<juce::GZIPDecompressorInputStream> (&window, false, juce::GZIPDecompressorInputStream::deflateFormat, e.size);
            source = inflater.get();
        }

        const auto claimed = e.isStored() ? e.size : std::min<std::int64_t> (e.size, 64 * 1024);     // a deflated size is unchecked
        std::vector<char> block ((size_t) std::min<std::int64_t> (blockBytes, std::max<std::int64_t> (claimed, 1)));
        std::uint32_t crc = 0;
        std::int64_t done = 0;

        while (done < e.size)
        {
            const auto want = (int) std::min<std::int64_t> ((std::int64_t) block.size(), e.size - done);
            const auto got = source->read (block.data(), want);
            if (got <= 0)
                return juce::Result::fail ("the entry " + e.name.quoted() + " is shorter than its size");

            crc = crc32 (crc, block.data(), (size_t) got);
            if (! out (block.data(), got))
                return juce::Result::fail ("could not write " + e.name.quoted());
            done += got;
        }

        if (crc != e.crc)
            return juce::Result::fail ("the entry " + e.name.quoted() + " is damaged (CRC-32)");

        return juce::Result::ok();
    }
} // namespace

juce::Result readEntry (juce::InputStream& archive, const Entry& e, juce::MemoryBlock& out, std::int64_t maxBytes)
{
    if (e.size > maxBytes)
        return juce::Result::fail ("the entry " + e.name.quoted() + " is larger than " + juce::String (maxBytes) + " bytes");

    // A stored entry's size was checked against the archive; a deflated one's is only claimed, so the block grows as data arrives.
    out.setSize ((size_t) (e.isStored() ? e.size : std::min (e.size, e.compressedSize)), false);
    std::int64_t at = 0;
    auto r = copyEntry (archive, e, [&] (const void* data, int n)
    {
        if (at + n > (std::int64_t) out.getSize())
            out.setSize ((size_t) std::min (e.size, std::max (at + n, (std::int64_t) out.getSize() * 2)), false);
        std::memcpy (static_cast<char*> (out.getData()) + at, data, (size_t) n);
        at += n;
        return true;
    });

    if (r.failed())
        out.reset();
    return r;
}

juce::Result extractEntry (juce::InputStream& archive, const Entry& e, const juce::File& destination)
{
    if (! destination.getParentDirectory().createDirectory())
        return juce::Result::fail ("could not create " + destination.getParentDirectory().getFullPathName());

    juce::TemporaryFile temp (destination);
    juce::Result r = juce::Result::ok();
    {
        juce::FileOutputStream out (temp.getFile());
        if (out.failedToOpen())
            return juce::Result::fail ("could not write " + temp.getFile().getFullPathName());

        r = copyEntry (archive, e, [&] (const void* data, int n) { return out.write (data, (size_t) n); });
        out.flush();
        if (r.wasOk() && out.getStatus().failed())
            r = out.getStatus();
    }

    if (r.wasOk() && ! temp.overwriteTargetFileWithTemporary())
        r = juce::Result::fail ("could not replace " + destination.getFullPathName());
    return r;
}

//==============================================================================
std::optional<std::int64_t> archiveSizeOf (const std::vector<Source>& sources)
{
    std::int64_t total = endRecordBytes;
    for (const auto& s : sources)
    {
        std::int64_t size = s.size;
        if (s.data == nullptr)
        {
            if (! s.file.existsAsFile())
                return std::nullopt;
            size = s.file.getSize();
        }

        const auto nameBytes = (std::int64_t) s.name.getNumBytesAsUTF8();
        total += localHeaderBytes + centralHeaderBytes + 2 * nameBytes + size;
    }
    return total;
}

juce::Result write (juce::OutputStream& out, const std::vector<Source>& sources)
{
    if ((int) sources.size() > maxEntries)
        return juce::Result::fail ("more than " + juce::String (maxEntries) + " files: save as a folder instead");

    std::set<juce::String> names;
    for (const auto& s : sources)
    {
        if (! isSafeName (s.name) || s.name.getNumBytesAsUTF8() > 0xFFFF)
            return juce::Result::fail ("not a valid entry name: " + s.name.quoted());
        if (! names.insert (s.name.toLowerCase()).second)
            return juce::Result::fail ("two entries named " + s.name.quoted() + " (letter case aside)");
    }

    const auto total = archiveSizeOf (sources);
    if (! total.has_value())
        return juce::Result::fail ("a file to pack cannot be read");
    if (*total > maxArchiveBytes)
        return juce::Result::fail ("larger than 4 GiB: save as a folder instead");

    struct Written
    {
        std::uint32_t crc = 0;
        std::int64_t size = 0, offset = 0;
    };

    std::vector<Written> written;
    written.reserve (sources.size());
    std::vector<char> block;
    std::int64_t position = 0;

    for (size_t i = 0; i < sources.size(); ++i)
    {
        const auto& s = sources[i];
        Written w;
        w.offset = position;

        std::unique_ptr<juce::FileInputStream> file;
        if (s.data != nullptr)
        {
            w.size = s.size;
            w.crc = s.crc.has_value() ? *s.crc : crc32 (0, s.data, (size_t) s.size);
        }
        else
        {
            file = s.file.createInputStream();
            if (file == nullptr)
                return juce::Result::fail ("could not read " + s.file.getFullPathName());

            w.size = file->getTotalLength();
            block.resize ((size_t) blockBytes);
            for (std::int64_t done = 0; done < w.size;)
            {
                const auto got = file->read (block.data(), (int) std::min<std::int64_t> (blockBytes, w.size - done));
                if (got <= 0)
                    return juce::Result::fail ("could not read " + s.file.getFullPathName());
                w.crc = crc32 (w.crc, block.data(), (size_t) got);
                done += got;
            }
        }

        if (w.size > maxArchiveBytes)
            return juce::Result::fail ("larger than 4 GiB: save as a folder instead");

        const auto name = s.name.toStdString();
        unsigned char header[localHeaderBytes];
        auto* p = header;
        put32 (p, localSignature);
        put16 (p, versionNeeded);
        put16 (p, utf8Flag);
        put16 (p, 0);
        put16 (p, 0);
        put16 (p, dosDate);
        put32 (p, w.crc);
        put32 (p, (std::uint32_t) w.size);
        put32 (p, (std::uint32_t) w.size);
        put16 (p, (std::uint32_t) name.size());
        put16 (p, 0);

        if (! out.write (header, localHeaderBytes) || ! out.write (name.data(), name.size()))
            return juce::Result::fail ("could not write the archive");

        if (s.data != nullptr)
        {
            if (w.size > 0 && ! out.write (s.data, (size_t) w.size))
                return juce::Result::fail ("could not write the archive");
        }
        else
        {
            // The second read is checked against the first: a file that changed would leave a lying header.
            if (! file->setPosition (0))
                return juce::Result::fail ("could not read " + s.file.getFullPathName());

            std::uint32_t again = 0;
            for (std::int64_t done = 0; done < w.size;)
            {
                const auto got = file->read (block.data(), (int) std::min<std::int64_t> (blockBytes, w.size - done));
                if (got <= 0)
                    return juce::Result::fail (s.file.getFullPathName() + " changed while it was written");
                again = crc32 (again, block.data(), (size_t) got);
                if (! out.write (block.data(), (size_t) got))
                    return juce::Result::fail ("could not write the archive");
                done += got;
            }

            if (again != w.crc || file->getTotalLength() != w.size)
                return juce::Result::fail (s.file.getFullPathName() + " changed while it was written");
        }

        position += localHeaderBytes + (std::int64_t) name.size() + w.size;
        written.push_back (w);
    }

    const auto cdOffset = position;
    for (size_t i = 0; i < sources.size(); ++i)
    {
        const auto name = sources[i].name.toStdString();
        const auto& w = written[i];
        unsigned char header[centralHeaderBytes];
        auto* p = header;
        put32 (p, centralSignature);
        put16 (p, versionNeeded);
        put16 (p, versionNeeded);
        put16 (p, utf8Flag);
        put16 (p, 0);
        put16 (p, 0);
        put16 (p, dosDate);
        put32 (p, w.crc);
        put32 (p, (std::uint32_t) w.size);
        put32 (p, (std::uint32_t) w.size);
        put16 (p, (std::uint32_t) name.size());
        put16 (p, 0);
        put16 (p, 0);
        put16 (p, 0);
        put16 (p, 0);
        put32 (p, 0);
        put32 (p, (std::uint32_t) w.offset);

        if (! out.write (header, centralHeaderBytes) || ! out.write (name.data(), name.size()))
            return juce::Result::fail ("could not write the archive");
        position += centralHeaderBytes + (std::int64_t) name.size();
    }

    unsigned char end[endRecordBytes];
    auto* p = end;
    put32 (p, endSignature);
    put16 (p, 0);
    put16 (p, 0);
    put16 (p, (std::uint32_t) sources.size());
    put16 (p, (std::uint32_t) sources.size());
    put32 (p, (std::uint32_t) (position - cdOffset));
    put32 (p, (std::uint32_t) cdOffset);
    put16 (p, 0);

    if (! out.write (end, endRecordBytes))
        return juce::Result::fail ("could not write the archive");

    out.flush();
    return juce::Result::ok();
}

juce::Result writeFile (const juce::File& destination, const std::vector<Source>& sources)
{
    if (! destination.getParentDirectory().createDirectory())
        return juce::Result::fail ("could not create " + destination.getParentDirectory().getFullPathName());

    juce::TemporaryFile temp (destination);
    {
        juce::FileOutputStream out (temp.getFile());
        if (out.failedToOpen())
            return juce::Result::fail ("could not write " + temp.getFile().getFullPathName());

        if (auto r = write (out, sources); r.failed())
            return r;

        out.flush();
        if (out.getStatus().failed())
            return out.getStatus();
    }

    return temp.overwriteTargetFileWithTemporary() ? juce::Result::ok()
                                                   : juce::Result::fail ("could not replace " + destination.getFullPathName());
}

//==============================================================================
namespace
{
    struct DirectoryCache
    {
        struct Item
        {
            std::int64_t size = 0;
            juce::Time modified;
            std::shared_ptr<const Directory> directory;
        };

        std::mutex lock;
        std::map<juce::String, Item> items;
    };

    DirectoryCache& directoryCache()
    {
        static DirectoryCache cache;
        return cache;
    }

    struct CacheRootOverride
    {
        std::mutex lock;
        juce::File root;
    };

    CacheRootOverride& cacheRootOverride()
    {
        static CacheRootOverride o;
        return o;
    }
} // namespace

std::shared_ptr<const Directory> cachedDirectory (const juce::File& archive)
{
    const auto size = archive.getSize();
    const auto modified = archive.getLastModificationTime();
    auto& cache = directoryCache();

    {
        const std::lock_guard<std::mutex> l (cache.lock);
        const auto it = cache.items.find (archive.getFullPathName());
        if (it != cache.items.end() && it->second.size == size && it->second.modified == modified)
            return it->second.directory;
    }

    auto in = archive.createInputStream();
    if (in == nullptr)
        return nullptr;

    auto directory = std::make_shared<const Directory> (readDirectory (*in));

    const std::lock_guard<std::mutex> l (cache.lock);
    // Few archives are open at once; a full cache starts again rather than tracking recency.
    if (cache.items.size() >= 64)
        cache.items.clear();
    cache.items[archive.getFullPathName()] = { size, modified, directory };
    return directory;
}

std::unique_ptr<juce::InputStream> openArchiveEntry (const juce::File& archive, const juce::String& entryName)
{
    const auto directory = cachedDirectory (archive);
    if (directory == nullptr || directory->result.failed())
        return nullptr;

    const auto* entry = directory->find (entryName);
    if (entry == nullptr || entry->isDirectory())
        return nullptr;

    if (entry->isStored())
        return openEntry (archive.createInputStream(), *entry);

    const auto fingerprint = fingerprintOf (archive);
    if (! fingerprint.has_value())
        return nullptr;

    const auto folder = extractedFolder().getChildFile (toHex (fingerprint->xxh64));
    const auto extracted = folder.getChildFile (entryName);
    if (! extracted.existsAsFile() || extracted.getSize() != entry->size)
    {
        auto in = archive.createInputStream();
        if (in == nullptr || extractEntry (*in, *entry, extracted).failed())
            return nullptr;
        trimExtracted (folder);
    }

    // The folder's time is its last use, for the trim.
    folder.setLastModificationTime (juce::Time::getCurrentTime());
    return extracted.createInputStream();
}

void trimExtracted (const juce::File& keep, std::int64_t budget)
{
    struct Folder
    {
        juce::File file;
        juce::Time used;
        std::int64_t bytes = 0;
    };

    std::vector<Folder> folders;
    std::int64_t total = 0;
    for (const auto& entry : juce::RangedDirectoryIterator (extractedFolder(), false, "*", juce::File::findDirectories))
    {
        Folder f { entry.getFile(), entry.getModificationTime(), 0 };
        for (const auto& inner : juce::RangedDirectoryIterator (f.file, true, "*", juce::File::findFiles))
            f.bytes += inner.getFileSize();
        total += f.bytes;
        folders.push_back (std::move (f));
    }

    std::sort (folders.begin(), folders.end(), [] (const Folder& a, const Folder& b) { return a.used < b.used; });
    for (const auto& f : folders)
    {
        if (total <= budget)
            break;
        // A loader still reading a removed file keeps it open; the next open extracts it again.
        if (f.file != keep && f.file.deleteRecursively())
            total -= f.bytes;
    }
}

juce::File cacheRoot()
{
    {
        auto& o = cacheRootOverride();
        const std::lock_guard<std::mutex> l (o.lock);
        if (o.root != juce::File())
            return o.root;
    }

   #if JUCE_LINUX || JUCE_BSD
    const auto xdg = juce::SystemStats::getEnvironmentVariable ("XDG_CACHE_HOME", {});
    const auto base = juce::File::isAbsolutePath (xdg) ? juce::File (xdg)
                                                       : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".cache");
   #elif JUCE_MAC
    const auto base = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Caches");
   #elif JUCE_WINDOWS
    const auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
   #else
    const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory);
   #endif

    return base.getChildFile ("Myzel Audio").getChildFile ("Agate");
}

void setCacheRoot (const juce::File& root)
{
    auto& o = cacheRootOverride();
    const std::lock_guard<std::mutex> l (o.lock);
    o.root = root;
}

juce::File extractedFolder() { return cacheRoot().getChildFile ("extracted"); }

} // namespace agate::formats::zip
