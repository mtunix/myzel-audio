#include "common/manual/Markdown.h"
#include "common/manual/Scan.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace myzel::manual
{
namespace
{

using scan::isBlank;
using scan::matching;
using scan::trim;

bool isAsciiAlnum (char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool isAsciiPunct (char c)
{
    return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
}

constexpr char32_t replacement = 0xfffd;

// A malformed sequence reads as one U+FFFD, which no anchor keeps, and never swallows the byte after it.
char32_t decode (std::string_view s, std::size_t& i)
{
    const auto b = (unsigned char) s[i];
    if (b < 0x80)
    {
        ++i;
        return b;
    }
    const std::size_t extra = b >= 0xf8 ? 0 : b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : b >= 0xc2 ? 1 : 0;
    std::size_t k = 1;
    while (k <= extra && i + k < s.size() && ((unsigned char) s[i + k] & 0xc0u) == 0x80)
        ++k;
    if (extra == 0 || k <= extra)
    {
        i += k;
        return replacement;
    }
    char32_t cp = b & (0x3fu >> extra);
    for (k = 1; k <= extra; ++k)
        cp = (cp << 6) | ((unsigned char) s[i + k] & 0x3fu);
    i += extra + 1;
    return cp;
}

void encode (char32_t cp, std::string& out)
{
    if (cp < 0x80)
        out += (char) cp;
    else if (cp < 0x800)
    {
        out += (char) (0xc0 | (cp >> 6));
        out += (char) (0x80 | (cp & 0x3f));
    }
    else if (cp < 0x10000)
    {
        out += (char) (0xe0 | (cp >> 12));
        out += (char) (0x80 | ((cp >> 6) & 0x3f));
        out += (char) (0x80 | (cp & 0x3f));
    }
    else
    {
        out += (char) (0xf0 | (cp >> 18));
        out += (char) (0x80 | ((cp >> 12) & 0x3f));
        out += (char) (0x80 | ((cp >> 6) & 0x3f));
        out += (char) (0x80 | (cp & 0x3f));
    }
}

// JavaScript's toLowerCase for the scripts a manual may use: Latin, Greek, Cyrillic.
char32_t lower (char32_t c)
{
    if (c < 0x80)
        return (c >= 'A' && c <= 'Z') ? c + 32 : c;
    if (c >= 0xc0 && c <= 0xde && c != 0xd7)
        return c + 32;
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14a && c <= 0x177))
        return (c % 2 == 0) ? c + 1 : c;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17e))
        return (c % 2 == 1) ? c + 1 : c;
    if (c == 0x178)
        return 0xff;
    if (c >= 0x391 && c <= 0x3a9 && c != 0x3a2)
        return c + 32;
    if (c >= 0x410 && c <= 0x42f)
        return c + 32;
    if (c >= 0x400 && c <= 0x40f)
        return c + 80;
    if (c == 0x386)
        return 0x3ac;
    if ((c >= 0x388 && c <= 0x38a))
        return c + 37;
    if (c == 0x38c)
        return 0x3cc;
    if (c == 0x38e || c == 0x38f)
        return c + 63;
    if (c == 0x1e9e)
        return 0xdf;
    if ((c >= 0x1e00 && c <= 0x1e95) || (c >= 0x1ea0 && c <= 0x1eff))
        return (c % 2 == 0) ? c + 1 : c;
    if (c == 0x2126)
        return 0x3c9;
    if (c == 0x212a)
        return 'k';
    if (c == 0x212b)
        return 0xe5;
    return c;
}

