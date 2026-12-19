#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <vector>

// Slice keys and the order of dropped files (NOTES.md, Mapping). Pure functions; any thread. Key
// ranges, velocity layers and roots are the analysis area's drop steps (../analysis/Drop.h).

namespace agate::build
{

bool isBlackKey (int key) noexcept;

/** `count` keys from startKey upward: every key, the white keys or the black keys. Stops at 127, so it may return fewer. */
std::vector<int> keySequence (int startKey, int count, engine::SliceKeyMode);

/** "1 file", "3 files": a count for the operations' notes. */
juce::String countOf (int n, const juce::String& singular, const juce::String& plural);

/** Natural order: digit runs compare as numbers, the rest case-insensitively, ties by the exact text. */
bool naturalLess (const juce::String& a, const juce::String& b);

} // namespace agate::build
