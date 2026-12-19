#pragma once

#include "formats/AgateDocument.h"

#include <juce_core/juce_core.h>

#include <cstddef>
#include <cstdint>
#include <vector>

// SF2 and SF3 import (NOTES.md, SF2 and SF3): one Agate instrument per preset, its preset zones as
// groups, the generators and modulators mapped to the engine's data, a load report for the rest.
// The samples stay in the bank: each zone names the `.sf2` with an `sf2` container (the sample
// header's index, and the right side of a stereo pair), and SoundFontReader.h reads them from there.
// Background or message thread, never the audio thread.

namespace agate::formats
{

/** One preset of a bank, as the browser lists it (`bank:program Name`). */
struct SoundFontPreset
{
    int index = 0;                          // the preset header's position: what importSoundFont takes
    int bank = 0, program = 0;
    juce::String name;
};

struct SoundFontBank
{
    juce::Result result = juce::Result::ok();   // failed: not a SoundFont, or its structure is damaged
    int versionMajor = 0, versionMinor = 0;     // `ifil`; major 3 is SF3 (Ogg Vorbis samples)
    juce::String name, engineer, copyright, comment;
    std::vector<SoundFontPreset> presets;       // sorted by bank, then program, then index
};

/**
    The bank's preset list and INFO strings for the browser. Reads the RIFF chunk headers, the INFO
    list and the `phdr` chunk only (seeking past the sample data), so a listing never touches the audio.
*/
SoundFontBank readSoundFontBank (const juce::File&);

/** The same over bytes in memory; never reads outside [data, data + size). */
SoundFontBank readSoundFontBank (const void* data, std::size_t size);

/**
    Imports one preset (`presetIndex` as SoundFontPreset::index). The zones refer to `file` (the
    sample table's absolute path, its fingerprint read from the file); the sample data is read only
    for SF3 samples whose length a zone's end offset needs. Refuses a file that is not a SoundFont,
    whose chunks or record indices are inconsistent, or a preset index out of range.
*/
DocumentRead importSoundFont (const juce::File&, int presetIndex);

/** The same over bytes in memory, which stand for `file` (it need not exist): for tests and fuzzing. */
DocumentRead importSoundFont (const void* data, std::size_t size, int presetIndex, const juce::File& file);

/** How `initialAttenuation` centibels become Agate's level: level dB = −value × this / 10 (NOTES.md, SF2 and SF3). */
inline constexpr float attenuationScale = 0.4f;

} // namespace agate::formats
