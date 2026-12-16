#pragma once

// A manual section, or one table row, as the blocks the help card draws (common/DESIGN.md, Manual, The
// section view; what a section may use: docs/MANUALS.md). JUCE-free, so the parser is tested without an editor.

#include "common/manual/Markdown.h"

#include <string>
#include <string_view>
#include <vector>

namespace myzel::manual
{

struct Cell
{
    std::string markdown;  // as written, for rowNamed
    Inline text;
};

struct Block
{
    enum class Kind
    {
        paragraph,   // text; a fenced block's lines as code, a '\n' between them
        heading,     // text, level ('#' count)
        item,        // text, marker, depth
        table,       // rows: the header first, every row as wide as the header (up to maxTableColumns)
        definition,  // a table row's column: term, text
        fullManual   // one line that opens the full manual: link, and rows for a table
    };

    enum class Link
    {
        table,
        picture
    };

    Kind kind = Kind::paragraph;
    Inline text;
    int level = 0;       // a heading's '#' count
    int depth = 0;       // lists entered: 0 or 1 for an item; up to 2 for a paragraph inside an item
    std::string marker;  // an item's: empty for a bullet, "3." for a numbered one
    std::string term;    // a definition's column header, plain text
    std::vector<std::vector<Cell>> rows;
    Link link = Link::table;

    /** "Table in the full manual" or "Picture in the full manual"; the card adds its link arrow (↗). */
    std::string linkText() const;
};

/** Tables wider than this become the full manual's link line. */
inline constexpr std::size_t maxTableColumns = 3;

/** A section's body (Section::markdown) as blocks. Anything outside the card's subset falls back to a paragraph
    of its text; nothing throws. */
std::vector<Block> parseBlocks (std::string_view sectionMarkdown);

/**
    A control's table row as a short definition list. The first cell names the control, which the card's title
    shows; what it holds besides its bold names comes first: a range in parentheses, "(0 – 120 %)", as a Range
    definition where the table has no Range column, anything else ("(Voice)") as the whole cell on a line of its
    own. Then each other column that is not the description, as a definition, and the description as a paragraph:
    the column headed "What it does", else the last. Empty cells are left out.
*/
std::vector<Block> rowBlocks (const TableRow&);

/** The blocks as plain text, in reading order: a line per paragraph, heading, item ("• " or its number first),
    table row (its cells joined by "; "), definition ("Range: …") and link line. */
std::string plainTextOf (const std::vector<Block>&);

} // namespace myzel::manual
