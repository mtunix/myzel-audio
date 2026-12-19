#include "formats/BrowserFiles.h"

#include "dsp/analysis/Names.h"
#include "formats/PackZip.h"

#include <algorithm>

namespace agate::formats::browser
{

namespace
{
    struct KindName
    {
        const char* extension;
        FileKind kind;
    };

    constexpr KindName extensions[] = {
        { "wav", FileKind::wav },
        { "wave", FileKind::wav },
        { "aif", FileKind::aiff },
        { "aiff", FileKind::aiff },
        { "aifc", FileKind::aiff },
        { "flac", FileKind::flac },
        { "ogg", FileKind::ogg },
        { "oga", FileKind::ogg },
        { "agate", FileKind::agate },
        { "agatepack", FileKind::agatepack },
        { "sfz", FileKind::sfz },
        { "sf2", FileKind::sf2 },
        { "sf3", FileKind::sf3 },
        { "dspreset", FileKind::dspreset },
        { "dslibrary", FileKind::dslibrary },
        { "multisample", FileKind::multisample },
    };

    /** A query word that names kinds, or nothing. */
    std::vector<FileKind> kindsOfWord (juce::String word)
    {
        word = word.toLowerCase();
        if (word.startsWith ("type:"))
            word = word.substring (5);

        if (word == "audio")
            return { FileKind::wav, FileKind::aiff, FileKind::flac, FileKind::ogg };
        if (word == "instrument" || word == "instruments")
            return { FileKind::agate, FileKind::agatepack, FileKind::sfz, FileKind::sf2, FileKind::sf3, FileKind::dspreset, FileKind::dslibrary,
                     FileKind::multisample };
        if (word == "ds")
            return { FileKind::dspreset, FileKind::dslibrary };
        if (word == "multi")
            return { FileKind::multisample };
        if (word == "pack")
            return { FileKind::agatepack };
        if (word == "sf")
            return { FileKind::sf2, FileKind::sf3 };

        for (const auto& e : extensions)
            if (word == e.extension)
                return { e.kind };
        return {};
    }

    /** `C3`, `F#2`, `Bb-1`, `key:60`: the key, or none. A bare number is a name word, never a key. */
    std::optional<int> keyOfWord (const juce::String& word, bool middleCIsC3)
    {
        if (word.startsWithIgnoreCase ("key:"))
        {
            const auto rest = word.substring (4);
            if (rest.containsOnly ("0123456789") && rest.isNotEmpty())
            {
                const auto n = rest.getIntValue();
                return n >= 0 && n <= 127 ? std::optional<int> (n) : std::nullopt;
            }
            return keyOfWord (rest, middleCIsC3);
        }

        static const juce::String letters = "cdefgab";
        static constexpr int semitones[] = { 0, 2, 4, 5, 7, 9, 11 };
        const auto lower = word.toLowerCase();
        const auto letter = letters.indexOfChar (lower[0]);
        if (letter < 0 || lower.length() < 2)
            return std::nullopt;

        int i = 1, key = semitones[letter];
        if (lower[i] == '#')
            ++key, ++i;
        else if (lower[i] == 'b' && i + 1 < lower.length())
            --key, ++i;

        const auto octaveText = lower.substring (i);
        if (octaveText.isEmpty() || ! octaveText.trimCharactersAtStart ("-").containsOnly ("0123456789") || octaveText.trimCharactersAtStart ("-").isEmpty())
            return std::nullopt;

        const auto octave = octaveText.getIntValue();
        const auto n = key + 12 * (octave + (middleCIsC3 ? 2 : 1));
        return n >= 0 && n <= 127 ? std::optional<int> (n) : std::nullopt;
    }

