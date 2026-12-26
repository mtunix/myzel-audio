#pragma once

#include "dsp/blocks/Blocks.h"

#include <juce_data_structures/juce_data_structures.h>

namespace halite::songState
{

/** The song as the session keeps it (src/dsp/blocks/NOTES.md, Scan, edits, session). Any thread. */
juce::ValueTree write (const dsp::blocks::Song&);

/** What of it can be read: a damaged or absurd part is left out, and nothing is allocated on a size's word alone. Any thread. */
dsp::blocks::Song read (const juce::ValueTree&);

inline constexpr std::int64_t mostColumns = 24 * 3600 * 200;    // a day of song
inline constexpr int mostBlocks = 200000;

} // namespace halite::songState
