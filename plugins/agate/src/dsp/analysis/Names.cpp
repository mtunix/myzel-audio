#include "dsp/analysis/Names.h"

namespace agate::analysis
{

using juce::juce_wchar;

namespace
{
    constexpr juce_wchar protectedMinus = 0x2212;
    constexpr juce_wchar sharpSign = 0x266F, flatSign = 0x266D;

    bool isSeparator (juce_wchar c) noexcept
    {
        return juce::CharacterFunctions::isWhitespace (c) || juce::String ("_-.,;()[]{}+=~").containsChar (c);
    }

    bool isNoteLetter (juce_wchar c) noexcept { return (c >= 'A' && c <= 'G') || (c >= 'a' && c <= 'g'); }
    bool isDigit (juce_wchar c) noexcept { return c >= '0' && c <= '9'; }
    bool isAccidental (juce_wchar c) noexcept { return c == '#' || c == sharpSign || c == 'b' || c == flatSign || c == 's'; }

    /** A letter (with an optional accidental) ending at `end` that starts the name or follows a separator. */
    bool noteLetterEndsAt (const std::u32string& s, std::ptrdiff_t end)
    {
        auto startsToken = [&] (std::ptrdiff_t i) { return i == 0 || isSeparator ((juce_wchar) s[(std::size_t) i - 1]); };
        if (end < 0)
            return false;
        if (isNoteLetter ((juce_wchar) s[(std::size_t) end]) && startsToken (end))
            return true;
        return end >= 1 && isAccidental ((juce_wchar) s[(std::size_t) end]) && isNoteLetter ((juce_wchar) s[(std::size_t) end - 1]) && startsToken (end - 1);
    }

    std::optional<NoteToken> noteToken (const juce::String& t)
    {
        const auto s = t.toUTF32();
        const auto n = (int) t.length();
        if (n < 2 || ! isNoteLetter (s[0]))
            return std::nullopt;
        int pos = 1;
        int accidental = 0;
        if (pos < n && (s[pos] == '#' || s[pos] == sharpSign))
            accidental = 1, ++pos;
        else if (pos < n && (s[pos] == 'b' || s[pos] == flatSign))
            accidental = -1, ++pos;
        else if (pos < n && s[pos] == 's' && pos + 1 < n && (isDigit (s[pos + 1]) || s[pos + 1] == '-' || s[pos + 1] == protectedMinus))
            accidental = 1, ++pos;
        bool negative = false;
        if (pos < n && (s[pos] == '-' || s[pos] == protectedMinus))
            negative = true, ++pos;
        const auto digits = n - pos;
        if (digits < 1 || digits > 2)
            return std::nullopt;
        int octave = 0;
        for (int i = pos; i < n; ++i)
        {
            if (! isDigit (s[i]))
                return std::nullopt;
            octave = octave * 10 + (int) (s[i] - '0');
        }
        if (negative)
            octave = -octave;
        static constexpr int classes[] = { 9, 11, 0, 2, 4, 5, 7 };     // A … G
        const auto pc = classes[juce::CharacterFunctions::toLowerCase (s[0]) - 'a'] + accidental;
        NoteToken token;
        const auto c3 = (octave + 2) * 12 + pc, c4 = (octave + 1) * 12 + pc;
        token.c3 = (c3 >= 0 && c3 <= 127) ? c3 : -1;
        token.c4 = (c4 >= 0 && c4 <= 127) ? c4 : -1;
        if (token.c3 < 0 && token.c4 < 0)
            return std::nullopt;
        return token;
    }

    std::optional<int> numberToken (const juce::String& t)
    {
        if (t.length() < 1 || t.length() > 3 || ! t.containsOnly ("0123456789"))
            return std::nullopt;
        return t.getIntValue();
    }

    /** A number beside a tempo word, or after a take, copy or round-robin word, counts something other than a key. */
    bool countsSomethingElse (const std::vector<juce::String>& tokens, std::size_t i)
    {
        static const juce::StringArray tempo { "bpm", "tempo" };
        static const juce::StringArray counters { "take", "tk", "copy", "rr", "round", "robin", "var", "variation", "version", "ver", "alt" };
        const auto previous = i > 0 ? tokens[i - 1].toLowerCase() : juce::String();
        const auto next = i + 1 < tokens.size() ? tokens[i + 1].toLowerCase() : juce::String();
        return tempo.contains (previous) || tempo.contains (next) || counters.contains (previous);
    }

