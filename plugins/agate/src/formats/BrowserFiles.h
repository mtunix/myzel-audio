#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// The browser's plain types (NOTES.md, Browser back end): what each file Agate opens is tagged as,
// the search query, the places, and where the browser keeps its cache. No thread, no file opened.

namespace agate::formats::browser
{

/** Every kind of entry the browser lists; files of any other kind are not listed. */
enum class FileKind : std::uint8_t
{
    folder,
    wav,
    aiff,
    flac,
    ogg,
    agate,
    agatepack,
    sfz,
    sf2,
    sf3,
    dspreset,
    dslibrary,
    multisample,
    other
};

/** By extension, either case; `other` for anything Agate does not open. */
FileKind kindOfName (const juce::String& fileName) noexcept;

/** The tag the list shows: WAV, AIFF, FLAC, OGG, AGATE, PACK, SFZ, SF2, SF3, DS, MULTI; empty for folders and others. */
juce::String tagOf (FileKind);

bool isAudio (FileKind) noexcept;

/** An instrument Agate loads whole (.agate, .agatepack, SFZ, SF2/SF3, Decent Sampler, .multisample). */
bool isInstrument (FileKind) noexcept;

/** One listed file or folder: what the directory gave, nothing read from the file. */
struct Entry
{
    juce::File file;
    juce::String name;                      // the file name, extension included
    FileKind kind = FileKind::other;
    std::int64_t size = 0;                  // bytes; 0 for folders
    std::int64_t modified = 0;              // ms since the epoch
    std::u32string order;                   // orderKey (name), made by the listing's thread; empty: compared by name
};

/**
    The name as a key whose plain comparison is the list's natural order: case ignored, a run of digits by its value
    (2 before 10; leading zeros after, fewer first), whitespace runs as one and before any other character, other
    marks before letters and digits. The listing makes it off the message thread, so a merge there compares keys.
*/
std::u32string orderKey (const juce::String& name);

//==============================================================================
/**
    A search over the places: every word must match. A word is a type tag (`wav`, `sfz`, `ds`,
    `multi`, `instrument`, `audio`, or `type:<tag>`), a root key (`C3`, `F#2`, `Bb4`, `key:60`), or
    else a part of the name, case ignored. A key word matches a file whose root key is that key, by
    the file name in the user's convention or by what the header reads found.
*/
struct Query
{
    juce::StringArray nameWords;            // lower case
    std::vector<FileKind> kinds;            // any of them; empty: every kind
    std::optional<int> rootKey;

    bool empty() const noexcept { return nameWords.isEmpty() && kinds.empty() && ! rootKey.has_value(); }
};

/** `middleCIsC3`: the user's note-name convention (C3 = 60, the analysis area's default). */
Query parseQuery (const juce::String& text, bool middleCIsC3 = true);

/** The root key a file name gives (the analysis area's file-name grammar), or none. */
std::optional<int> rootKeyOfName (const juce::String& fileName, bool middleCIsC3 = true);

/** A tempo the file name gives: a number 40…300 directly before or after `bpm` (`loop_120bpm`, `120 BPM`), or none. */
std::optional<double> tempoOfName (const juce::String& fileName);

/** Whether an entry matches; `rootKey` is what is known of the file beyond its name (header or cache), if anything. */
bool matches (const Query&, const Entry&, std::optional<int> knownRootKey = {}, bool middleCIsC3 = true);

//==============================================================================
/** The browser's places (PLAN.md, Browser): kept in the user's settings, never in the session. */
struct Places
{
    std::vector<juce::File> favourites;     // folders the user added, in their order
    juce::File factory;                     // the factory pack's folder, when installed
    std::vector<juce::File> recentFiles;    // audio, newest first
    std::vector<juce::File> recentInstruments;

    static constexpr int maxRecent = 20;

    /** Message thread: a file opened or previewed, to the front of its recent list (deduplicated, capped). */
    void noteUsed (const juce::File&);
    void addFavourite (const juce::File& folder);
    void removeFavourite (const juce::File& folder);

    /** Every folder a search walks: the favourites, then the factory folder, each once. */
    std::vector<juce::File> searchRoots() const;

    juce::String toXmlString() const;
    /** Unknown elements are ignored; a damaged text gives no places. */
    static Places fromXmlString (const juce::String&);

    bool operator== (const Places&) const = default;
};

/**
    The user's cache folder for Agate: $XDG_CACHE_HOME (else ~/.cache) on Linux, ~/Library/Caches on
    macOS, %LOCALAPPDATA% on Windows, then Myzel Audio/Agate: zip::cacheRoot(), shared with the
    extracted entries and the embedded samples. Nothing there is needed: deleting it loses only time.
*/
juce::File userCacheFolder();

} // namespace agate::formats::browser