// What GitHub's slugger drops beyond ASCII: everything but letters, marks, decimal digits and connector
// punctuation, approximated by the blocks that hold such characters. Exact for Latin-1.
bool droppedBeyondAscii (char32_t c)
{
    if (c >= 0xa0 && c <= 0xbf)
        return ! (c == 0xaa || c == 0xb5 || c == 0xba);
    if (c == 0xd7 || c == 0xf7)
        return true;
    if (c >= 0x2000 && c <= 0x206f)
        return ! (c == 0x203f || c == 0x2040 || c == 0x2054);
    if (c >= 0x2070 && c <= 0x209f)
        return ! (c == 0x2071 || c == 0x207f || (c >= 0x2090 && c <= 0x209c));
    if (c >= 0x20a0 && c <= 0x20cf)
        return true;
    if (c >= 0x2100 && c <= 0x214f)
    {
        // The letterlike block's symbols; its letters (Ω, K, Å, ℓ, …) stay.
        static constexpr char32_t symbols[] = { 0x2100, 0x2101, 0x2103, 0x2104, 0x2105, 0x2106, 0x2108, 0x2109, 0x2114,
                                                0x2116, 0x2117, 0x2118, 0x211e, 0x211f, 0x2120, 0x2121, 0x2122, 0x2123,
                                                0x2125, 0x2127, 0x2129, 0x212e, 0x213a, 0x213b, 0x2140, 0x2141, 0x2142,
                                                0x2143, 0x2144, 0x214a, 0x214b, 0x214c, 0x214d, 0x214f };
        return std::find (std::begin (symbols), std::end (symbols), c) != std::end (symbols);
    }
    if (c >= 0x2150 && c <= 0x2bff)
        return true;
    if ((c >= 0x3000 && c <= 0x3004) || (c >= 0x3008 && c <= 0x3020) || c == 0x3030)
        return true;
    if (c >= 0xfff0 && c <= 0xffff)
        return true;
    return c >= 0x1f000 && c <= 0x1faff;
}

std::size_t closingBacktickRun (std::string_view s, std::size_t from, std::size_t length)
{
    for (auto i = from; i < s.size();)
    {
        if (s[i] != '`')
        {
            ++i;
            continue;
        }
        auto end = i;
        while (end < s.size() && s[end] == '`')
            ++end;
        if (end - i == length)
            return i;
        i = end;
    }
    return std::string_view::npos;
}

bool spaceOrEdge (std::string_view s, std::size_t i, int offset)
{
    const auto at = (std::ptrdiff_t) i + offset;
    return at < 0 || at >= (std::ptrdiff_t) s.size() || s[(std::size_t) at] == ' ' || s[(std::size_t) at] == '\t';
}

// The bold names of a table's first cell: "**Detect Low**, **High**" holds two.
std::vector<std::string> boldNames (std::string_view cell)
{
    std::vector<std::string> names;
    for (std::size_t i = 0; i < cell.size();)
    {
        const auto open = cell.find ("**", i);
        if (open == std::string_view::npos)
            break;
        const auto close = cell.find ("**", open + 2);
        if (close == std::string_view::npos)
            break;
        names.push_back (plainText (cell.substr (open + 2, close - open - 2)));
        i = close + 2;
    }
    return names;
}

// plainText's rule for one '*', '~' or '_': whether it is text rather than markup.
bool delimiterIsText (std::string_view s, std::size_t i)
{
    const char c = s[i];
    if (c == '_')
    {
        // Within a word, as in snake_case, an underscore is text.
        const bool inWord = i > 0 && i + 1 < s.size() && isAsciiAlnum (s[i - 1]) && isAsciiAlnum (s[i + 1]);
        return inWord || (spaceOrEdge (s, i, -1) && spaceOrEdge (s, i, 1));
    }
    // A delimiter touches text on one side; a lone '*' between spaces is text.
    return spaceOrEdge (s, i, -1) && spaceOrEdge (s, i, 1) && (i + 1 >= s.size() || s[i + 1] != c);
}

std::size_t runEnd (std::string_view s, std::size_t i)
{
    auto end = i;
    while (end < s.size() && s[end] == s[i])
        ++end;
    return end;
}

// Whether a later run of the delimiter can close the emphasis an opener here starts: two or more for bold, one or
// three or more for italic, touching text on its left.
bool closerAhead (std::string_view s, std::size_t from, char c, bool bold)
{
    for (auto k = from; k < s.size();)
    {
        if (s[k] == '\\')
        {
            k += 2;
            continue;
        }
        if (s[k] != c)
        {
            ++k;
            continue;
        }
        const auto end = runEnd (s, k);
        const auto n = end - k;
        if ((n > 1 || ! delimiterIsText (s, k)) && ! spaceOrEdge (s, k, -1) && (bold ? n >= 2 : n != 2))
            return true;
        k = end;
    }
    return false;
}

