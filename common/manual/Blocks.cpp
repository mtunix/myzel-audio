#include "common/manual/Blocks.h"
#include "common/manual/Scan.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <string>

namespace myzel::manual
{
namespace
{

using scan::isBlank;
using scan::matching;
using scan::trim;

std::size_t indentOf (std::string_view line)
{
    std::size_t columns = 0;
    for (const char c : line)
    {
        if (c == ' ')
            ++columns;
        else if (c == '\t')
            columns += 4 - columns % 4;
        else
            break;
    }
    return columns;
}

struct ListMarker
{
    std::size_t indent = 0;
    bool numbered = false;
    int number = 0;
    std::string_view content;
};

std::optional<ListMarker> listMarkerOf (std::string_view line)
{
    const auto indent = indentOf (line);
    const auto body = line.substr (line.find_first_not_of (" \t") == std::string_view::npos ? line.size() : line.find_first_not_of (" \t"));
    if (body.empty())
        return std::nullopt;

    std::size_t markerLength = 0;
    ListMarker m { indent, false, 0, {} };
    if (body[0] == '-' || body[0] == '*' || body[0] == '+')
        markerLength = 1;
    else
    {
        while (markerLength < body.size() && markerLength < 9 && std::isdigit ((unsigned char) body[markerLength]))
            ++markerLength;
        if (markerLength == 0 || markerLength >= body.size() || (body[markerLength] != '.' && body[markerLength] != ')'))
            return std::nullopt;
        m.numbered = true;
        m.number = std::stoi (std::string (body.substr (0, markerLength)));
        ++markerLength;
    }

    if (markerLength < body.size() && body[markerLength] != ' ' && body[markerLength] != '\t')
        return std::nullopt;
    m.content = trim (body.substr (markerLength));
    return m;
}

// "---", "***", "___", spaces allowed between: a thematic break, which the card leaves out (as it does the
// underline of a setext heading, which docs/MANUALS.md keeps out of a manual).
bool isThematicBreak (std::string_view line)
{
    const auto t = trim (line);
    if (t.empty() || (t[0] != '-' && t[0] != '*' && t[0] != '_'))
        return false;
    std::size_t count = 0;
    for (const char c : t)
    {
        if (c == t[0])
            ++count;
        else if (c != ' ' && c != '\t')
            return false;
    }
    return count >= 3;
}

// A paragraph of nothing but images ("![alt](src)", spaces between).
bool onlyImages (std::string_view s)
{
    s = trim (s);
    if (s.empty())
        return false;
    for (std::size_t i = 0; i < s.size();)
    {
        if (s[i] == ' ' || s[i] == '\t')
        {
            ++i;
            continue;
        }
        if (s.compare (i, 2, "![") != 0)
            return false;
        const auto alt = matching (s, i + 1, '[', ']');
        if (alt == std::string_view::npos || alt + 1 >= s.size() || s[alt + 1] != '(')
            return false;
        const auto src = matching (s, alt + 1, '(', ')');
        if (src == std::string_view::npos)
            return false;
        i = src + 1;
    }
    return true;
}

std::string lower (std::string_view s)
{
    std::string out (s);
    std::transform (out.begin(), out.end(), out.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return out;
}

// What a row's first cell holds besides its bold names ("(0 – 120 %)", "(Voice)", "to \"name\""), without the commas
// and spaces between names.
Inline besidesNames (std::string_view firstCell)
{
    Inline rest;
    for (auto& span : parseInline (firstCell))
        if (! span.bold)
            rest.push_back (std::move (span));

    const auto separator = [] (char c) { return c == ' ' || c == ',' || c == ';'; };
    while (! rest.empty())
    {
        auto& t = rest.front().text;
        t.erase (0, std::min (t.size(), (size_t) (std::find_if_not (t.begin(), t.end(), separator) - t.begin())));
        if (! t.empty())
            break;
        rest.erase (rest.begin());
    }
    while (! rest.empty())
    {
        auto& t = rest.back().text;
        while (! t.empty() && separator (t.back()))
            t.pop_back();
        if (! t.empty())
            break;
        rest.pop_back();
    }
    return rest;
}

// "(0 – 120 %)", "(Off, 20 Hz … 1 kHz)", "(By machine, Desk, Class A, Valve)"; not "(Voice)" or "(toolbar)".
bool looksLikeRange (std::string_view s)
{
    return std::any_of (s.begin(), s.end(), [] (char c) { return std::isdigit ((unsigned char) c) || c == ','; })
           || s.find ("\xe2\x80\xa6") != std::string_view::npos    // …
           || s.find ("\xe2\x80\x93") != std::string_view::npos;   // –
}

class Parser
{
public:
    explicit Parser (std::string_view markdown)
    {
        for (std::size_t start = 0; start <= markdown.size();)
        {
            auto end = markdown.find ('\n', start);
            if (end == std::string_view::npos)
                end = markdown.size();
            auto line = markdown.substr (start, end - start);
            if (! line.empty() && line.back() == '\r')
                line.remove_suffix (1);
            lines.push_back (line);
            start = end + 1;
        }
    }

    std::vector<Block> run()
    {
        for (std::size_t i = 0; i < lines.size(); ++i)
            i = next (i);
        flush();
        return std::move (blocks);
    }

private:
    std::vector<std::string_view> lines;
    std::vector<Block> blocks;

    // The paragraph or item being read: its block, without text yet, and its markdown so far.
    std::optional<Block> open;
    std::string openMarkdown;

    bool inList = false, blankSinceItem = false;
    std::size_t listIndent = 0;
    int itemDepth = 0;
    std::array<std::optional<int>, 2> numbers;  // the last number at each depth, while its run of numbered items lasts

    void flush()
    {
        if (! open)
            return;
        auto block = std::move (*open);
        open.reset();

        if (block.kind == Block::Kind::paragraph && onlyImages (openMarkdown))
        {
            Block link;
            link.kind = Block::Kind::fullManual;
            link.link = Block::Link::picture;
            link.depth = block.depth;
            blocks.push_back (std::move (link));
            return;
        }

        block.text = parseInline (trim (openMarkdown));
        if (! textOf (block.text).empty() || block.kind == Block::Kind::item)
            blocks.push_back (std::move (block));
    }

    void endList()
    {
        inList = false;
        blankSinceItem = false;
        numbers = {};
    }

    void openParagraph (std::string_view text, int depth)
    {
        open = Block {};
        open->depth = depth;
        openMarkdown = std::string (trim (text));
    }

    std::size_t next (std::size_t i)
    {
        const auto line = lines[i];

        if (isBlank (line))
        {
            flush();
            if (inList)
                blankSinceItem = true;
            return i;
        }

        if (const auto fence = fenceOf (line))
        {
            flush();
            endList();
            // Code lines as they are, one per line; the card wraps one only where it is wider than the card.
            Block code;
            std::string text;
            auto j = i + 1;
            for (; j < lines.size() && ! closesFence (*fence, lines[j]); ++j)
            {
                if (j > i + 1)
                    text += '\n';
                text += lines[j];
            }
            if (! isBlank (text))
            {
                code.text.push_back ({ text, false, false, true });
                blocks.push_back (std::move (code));
            }
            return std::min (j, lines.size() - 1);
        }

        if (trim (line).substr (0, 4) == "<!--")
        {
            flush();
            auto j = i;
            while (j < lines.size() && lines[j].find ("-->") == std::string_view::npos)
                ++j;
            return std::min (j, lines.size() - 1);
        }

        if (const auto heading = atxHeading (line))
        {
            flush();
            endList();
            Block b;
            b.kind = Block::Kind::heading;
            b.level = heading->level;
            b.text = parseInline (heading->content);
            blocks.push_back (std::move (b));
            return i;
        }

        if (line.find ('|') != std::string_view::npos && i + 1 < lines.size() && isDelimiterRow (lines[i + 1]))
        {
            flush();
            endList();
            return table (i);
        }

        if (isThematicBreak (line))
        {
            flush();
            endList();
            return i;
        }

        if (const auto marker = listMarkerOf (line))
        {
            item (*marker);
            return i;
        }

        auto text = line;
        if (const auto t = trim (line); ! t.empty() && t[0] == '>' && indentOf (line) <= 3)
        {
            // A quote reads as a paragraph of its text.
            text = t.substr (1);
            if (isBlank (text))
            {
                flush();
                return i;
            }
        }

        if (open)
        {
            openMarkdown += ' ';
            openMarkdown += trim (text);
            return i;
        }

        if (inList && blankSinceItem && indentOf (line) >= listIndent + 2)
        {
            openParagraph (text, std::min (itemDepth + 1, 2));
            return i;
        }

        endList();
        openParagraph (text, 0);
        return i;
    }

    void item (const ListMarker& m)
    {
        flush();
        if (! inList)
        {
            inList = true;
            listIndent = m.indent;
            numbers = {};
        }

        // One level of nesting; anything deeper reads at the second level.
        const int depth = m.indent >= listIndent + 2 ? 1 : 0;
        if (depth == 0)
            numbers[1].reset();

        Block b;
        b.kind = Block::Kind::item;
        b.depth = depth;
        auto& number = numbers[(std::size_t) depth];
        if (m.numbered)
        {
            number = number ? *number + 1 : m.number;
            b.marker = std::to_string (*number) + ".";
        }
        else
            number.reset();

        itemDepth = depth;
        blankSinceItem = false;
        open = std::move (b);
        openMarkdown = std::string (m.content);
    }

    std::size_t table (std::size_t i)
    {
        std::vector<std::vector<Cell>> rows;
        const auto toRow = [] (std::string_view line, std::size_t width)
        {
            std::vector<Cell> row;
            auto cells = tableCells (line);
            cells.resize (width);
            for (auto& c : cells)
            {
                auto text = parseInline (c);
                row.push_back ({ std::move (c), std::move (text) });
            }
            return row;
        };

        const auto width = tableCells (lines[i]).size();
        rows.push_back (toRow (lines[i], width));
        auto j = i + 2;
        for (; j < lines.size() && ! isBlank (lines[j]) && lines[j].find ('|') != std::string_view::npos; ++j)
            rows.push_back (toRow (lines[j], width));

        Block b;
        b.kind = width > maxTableColumns ? Block::Kind::fullManual : Block::Kind::table;
        b.link = Block::Link::table;
        b.rows = std::move (rows);
        blocks.push_back (std::move (b));
        return j - 1;
    }
};

} // namespace

std::string Block::linkText() const
{
    return link == Link::picture ? "Picture in the full manual" : "Table in the full manual";
}

std::vector<Block> parseBlocks (std::string_view sectionMarkdown)
{
    return Parser (sectionMarkdown).run();
}

std::vector<Block> rowBlocks (const TableRow& row)
{
    std::vector<Block> blocks;
    const auto& cells = row.cells;
    if (cells.size() < 2)
        return blocks;

    auto description = cells.size() - 1;
    auto rangeColumn = false;
    for (std::size_t k = 1; k < cells.size(); ++k)
    {
        const auto header = lower (trim (cells[k].first));
        if (header == "what it does")
            description = k;
        rangeColumn = rangeColumn || header == "range";
    }

    // The first cell's text besides the name: a range in parentheses where the table has no Range column (the
    // family manuals'), else the whole cell as the row's first line ("Threshold (Voice)").
    if (auto rest = besidesNames (cells[0].second); ! rest.empty())
    {
        const auto text = textOf (rest);
        const auto inParentheses = text.front() == '(' && matching (text, 0, '(', ')') == text.size() - 1;
        Block b;
        if (inParentheses && ! rangeColumn && looksLikeRange (text))
        {
            rest.front().text.erase (0, 1);
            rest.back().text.pop_back();
            b.kind = Block::Kind::definition;
            b.term = "Range";
            b.text = std::move (rest);
        }
        else
            b.text = parseInline (trim (cells[0].second));
        blocks.push_back (std::move (b));
    }

    for (std::size_t k = 1; k < cells.size(); ++k)
    {
        if (k == description || isBlank (cells[k].second))
            continue;
        Block b;
        b.kind = Block::Kind::definition;
        b.term = cells[k].first;
        b.text = parseInline (cells[k].second);
        blocks.push_back (std::move (b));
    }

    if (! isBlank (cells[description].second))
    {
        Block b;
        b.text = parseInline (cells[description].second);
        blocks.push_back (std::move (b));
    }
    return blocks;
}

std::string plainTextOf (const std::vector<Block>& blocks)
{
    std::string out;
    const auto line = [&out] (const std::string& text)
    {
        if (! out.empty())
            out += '\n';
        out += text;
    };

    for (const auto& b : blocks)
    {
        switch (b.kind)
        {
            case Block::Kind::paragraph:
            case Block::Kind::heading:
                line (textOf (b.text));
                break;
            case Block::Kind::item:
                line ((b.marker.empty() ? std::string ("\xe2\x80\xa2") : b.marker) + " " + textOf (b.text));
                break;
            case Block::Kind::definition:
                line (b.term.empty() ? textOf (b.text) : b.term + ": " + textOf (b.text));
                break;
            case Block::Kind::table:
                for (const auto& row : b.rows)
                {
                    std::string text;
                    for (const auto& cell : row)
                        if (const auto t = textOf (cell.text); ! t.empty())
                            text += (text.empty() ? "" : "; ") + t;
                    line (text);
                }
                break;
            case Block::Kind::fullManual:
                line (b.linkText());
                break;
        }
    }
    return out;
}

} // namespace myzel::manual
