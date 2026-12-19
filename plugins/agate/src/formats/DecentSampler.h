#pragma once

#include "formats/AgateDocument.h"

#include <juce_core/juce_core.h>

#include <vector>

// Decent Sampler import (NOTES.md, Import: Decent Sampler `.dspreset`, `.dslibrary`): a `.dspreset`
// (XML) on disk with its samples beside it, or one inside a `.dslibrary` zip, whose samples are read
// in place (stored entries) or extracted once to the cache (compressed ones) by the zip layer. Every
// attribute and element is mapped or listed in the load report once per kind. Background thread,
// never the audio thread.

namespace agate::formats::decentsampler
{

/** A preset is a few kB to a few hundred; larger is refused as damaged. */
inline constexpr std::int64_t maxPresetBytes = 16 * 1024 * 1024;

struct LibraryPreset
{
    juce::String entry;                     // the zip entry, `/`-separated
    juce::String name;                      // its file name without `.dspreset`
};

/** What the browser shows for a `.dslibrary`: its name (DSLibraryInfo.xml, else the file's) and presets. */
struct Library
{
    juce::Result result = juce::Result::ok();   // failed: not a zip, damaged, or an unsafe entry name
    juce::String name;
    std::vector<LibraryPreset> presets;     // sorted by entry name
};

Library readLibrary (const juce::File& dslibrary);
Library readLibrary (juce::InputStream&, const juce::File& dslibrary);

/** A `.dspreset` on disk; sample paths resolve from its folder. */
DocumentRead importPreset (const juce::File& dspreset);

/** Preset text as if read from `dspreset` (tests, and the bytes of a preset already in memory). */
DocumentRead importPresetText (const juce::String& xml, const juce::File& dspreset);

/** One preset of a `.dslibrary`, by its entry name (readLibrary). */
DocumentRead importLibraryPreset (const juce::File& dslibrary, const juce::String& entry);

/** The same from any seekable stream of the archive (the fuzz tests); `dslibrary` names the samples' container. */
DocumentRead importLibraryPreset (juce::InputStream&, const juce::File& dslibrary, const juce::String& entry);

} // namespace agate::formats::decentsampler
