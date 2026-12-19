#pragma once

#include <juce_core/juce_core.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// The zip layer under `.agatepack`, `.multisample` and the embedded session state (NOTES.md,
// `.agatepack`): a reader that checks the whole central directory against the archive before any
// entry is read, and a writer of stored entries that streams each file in 1 MiB blocks. No Zip64,
// like JUCE's own: archives stop at 4 GiB − 2 bytes and 65,534 entries, below the Zip64 markers.
// Untrusted input: names with `..`, a leading `/`, a drive letter or a backslash refuse the archive.
// Any thread but the audio thread.

namespace agate::formats::zip
{

/** 0xFFFFFFFF and 0xFFFF are Zip64's markers, so the largest plain archive stops one below each. */
inline constexpr std::int64_t maxArchiveBytes = 0xFFFFFFFEll;
inline constexpr int maxEntries = 0xFFFE;

/**
    A deflated entry may claim at most this many times its compressed size, plus inflateAllowance:
    deflate itself reaches about 1032:1, real samples and documents stay far below 100:1, so a zip
    bomb is refused before a byte is inflated (NOTES.md, `.agatepack`, *Limits*).
*/
inline constexpr std::int64_t maxInflateRatio = 100;
inline constexpr std::int64_t inflateAllowance = 64 * 1024;

/** The extracted cache's size past which the least recently used archives' folders are removed. */
inline constexpr std::int64_t maxExtractedBytes = 2ll * 1024 * 1024 * 1024;

struct Entry
{
    juce::String name;                      // `/`-separated, as stored
    std::uint16_t method = 0;               // 0 stored, 8 deflated; others are refused when opened
    std::uint16_t flags = 0;
    std::uint32_t crc = 0;
    std::int64_t compressedSize = 0, size = 0;
    std::int64_t headerOffset = 0;          // the local header
    std::int64_t dataOffset = 0;            // the first byte of the entry's data

    bool isDirectory() const noexcept { return name.endsWithChar ('/'); }
    bool isStored() const noexcept { return method == 0; }
    bool isEncrypted() const noexcept { return (flags & 1) != 0; }

    /** A stored entry, or a deflated one within maxInflateRatio of its compressed size. */
    bool plausibleSize() const noexcept { return isStored() || size <= compressedSize * maxInflateRatio + inflateAllowance; }
};

struct Directory
{
    juce::Result result = juce::Result::ok();   // failed: not a zip, damaged, Zip64, or an unsafe name
    std::int64_t archiveSize = 0;
    std::vector<Entry> entries;             // central-directory order

    /** The entry with exactly this name, or nullptr. Names that differ only in case are refused when read. */
    const Entry* find (const juce::String& name) const noexcept;
};

/**
    Reads the central directory and every local header it points to. Fails on anything outside the
    archive, an entry whose data overlaps the directory, a stored entry whose two sizes differ, a
    duplicate name, an unsafe name (isSafeName) or Zip64. Allocates at most the directory's size plus
    the 64 KiB end-record window, both bounded by the archive's length.
*/
Directory readDirectory (juce::InputStream& archive);

/**
    A relative `/`-separated path every file system holds as written: no empty, `.` or `..`
    component, no leading `/`, no drive letter, no backslash, no control character, no component
    ending in a dot or a space, no Windows device name (`CON`, `aux.wav`, `COM1`…).
*/
bool isSafeName (const juce::String&);

/**
    The entry's bytes as a stream of exactly `entry.size` bytes: a seekable window for a stored
    entry, a decompressing stream for a deflated one. Nullptr for an encrypted entry, another
    method or an implausible size (Entry::plausibleSize). Takes the archive stream.
*/
std::unique_ptr<juce::InputStream> openEntry (std::unique_ptr<juce::InputStream> archive, const Entry&);

/** Reads an entry whole and checks its CRC-32; fails above `maxBytes` before reading. */
juce::Result readEntry (juce::InputStream& archive, const Entry&, juce::MemoryBlock& out, std::int64_t maxBytes);

/** Copies an entry to a file through a temporary file, checking size and CRC-32. */
juce::Result extractEntry (juce::InputStream& archive, const Entry&, const juce::File& destination);

std::uint32_t crc32 (std::uint32_t crc, const void* data, std::size_t size) noexcept;

/** A stream of known length read whole, in blocks; false when it is longer than `maxBytes` or ends early. */
bool readWhole (juce::InputStream&, juce::MemoryBlock& out, std::int64_t maxBytes);

/** `name` made one component isSafeName accepts: separators and characters Windows refuses become `_`, trailing dots and spaces go, a device name gets a leading `_`; `fallback` when nothing is left. */
juce::String safeComponent (juce::String name, const juce::String& fallback);

//==============================================================================
/** One entry to write: a file (read twice: CRC and size, then the bytes) or bytes the caller keeps alive. */
struct Source
{
    juce::String name;
    juce::File file;
    const void* data = nullptr;
    std::int64_t size = 0;                  // for `data`; a file's is read from the file
    std::optional<std::uint32_t> crc;       // for `data`, when the caller has it already

    static Source ofFile (juce::String name, juce::File f) { Source s; s.name = std::move (name); s.file = std::move (f); return s; }
    static Source ofData (juce::String name, const void* d, std::int64_t n, std::optional<std::uint32_t> c = {})
    {
        Source s;
        s.name = std::move (name);
        s.data = d;
        s.size = n;
        s.crc = c;
        return s;
    }
};

/** The archive's size in bytes for these entries, or nullopt when a file cannot be read. */
std::optional<std::int64_t> archiveSizeOf (const std::vector<Source>&);

/**
    Writes a stored zip: local headers with UTF-8 names, CRC-32 and sizes known in advance, a fixed
    date (1980-01-01, so the same entries give the same bytes), the central directory at the end.
    Refuses before writing anything: more than maxEntries entries, more than maxArchiveBytes, an
    unsafe or duplicate name, a file that cannot be read. A file that changes while it is copied
    fails the write.
*/
juce::Result write (juce::OutputStream&, const std::vector<Source>&);

/** write() into a file through a temporary file, so a failure leaves the old one. */
juce::Result writeFile (const juce::File&, const std::vector<Source>&);

//==============================================================================
/**
    The directory of an archive on disk, read once per file version (path, size, modification time)
    and shared by every caller (the loader threads open an entry per stream).
*/
std::shared_ptr<const Directory> cachedDirectory (const juce::File& archive);

/**
    An entry of an archive on disk as a stream, for the sample loader (the read-in-place of
    `.agatepack`, `.multisample` and `.dslibrary`): a stored entry reads its byte range in place; any
    other is extracted once to `extractedFolder()/<archive xxh64>/` and read from there, the folder
    trimmed to maxExtractedBytes by least recent use. Nullptr when the archive or the entry does not
    open, or the entry's size is implausible.
*/
std::unique_ptr<juce::InputStream> openArchiveEntry (const juce::File& archive, const juce::String& entryName);

/** `<user cache>/Myzel Audio/Agate`: Linux `$XDG_CACHE_HOME` or `~/.cache`, macOS `~/Library/Caches`, Windows the local app data. */
juce::File cacheRoot();

/** Tests point the cache elsewhere; an empty File restores the default. */
void setCacheRoot (const juce::File&);

/** Where entries that are not stored are extracted to play. */
juce::File extractedFolder();

/** Removes the least recently used archives' folders from extractedFolder() until it holds at most `budget` bytes; never `keep`. */
void trimExtracted (const juce::File& keep, std::int64_t budget = maxExtractedBytes);

} // namespace agate::formats::zip
