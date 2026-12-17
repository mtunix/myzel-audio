# Writing a plugin manual

Each plugin's `docs/MANUAL.md` is read in two places: on GitHub, where the website and the README link it,
and inside the plugin, which embeds it at build time and shows a control's section in that control's help
(F1). The code that reads it, the map and the online link: `common/DESIGN.md`, *Manual*. These are the
rules that keep both readings working.

## Headings and anchors

- One `#` title, `##` sections, `###` subsections. ATX headings only (`## Title`): a setext heading
  (text underlined with `===` or `---`) is not read as one, nor is a heading inside a blockquote (`> ## …`),
  though GitHub shows both. A `#` line inside a fenced code block is code.
- A heading's characters: ASCII, the Latin-1 letters (`é`, `ü`, `ß`, …) and the symbols on an explicit list,
  today `⚙` (`HEADING_SYMBOLS` in `tools/release.py`). No HTML entities (`&amp;`) and no emoji shortcodes
  (`:fire:`). The plugin's anchors follow GitHub's exactly within this set and only approximately beyond it,
  so `tools/release.py check` fails on any other character, naming the plugin and the heading. A symbol
  joins the list once the plugin's `[manual]` test shows its anchor matches GitHub's.
- A heading's anchor is GitHub's: the heading's text without its inline markdown (code, emphasis, a link's
  text), in lower case, every character but letters, decimal digits, spaces, `-` and `_` dropped, then each
  space a `-` (two spaces stay two). Reading the text, a `*`, `~` or `_` that does not pair up is dropped as
  markup too, unless it stands alone between spaces (`2 * 3`) or an `_` sits within a word (`snake_case`).
  A heading of nothing but dropped characters (`## ⚙`) has the anchor `""` (or `-1`, … when repeated):
  nothing can link it. `Time (centre)` → `time-centre`, `Measured, not claimed` →
  `measured-not-claimed`, `The ⚙ menu` → `the--menu`. A repeated heading gets `-1`, `-2`, … in document
  order, so `## Controls` twice gives `controls` and `controls-1`.
- An anchor is a link target: renaming a heading breaks every link to it, from the map (below), from the
  website and from other docs. `tools/release.py check` finds the map's; rename with care.

## What a section a control links to may use

The plugin's help card draws a small subset of markdown. A section the map links to, and the notes under
a table it links a row of, use only:

- paragraphs, **bold**, *italic* and `inline code`;
- lists, bulleted or numbered, nested one level (a deeper item is drawn at the second level);
- tables of up to three columns, each with its header row;
- `###` subsections.

Wider tables and images may appear in such a section, but the card shows each only as one line that opens the full
manual ("Table in the full manual ↗"): an image counts when it stands alone in its paragraph; one inside a sentence
shows as its alt text. Anything else is drawn as plain text: a fenced block as lines of code, a quote as a
paragraph; rules and HTML comments are left out. A link is drawn as its text, so a reference to another section is
written as its heading in italics (*Speed*), and the map's *See also* can link it. Lead with what the control does to the
sound: the card is small and scrolls. How the card draws it: `common/DESIGN.md`, *Manual*, *The section view*.

Sections no control links to (the quick start, measurements, limits) may use anything GitHub renders.

## Table rows

A control without a section of its own links one row of a table: its range, its default, what it does.
The row's first cell starts with the control's name in bold, with anything after it plain:

```
| Control | Range | Default | What it does |
|---|---|---|---|
| **Threshold** (Voice) | −36 … +24 dB | −17.0 dB | How far an ess may rise over the voice … |
| **Detect Low**, **High** | 1.5 … 20 kHz | 4.5 kHz, 12 kHz | The sibilance band … |
```

A row is found under a section (its subsections included), in the first table that has it, by the whole
first cell's text (`Threshold (Voice)`) or by one of its bold names (`Threshold`, `High`). The header row
names the columns the card shows beside each cell, so every table has one. The card draws the row as a short
list. Its title names the control, so the first cell's bold names are not repeated; what else that cell holds comes
first: a range in parentheses (`**Feedback** (0 – 120 %)`) as Range, when the table has no Range column; anything
else (`**Threshold** (Voice)`) as the whole cell on its own line. Then every other column under its header (Range,
Default), then the description, the column headed "What it does" or else the last (which may have an empty
header). The same bold name marks the current choice's
row in a section's table (Halite's *The three shapes*: **Split**).

## The control map

`src/ui/ManualMap.tsv`, beside the plugin's help texts (one per folder: Calcite's Tap and Switch share
theirs). One control per line, tab-separated; `#` lines and blank lines are skipped:

```
# Control ID	anchor	row	see also
threshold	controls	Threshold	the-three-shapes speed
learn	learn
```

- **Control ID**: the parameter's ID, or the control's own name where it is no parameter (Learn, Listen). It is
  the ID the control's help names: a workbench `HelpText::id`, a family or Inkcap `Tip::manual`. Every control
  whose help names one is listed; the editors' self-tests fail on one the map lacks.
- **anchor**: the control's section, or the section whose table holds its row.
- **row**: the row's bold name; empty when the control has a section of its own.
- **see also**: anchors of related sections, separated by spaces; may be left out.

A plugin with a manual has a map, even an empty one: the build stops without it. The map and the manual
are embedded together, so a build's links always match its manual. Adding a manual or a map to a plugin
needs no step of its own: the build notices the new file and configures again.

## Checks

- `tools/release.py check` (and the release run, which starts with it) fails on a heading outside the
  characters above, and, naming the plugin, the map's line and the control, when an entry's anchor is no heading of the manual, its row is in no table under
  that anchor, a *See also* anchor is missing, a control is listed twice or a line is malformed. It checks
  every plugin that has a manual, released or not. Its own tests: `tools/release_test.py` (ctest
  "release.py manual links").
- Each plugin's `[manual]` tests (`tests/ManualTests.cpp`) compare every heading's anchor with a fixed
  list taken from GitHub's rendering of the manual, and look up a known section and a known table row.
  A changed heading changes that list: take it from GitHub once the manual is pushed,
  `gh api "repos/mtunix/myzel-audio/contents/plugins/<id>/docs/MANUAL.md?ref=dev" -H "Accept: application/vnd.github.html" | grep -o 'id="user-content-[^"]*"'`,
  or by the rule above before.