void emit (Inline& out, std::string_view text, bool bold, bool italic, bool code)
{
    if (text.empty())
        return;
    if (code)
        bold = italic = false;
    if (! out.empty() && out.back().bold == bold && out.back().italic == italic && out.back().code == code)
        out.back().text.append (text);
    else
        out.push_back ({ std::string (text), bold, italic, code });
}

// Every character plainText keeps is emitted, in order, and nothing else: only the style is added.
void parseInto (std::string_view s, Inline& out, bool bold, bool italic)
{
    for (std::size_t i = 0; i < s.size();)
    {
        const char c = s[i];
        if (c == '\\' && i + 1 < s.size() && isAsciiPunct (s[i + 1]))
        {
            emit (out, s.substr (i + 1, 1), bold, italic, false);
            i += 2;
        }
        else if (c == '`')
        {
            const auto run = runEnd (s, i);
            const auto close = closingBacktickRun (s, run, run - i);
            if (close == std::string_view::npos)
            {
                emit (out, s.substr (i, run - i), bold, italic, false);
                i = run;
                continue;
            }
            auto code = s.substr (run, close - run);
            if (code.size() >= 2 && code.front() == ' ' && code.back() == ' ' && ! isBlank (code))
                code = code.substr (1, code.size() - 2);
            emit (out, code, bold, italic, true);
            i = close + (run - i);
        }
        else if (c == '[' || (c == '!' && i + 1 < s.size() && s[i + 1] == '['))
        {
            const auto open = c == '[' ? i : i + 1;
            const auto close = matching (s, open, '[', ']');
            if (close == std::string_view::npos)
            {
                emit (out, s.substr (i, 1), bold, italic, false);
                ++i;
                continue;
            }
            parseInto (s.substr (open + 1, close - open - 1), out, bold, italic);
            i = close + 1;
            if (i < s.size() && (s[i] == '(' || s[i] == '['))
            {
                const auto end = matching (s, i, s[i], s[i] == '(' ? ')' : ']');
                if (end != std::string_view::npos)
                    i = end + 1;
            }
        }
        else if (c == '<' && i + 1 < s.size() && (std::isalpha ((unsigned char) s[i + 1]) || s[i + 1] == '/'))
        {
            const auto close = s.find ('>', i);
            if (close == std::string_view::npos)
            {
                emit (out, s.substr (i, 1), bold, italic, false);
                ++i;
                continue;
            }
            const auto inner = s.substr (i + 1, close - i - 1);
            if (inner.find (':') != std::string_view::npos && inner.find (' ') == std::string_view::npos)
                emit (out, inner, bold, italic, false);  // an autolink shows its address
            i = close + 1;
        }
        else if (c == '*' || c == '~' || c == '_')
        {
            const auto end = runEnd (s, i);
            const auto n = end - i;
            if (n == 1 && delimiterIsText (s, i))
                emit (out, s.substr (i, 1), bold, italic, false);
            else if (c != '~')
            {
                // A run closes what is open, else opens what a later run closes; strikethrough styles nothing.
                const bool canClose = ! spaceOrEdge (s, i, -1), canOpen = ! spaceOrEdge (s, end - 1, 1);
                const auto toggle = [&] (bool& on, bool wantsBold)
                {
                    if (on && canClose)
                        on = false;
                    else if (! on && canOpen && closerAhead (s, end, c, wantsBold))
                        on = true;
                };
                if (n >= 2)
                    toggle (bold, true);
                if (n != 2)
                    toggle (italic, false);
            }
            i = end;
        }
        else
        {
            emit (out, s.substr (i, 1), bold, italic, false);
            ++i;
        }
    }
}

} // namespace

Inline parseInline (std::string_view s)
{
    Inline out;
    parseInto (s, out, false, false);
    return out;
}

std::string textOf (const Inline& spans)
{
    std::string out;
    for (const auto& span : spans)
        out += span.text;
    return out;
}

std::string plainText (std::string_view s)
{
    return textOf (parseInline (s));
}

