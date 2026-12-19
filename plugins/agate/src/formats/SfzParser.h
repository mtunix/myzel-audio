#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The SFZ text layer (NOTES.md, Import, SFZ, Parsing): comments, headers, `#define` and `#include`,
// where a value ends, inheritance from <global> through <master> and <group> to <region>, <control>
// and <curve>. It yields every region with the opcodes in force for it; SfzImport maps them onto
// the instrument. Bytes in, never read outside them; message or background thread.

namespace agate::formats::sfz
{

/** One `name=value` as written (after `$` expansion), with where it was written. */
struct Definition
{
    std::string name, value;
    int file = 0, line = 0;
};

enum class ScopeKind { none, global, master, group };

/** The header a region falls under: its <group>, else its <master>, else its <global>. */
struct Scope
{
    ScopeKind kind = ScopeKind::none;
    int file = 0, line = 0;
    std::vector<int> labelDefinitions;      // group_label, master_label, global_label in force
};

struct Region
{
    std::vector<int> definitions;           // indices into Parsed::definitions, the lowest level winning
    int scope = 0;                          // index into Parsed::scopes
    std::string defaultPath;                // `/`-separated, the <control>'s at this region
    int keyOffset = 0;                      // 12·octave_offset + note_offset
    int file = 0, line = 0;                 // the <region> header
};

/** A problem the text layer found (a header, a directive, text it cannot read); grouped by the import's report. */
struct TextItem
{
    enum class Severity { info, approximated, unsupported, error };

    Severity severity = Severity::error;
    std::string code, what, message;
    int file = 0, line = 0;
};

struct Parsed
{
    std::vector<juce::String> files;        // [0] the top-level file; includes as written, `/`-separated
    std::vector<Definition> definitions;
    std::vector<Region> regions;
    std::vector<Scope> scopes;              // [0] the implicit scope before any header
    std::vector<int> controlDefinitions;    // <control> opcodes other than default_path, note_offset, octave_offset
    std::vector<int> outsideDefinitions;    // opcodes before any header
    std::map<int, std::array<float, 128>> curves;   // <curve> by curve_index, ARIA's built-in 0…6 included
    std::vector<TextItem> items;
    std::size_t bytesRead = 0;              // the top-level text and every include
    std::size_t includesRead = 0;
    std::size_t expandedBytes = 0;          // bytes `$` expansion added
};

/** Reads an included file's bytes; nullopt when it does not exist or cannot be read. */
using FileReader = std::function<std::optional<std::string> (const juce::File&)>;

/** Each cap is about ten times what the largest committed library needs (NOTES.md, Import > SFZ, *Limits*). */
struct Limits
{
    int maxIncludeDepth = 32;
    std::size_t maxIncludes = 16384;                // includes read, a file read again counting again
    std::size_t maxTotalBytes = 16 * 1024 * 1024;   // the top-level text and every include read, re-reads counted
    std::size_t maxValueBytes = 64 * 1024;          // after `$` expansion
    std::size_t expansionPerByte = 4;               // `$` expansion adds at most this many bytes per byte read, plus 16 KiB
    std::size_t maxRegions = 131072;
    std::size_t maxDefinitionRefs = 2 * 1024 * 1024;  // inherited and own opcodes over all regions
};

/** Parses `text`, the contents of `file`; `#include` paths resolve against the file's folder through `reader`. */
Parsed parse (std::string_view text, const juce::File& file, const FileReader& reader, const Limits& = {});

/** Reads a file whole, refusing files above `maxBytes`. */
std::optional<std::string> readFileBytes (const juce::File&, std::size_t maxBytes);

//==============================================================================
/** A number at the start of an SFZ value (`+`, a leading or trailing point allowed, trailing text ignored); nullopt if none. */
std::optional<double> parseNumber (std::string_view value);

/** A key: a MIDI number or a note name (`c4`, `C#4`, `db4`; C4 = 60, octaves −1…9); nullopt if neither. */
std::optional<int> parseKey (std::string_view value);

/** `name` with every run of digits replaced by N, and those digits in order: `amp_velcurve_31` → `amp_velcurve_N`, {31}. */
std::string normalise (std::string_view name, std::vector<long long>* digits = nullptr);

/** A string from SFZ bytes: UTF-8 when valid, else Latin-1. */
juce::String toString (std::string_view bytes);

} // namespace agate::formats::sfz