    std::optional<DynamicMark> dynamicToken (const juce::String& t)
    {
        static const char* letters[] = { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" };
        for (int i = 0; i < 8; ++i)
            if (t == letters[i])
                return DynamicMark { DynamicMark::Kind::letters, i };
        const auto lower = t.toLowerCase();
        auto prefixed = [&] (const char* prefix, DynamicMark::Kind kind) -> std::optional<DynamicMark>
        {
            const auto rest = lower.fromFirstOccurrenceOf (prefix, false, false);
            if (lower.startsWith (prefix) && rest.isNotEmpty() && rest.length() <= 3 && rest.containsOnly ("0123456789"))
                return DynamicMark { kind, rest.getIntValue() };
            return std::nullopt;
        };
        if (auto m = prefixed ("vel", DynamicMark::Kind::vel))
            return m;
        if (auto m = prefixed ("v", DynamicMark::Kind::v))
            return m;
        return prefixed ("l", DynamicMark::Kind::l);
    }
}

std::vector<juce::String> nameTokens (const juce::String& stem)
{
    std::u32string s;
    for (auto c : stem)
        s.push_back ((char32_t) c);

    for (std::size_t i = 1; i + 1 < s.size(); ++i)
        if (s[i] == '-' && isDigit ((juce_wchar) s[i + 1]) && noteLetterEndsAt (s, (std::ptrdiff_t) i - 1))
            s[i] = (char32_t) protectedMinus;

    std::vector<juce::String> tokens;
    juce::String current;
    for (auto c : s)
    {
        if (isSeparator ((juce_wchar) c))
        {
            if (current.isNotEmpty())
                tokens.push_back (current);
            current.clear();
        }
        else
            current += juce::String::charToString ((juce_wchar) c);
    }
    if (current.isNotEmpty())
        tokens.push_back (current);
    return tokens;
}

ParsedName parseName (const juce::String& fileName)
{
    ParsedName out;
    auto stem = fileName.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
    if (stem.containsChar ('.'))
        stem = stem.upToLastOccurrenceOf (".", false, false);
    out.tokens = nameTokens (stem);

    for (std::size_t i = 0; i < out.tokens.size(); ++i)
    {
        const auto& t = out.tokens[i];
        if (auto note = noteToken (t))
        {
            out.note = note;
            ++out.noteTokens;
            continue;
        }
        const auto afterVel = i > 0 && out.tokens[i - 1].equalsIgnoreCase ("vel");
        if (auto number = numberToken (t))
        {
            if (afterVel && *number >= 1 && *number <= 127)
                out.dynamic = DynamicMark { DynamicMark::Kind::vel, *number };
            else if (t.length() >= 2 && *number >= 12 && *number <= 127 && ! countsSomethingElse (out.tokens, i))
            {
                out.numbers.push_back (*number);
                out.numberPositions.push_back ((int) i);
            }
            continue;
        }
        if (auto mark = dynamicToken (t))
            out.dynamic = mark;
    }
    return out;
}

namespace
{
    /** "92.5" as a tempo: two or three digits, at most one point, which has digits either side; a point around it separates. */
    std::optional<double> tempoOf (const juce::String& text)
    {
        const auto digits = text.trimCharactersAtStart (".").trimCharactersAtEnd (".");
        const auto whole = digits.upToFirstOccurrenceOf (".", false, false);
        const auto wellFormed = whole.length() >= 2 && whole.length() <= 3 && digits.indexOfChar ('.') == digits.lastIndexOfChar ('.');
        const auto bpm = digits.getDoubleValue();
        return wellFormed && bpm >= 40.0 && bpm <= 300.0 ? std::optional<double> (bpm) : std::nullopt;
    }
} // namespace

std::optional<double> tempoOfName (const juce::String& fileName)
{
    const auto name = juce::File::createFileWithoutCheckingPath (fileName).getFileNameWithoutExtension().toLowerCase();
    const auto isNumber = [&] (int i) { return juce::CharacterFunctions::isDigit (name[i]) || name[i] == '.'; };
    const auto isGap = [&] (int i) { return i >= 0 && juce::String (" _-").containsChar (name[i]); };

    for (int at = name.indexOf ("bpm"); at >= 0; at = name.indexOf (at + 1, "bpm"))
    {
        const auto end = isGap (at - 1) ? at - 1 : at;
        auto begin = end;
        while (begin > 0 && isNumber (begin - 1))
            --begin;
        if (const auto before = tempoOf (name.substring (begin, end)))
            return before;

        const auto from = isGap (at + 3) ? at + 4 : at + 3;
        auto to = from;
        while (to < name.length() && isNumber (to))
            ++to;
        if (const auto after = tempoOf (name.substring (from, to)))
            return after;
    }
    return std::nullopt;
}

} // namespace agate::analysis
