#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

// The file-name grammar (NOTES.md, File names): note names in both octave conventions, MIDI numbers,
// and dynamic marks for layers. Resolution across a drop lives in Drop.h.

namespace agate::analysis
{

/** A note-name token: its key under each convention, −1 where that reading falls outside 0 … 127. */
struct NoteToken
{
    int c3 = -1;                                        // C3 = 60
    int c4 = -1;                                        // C4 = 60
    int key (MiddleC convention) const noexcept { return convention == MiddleC::c3 ? c3 : c4; }
    int c3Key() const noexcept { return c3 >= 0 ? c3 : c4 + 12; }   // beyond 127 when only c4 is in range
};

/** A dynamic mark (NOTES.md, File names, 5): ranks compare only within one kind. */
struct DynamicMark
{
    enum class Kind { letters, v, vel, l };             // ppp … fff; v<n>; vel<n> or vel n; L<n>
    Kind kind = Kind::letters;
    int rank = 0;                                       // ppp 0 … fff 7; n
    bool operator== (const DynamicMark&) const = default;
};

struct ParsedName
{
    std::vector<juce::String> tokens;                   // after protecting minus signs and splitting
    std::optional<NoteToken> note;                      // the last note-name token
    int noteTokens = 0;
    std::vector<int> numbers;                           // number tokens 12 … 127 (2 or 3 digits), in order
    std::vector<int> numberPositions;                   // their token indices
    std::optional<DynamicMark> dynamic;                 // the last dynamic mark
};

/** The name without directory or extension, tokenised by the grammar. */
ParsedName parseName (const juce::String& fileName);

/** The token list alone (the grammar's steps 1 and 2). */
std::vector<juce::String> nameTokens (const juce::String& stem);

/** The tempo a name states, 40 … 300: "120bpm", "92.5 BPM", "120_bpm", "bpm 140". */
std::optional<double> tempoOfName (const juce::String& fileName);

} // namespace agate::analysis