std::optional<Fence> fenceOf (std::string_view line)
{
    const auto indent = line.find_first_not_of (' ');
    if (indent == std::string_view::npos || indent > 3)
        return std::nullopt;
    line.remove_prefix (indent);
    const char marker = line.empty() ? 0 : line.front();
    if (marker != '`' && marker != '~')
        return std::nullopt;
    const auto length = std::min (line.find_first_not_of (marker), line.size());
    if (length < 3)
        return std::nullopt;
    return Fence { marker, length };
}

bool closesFence (const Fence& open, std::string_view line)
{
    const auto f = fenceOf (line);
    return f && f->marker == open.marker && f->length >= open.length
           && isBlank (line.substr (line.find (f->marker) + f->length));
}

std::optional<AtxHeading> atxHeading (std::string_view line)
{
    const auto indent = line.find_first_not_of (' ');
    if (indent == std::string_view::npos || indent > 3)
        return std::nullopt;
    line.remove_prefix (indent);
    const auto hashes = std::min (line.find_first_not_of ('#'), line.size());
    if (hashes < 1 || hashes > 6 || (hashes < line.size() && line[hashes] != ' ' && line[hashes] != '\t'))
        return std::nullopt;
    auto content = trim (line.substr (hashes));
    // A closing run of '#' after a space is not part of the heading.
    const auto lastText = content.find_last_not_of ('#');
    if (lastText == std::string_view::npos)
        content = {};
    else if (lastText + 1 < content.size() && (content[lastText] == ' ' || content[lastText] == '\t'))
        content = trim (content.substr (0, lastText));
    return AtxHeading { (int) hashes, content };
}

std::string slug (std::string_view headingMarkdown)
{
    const auto text = plainText (headingMarkdown);
    std::vector<char32_t> cps;
    for (std::size_t i = 0; i < text.size();)
        cps.push_back (decode (text, i));

    const auto letter = [] (char32_t c)
    {
        if (c < 0x80)
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        return ! droppedBeyondAscii (c) && ! (c >= 0x300 && c <= 0x36f);
    };

    std::string out;
    for (std::size_t i = 0; i < cps.size(); ++i)
    {
        const auto cp = lower (cps[i]);
        if (cp == ' ')
            out += '-';
        else if (cp < 0x80)
        {
            if (isAsciiAlnum ((char) cp) || cp == '-' || cp == '_')
                out += (char) cp;
        }
        else if (cps[i] == 0x130)
        {
            out += 'i';  // JavaScript's toLowerCase: an i and a combining dot above
            encode (0x307, out);
        }
        else if (cps[i] == 0x3a3 && i > 0 && letter (cps[i - 1]) && (i + 1 == cps.size() || ! letter (cps[i + 1])))
            encode (0x3c2, out);  // a final sigma
        else if (! droppedBeyondAscii (cp))
            encode (cp, out);
    }
    return out;
}

bool isDelimiterRow (std::string_view line)
{
    if (line.find ('-') == std::string_view::npos)
        return false;
    const auto cells = tableCells (line);
    return ! cells.empty() && std::all_of (cells.begin(), cells.end(), [] (const std::string& c)
                                           {
                                               auto body = std::string_view (c);
                                               if (! body.empty() && body.front() == ':')
                                                   body.remove_prefix (1);
                                               if (! body.empty() && body.back() == ':')
                                                   body.remove_suffix (1);
                                               return ! body.empty() && body.find_first_not_of ('-') == std::string_view::npos;
                                           });
}

bool rowNamed (std::string_view firstCell, std::string_view name)
{
    if (name.empty())
        return false;
    const auto names = boldNames (firstCell);
    return plainText (firstCell) == name || std::find (names.begin(), names.end(), name) != names.end();
}

std::vector<std::string> tableCells (std::string_view line)
{
    line = trim (line);
    if (! line.empty() && line.front() == '|')
        line.remove_prefix (1);
    if (! line.empty() && line.back() == '|' && (line.size() < 2 || line[line.size() - 2] != '\\'))
        line.remove_suffix (1);

    std::vector<std::string> cells;
    std::string cell;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == '\\' && i + 1 < line.size() && line[i + 1] == '|')
        {
            cell += '|';
            ++i;
        }
        else if (line[i] == '|')
        {
            cells.emplace_back (trim (cell));
            cell.clear();
        }
        else
            cell += line[i];
    }
    cells.emplace_back (trim (cell));
    return cells;
}