    void moveToFront (std::vector<juce::File>& list, const juce::File& f, int cap)
    {
        std::erase (list, f);
        list.insert (list.begin(), f);
        if ((int) list.size() > cap)
            list.resize ((size_t) cap);
    }
}

FileKind kindOfName (const juce::String& fileName) noexcept
{
    const auto dot = fileName.lastIndexOfChar ('.');
    if (dot <= 0)
        return FileKind::other;

    const auto extension = fileName.substring (dot + 1).toLowerCase();
    for (const auto& e : extensions)
        if (extension == e.extension)
            return e.kind;
    return FileKind::other;
}

std::u32string orderKey (const juce::String& name)
{
    // Whitespace below every mark, marks below letters and digits, which compare as their upper case and value.
    constexpr char32_t space = 1, mark = 2, word = 0x200000;
    std::u32string key;
    key.reserve ((size_t) name.length() + 8);

    auto p = name.getCharPointer().findEndOfWhitespace();
    while (! p.isEmpty())
    {
        if (p.isWhitespace())
        {
            key.push_back (space);
            p = p.findEndOfWhitespace();
        }
        else if (p.isDigit())
        {
            int zeros = 0;
            while (*p == '0')
            {
                ++zeros;
                ++p;
            }
            std::u32string digits;
            while (p.isDigit())
                digits.push_back (word + (char32_t) p.getAndAdvance());
            key.push_back (word + U'0');
            key.push_back (word + (char32_t) digits.size());
            key += digits;
            key.push_back (word + (char32_t) zeros);
        }
        else
        {
            const auto c = p.getAndAdvance();
            key.push_back (juce::CharacterFunctions::isLetterOrDigit (c) ? word + (char32_t) juce::CharacterFunctions::toUpperCase (c)
                                                                         : mark + (char32_t) c);
        }
    }
    return key;
}

juce::String tagOf (FileKind kind)
{
    switch (kind)
    {
        case FileKind::wav: return "WAV";
        case FileKind::aiff: return "AIFF";
        case FileKind::flac: return "FLAC";
        case FileKind::ogg: return "OGG";
        case FileKind::agate: return "AGATE";
        case FileKind::agatepack: return "PACK";
        case FileKind::sfz: return "SFZ";
        case FileKind::sf2: return "SF2";
        case FileKind::sf3: return "SF3";
        case FileKind::dspreset:
        case FileKind::dslibrary: return "DS";
        case FileKind::multisample: return "MULTI";
        case FileKind::folder:
        case FileKind::other: break;
    }
    return {};
}

bool isAudio (FileKind k) noexcept
{
    return k == FileKind::wav || k == FileKind::aiff || k == FileKind::flac || k == FileKind::ogg;
}

bool isInstrument (FileKind k) noexcept
{
    return k != FileKind::folder && k != FileKind::other && ! isAudio (k);
}

//==============================================================================
Query parseQuery (const juce::String& text, bool middleCIsC3)
{
    Query q;
    for (const auto& word : juce::StringArray::fromTokens (text, " \t", "\""))
    {
        const auto w = word.unquoted().trim();
        if (w.isEmpty())
            continue;

        if (auto kinds = kindsOfWord (w); ! kinds.empty())
        {
            for (auto k : kinds)
                if (std::find (q.kinds.begin(), q.kinds.end(), k) == q.kinds.end())
                    q.kinds.push_back (k);
            continue;
        }

        if (const auto key = keyOfWord (w, middleCIsC3))
        {
            q.rootKey = key;
            continue;
        }

        q.nameWords.add (w.toLowerCase());
    }
    return q;
}

std::optional<int> rootKeyOfName (const juce::String& fileName, bool middleCIsC3)
{
    const auto parsed = analysis::parseName (fileName);
    if (! parsed.note.has_value())
        return std::nullopt;

    const auto key = parsed.note->key (middleCIsC3 ? analysis::MiddleC::c3 : analysis::MiddleC::c4);
    return key >= 0 ? std::optional<int> (key) : std::nullopt;
}

std::optional<double> tempoOfName (const juce::String& fileName)
{
    const auto stem = fileName.upToLastOccurrenceOf (".", false, false).toLowerCase();
    const auto tokens = juce::StringArray::fromTokens (stem, " _-.,()[]", "");

    const auto inRange = [] (const juce::String& t) -> std::optional<double>
    {
        if (t.isEmpty() || ! t.containsOnly ("0123456789."))
            return std::nullopt;
        const auto v = t.getDoubleValue();
        return v >= 40.0 && v <= 300.0 ? std::optional<double> (v) : std::nullopt;
    };

    for (int i = 0; i < tokens.size(); ++i)
    {
        const auto& t = tokens[i];
        if (t.endsWith ("bpm"))
        {
            if (const auto v = inRange (t.dropLastCharacters (3)))
                return v;
            if (t == "bpm" && i > 0)
                if (const auto v = inRange (tokens[i - 1]))
                    return v;
            if (t == "bpm" && i + 1 < tokens.size())
                if (const auto v = inRange (tokens[i + 1]))
                    return v;
        }
        else if (t.startsWith ("bpm"))
        {
            if (const auto v = inRange (t.substring (3)))
                return v;
        }
    }
    return std::nullopt;
}

bool matches (const Query& q, const Entry& e, std::optional<int> knownRootKey, bool middleCIsC3)
{
    if (! q.kinds.empty() && std::find (q.kinds.begin(), q.kinds.end(), e.kind) == q.kinds.end())
        return false;

    const auto lower = e.name.toLowerCase();
    for (const auto& w : q.nameWords)
        if (! lower.contains (w))
            return false;

    if (q.rootKey.has_value())
    {
        if (e.kind == FileKind::folder)
            return false;
        const auto key = knownRootKey.has_value() ? knownRootKey : rootKeyOfName (e.name, middleCIsC3);
        if (key != q.rootKey)
            return false;
    }
    return true;
}

//==============================================================================
void Places::noteUsed (const juce::File& f)
{
    const auto kind = kindOfName (f.getFileName());
    if (isAudio (kind))
        moveToFront (recentFiles, f, maxRecent);
    else if (isInstrument (kind))
        moveToFront (recentInstruments, f, maxRecent);
}

void Places::addFavourite (const juce::File& folder)
{
    if (std::find (favourites.begin(), favourites.end(), folder) == favourites.end())
        favourites.push_back (folder);
}

void Places::removeFavourite (const juce::File& folder)
{
    std::erase (favourites, folder);
}

std::vector<juce::File> Places::searchRoots() const
{
    auto roots = favourites;
    if (factory != juce::File() && std::find (roots.begin(), roots.end(), factory) == roots.end())
        roots.push_back (factory);
    return roots;
}

juce::String Places::toXmlString() const
{
    juce::XmlElement root ("BrowserPlaces");
    root.setAttribute ("version", 1);

    const auto add = [&root] (const char* tag, const juce::File& f) { root.createNewChildElement (tag)->setAttribute ("path", f.getFullPathName()); };

    for (const auto& f : favourites)
        add ("Favourite", f);
    if (factory != juce::File())
        add ("Factory", factory);
    for (const auto& f : recentFiles)
        add ("RecentFile", f);
    for (const auto& f : recentInstruments)
        add ("RecentInstrument", f);

    return root.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

Places Places::fromXmlString (const juce::String& text)
{
    Places p;
    const auto xml = juce::parseXML (text);
    if (xml == nullptr || ! xml->hasTagName ("BrowserPlaces"))
        return p;

    for (const auto* child : xml->getChildIterator())
    {
        const auto path = child->getStringAttribute ("path");
        if (! juce::File::isAbsolutePath (path))
            continue;

        const juce::File f (path);
        if (child->hasTagName ("Favourite"))
            p.addFavourite (f);
        else if (child->hasTagName ("Factory"))
            p.factory = f;
        else if (child->hasTagName ("RecentFile") && (int) p.recentFiles.size() < maxRecent)
            p.recentFiles.push_back (f);
        else if (child->hasTagName ("RecentInstrument") && (int) p.recentInstruments.size() < maxRecent)
            p.recentInstruments.push_back (f);
    }
    return p;
}

juce::File userCacheFolder()
{
    // One user cache for Agate: the zip layer's root, where extracted entries and embedded samples live too.
    return zip::cacheRoot();
}

} // namespace agate::formats::browser
