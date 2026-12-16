#pragma once

// A plugin manual split as GitHub shows it (common/DESIGN.md, Manual; the writing rules in
// docs/MANUALS.md): headings with GitHub's anchors, a section by anchor, a table row by its bold
// name. JUCE-free, so tests and tools use it without an editor.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace myzel::manual
{

/** A run of inline text in one style. Code is never bold or italic. */
struct Span
{
    std::string text;
    bool bold = false, italic = false, code = false;

    bool operator== (const Span&) const = default;
};

using Inline = std::vector<Span>;

/** Inline markdown as styled spans, as the help card draws it: code spans, bold, italic; strikethrough, links
    and HTML reduced to their text, backslash escapes resolved. An emphasis that does not close styles nothing. */
Inline parseInline (std::string_view inlineMarkdown);

/** The spans' text, joined. */
std::string textOf (const Inline&);

/** Inline markdown as the text GitHub shows: parseInline's text. */
std::string plainText (std::string_view inlineMarkdown);

/** An ATX heading line ("## Title"): its '#' count and its content, a closing run of '#' dropped. */
struct AtxHeading
{
    int level = 0;
    std::string_view content;
};

std::optional<AtxHeading> atxHeading (std::string_view line);

/** A fenced code block's opening line (three or more '`' or '~', indented up to three spaces). */
struct Fence
{
    char marker = 0;
    std::size_t length = 0;
};

std::optional<Fence> fenceOf (std::string_view line);

/** Whether a line closes the block that `open` opened. */
bool closesFence (const Fence& open, std::string_view line);

/** GitHub's anchor for a heading's markdown, before a repeat is numbered: plain text, lower case,
    every character but letters, marks, decimal digits, spaces, '-' and '_' dropped, each space a
    '-'. Exact for ASCII, Latin-1 and the symbols docs/MANUALS.md allows in a heading (which
    tools/release.py check enforces); beyond them an approximation. */
std::string slug (std::string_view headingMarkdown);

struct Heading
{
    std::string text;    // plain text
    int level = 0;       // 1 for '#'
    std::string anchor;  // unique in the document: a repeat gets -1, -2 in document order
    std::size_t line = 0;
};

struct Section
{
    std::string heading;   // plain text; the reader prints it, it is not in markdown
    int level = 0;
    std::string anchor;
    std::string markdown;  // the body up to the next heading of its level or higher, subsections included
};

struct TableRow
{
    std::string heading;  // plain text of the heading the table sits under (a subsection's, if it sits in one)
    std::string anchor;   // that heading's anchor
    std::vector<std::pair<std::string, std::string>> cells;  // (column header as plain text, cell markdown)
};

/** A manual's markdown, split once. ATX headings only ('#' lines); fenced code blocks hold none. */
class Document
{
public:
    Document() = default;
    explicit Document (std::string_view markdown);

    bool empty() const { return lines.empty(); }
    const std::vector<Heading>& headings() const { return heads; }

    std::optional<Section> section (std::string_view anchor) const;

    /** The first row, in the first table under the anchor's section (subsections included) that has
        one, whose first cell is rowNamed. */
    std::optional<TableRow> row (std::string_view anchor, std::string_view rowName) const;

private:
    std::vector<std::string> lines;
    std::vector<Heading> heads;
    std::vector<std::size_t> code;  // lines inside fenced code blocks, ascending

    const Heading* find (std::string_view anchor) const;
    std::size_t sectionEnd (const Heading&) const;
};

/** A table line's cells, outer pipes dropped, trimmed; "\|" is a pipe within a cell. */
std::vector<std::string> tableCells (std::string_view line);

/** A table's delimiter row: every cell dashes, with an optional ':' either side. */
bool isDelimiterRow (std::string_view line);

/** Whether a row's first cell (markdown) names it: its whole plain text ("Threshold (Voice)") or one
    of its bold names ("Threshold"; "High" in "**Detect Low**, **High**"). */
bool rowNamed (std::string_view firstCell, std::string_view name);

} // namespace myzel::manual