Document::Document (std::string_view markdown)
{
    for (std::size_t start = 0; start < markdown.size();)
    {
        auto end = markdown.find ('\n', start);
        if (end == std::string_view::npos)
            end = markdown.size();
        auto line = markdown.substr (start, end - start);
        if (! line.empty() && line.back() == '\r')
            line.remove_suffix (1);
        lines.emplace_back (line);
        start = end + 1;
    }

    std::unordered_map<std::string, int> seen;
    std::optional<Fence> fence;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        if (const auto f = fenceOf (lines[i]))
        {
            if (! fence)
                fence = f;
            else if (closesFence (*fence, lines[i]))
                fence.reset();
            code.push_back (i);
            continue;
        }
        if (fence)
        {
            code.push_back (i);
            continue;
        }
        const auto h = atxHeading (lines[i]);
        if (! h)
            continue;

        // GitHub's slugger: a repeat counts up from its first slug until the name is free.
        const auto base = slug (h->content);
        auto anchor = base;
        while (seen.count (anchor) != 0)
            anchor = base + "-" + std::to_string (++seen[base]);
        seen[anchor] = 0;
        heads.push_back ({ plainText (h->content), h->level, anchor, i });
    }
}

const Heading* Document::find (std::string_view anchor) const
{
    // A heading of no letters has the anchor "", which links nothing.
    if (anchor.empty())
        return nullptr;
    const auto it = std::find_if (heads.begin(), heads.end(), [&] (const Heading& h)
                                  { return h.anchor == anchor; });
    return it == heads.end() ? nullptr : &*it;
}

std::size_t Document::sectionEnd (const Heading& h) const
{
    for (auto it = heads.begin() + (&h - heads.data()) + 1; it != heads.end(); ++it)
        if (it->level <= h.level)
            return it->line;
    return lines.size();
}

std::optional<Section> Document::section (std::string_view anchor) const
{
    const auto* h = find (anchor);
    if (h == nullptr)
        return std::nullopt;

    auto first = h->line + 1;
    auto end = sectionEnd (*h);
    while (first < end && isBlank (lines[first]))
        ++first;
    while (end > first && isBlank (lines[end - 1]))
        --end;

    std::string body;
    for (auto i = first; i < end; ++i)
    {
        body += lines[i];
        if (i + 1 < end)
            body += '\n';
    }
    return Section { h->text, h->level, h->anchor, std::move (body) };
}

std::optional<TableRow> Document::row (std::string_view anchor, std::string_view rowName) const
{
    const auto* h = find (anchor);
    if (h == nullptr)
        return std::nullopt;

    const auto end = sectionEnd (*h);
    const auto isCode = [this] (std::size_t i)
    { return std::binary_search (code.begin(), code.end(), i); };

    for (auto i = h->line + 1; i + 1 < end; ++i)
    {
        if (isCode (i) || lines[i].find ('|') == std::string::npos || ! isDelimiterRow (lines[i + 1]))
            continue;

        std::vector<std::string> headers;
        for (const auto& cell : tableCells (lines[i]))
            headers.push_back (plainText (cell));

        auto j = i + 2;
        for (; j < end && ! isBlank (lines[j]) && lines[j].find ('|') != std::string::npos && ! isCode (j); ++j)
        {
            const auto cells = tableCells (lines[j]);
            if (! rowNamed (cells.front(), rowName))
                continue;

            const auto under = std::find_if (heads.rbegin(), heads.rend(), [i] (const Heading& g)
                                             { return g.line < i; });
            TableRow row { under->text, under->anchor, {} };
            for (std::size_t k = 0; k < headers.size(); ++k)
                row.cells.emplace_back (headers[k], k < cells.size() ? cells[k] : std::string());
            return row;
        }
        i = j - 1;
    }
    return std::nullopt;
}

} // namespace myzel::manual
