#pragma once

#include "dsp/stream/FrameReader.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <memory>
#include <optional>

// Reading a SoundFont's samples where they sit (NOTES.md, SF2 and SF3, Samples): a zone's sample is
// the bank file with an `sf2` container; the reader presents the sample header's frames [dwStart,
// dwEnd) as a file of their own, a linked pair as two channels. SF2 data is 16-bit (24 with `sm24`)
// read in place and streams like any file; an SF3 sample is an Ogg Vorbis stream inside `smpl`,
// decoded whole into memory at its first read. Loader threads only.

namespace agate::formats
{

/** Where one sample's data sits in a bank. */
struct SoundFontSampleLocation
{
    std::int64_t dataStart = 0;             // file offset of the first byte: 16-bit frames, or the Ogg stream (SF3)
    std::int64_t dataBytes = 0;
    std::int64_t lowStart = -1;             // file offset of the `sm24` bytes of the first frame; −1 none
    std::int64_t frames = 0;                // 0 for an Ogg stream: its decoder knows
    double rate = 0.0;
    bool vorbis = false;
};

/** The location of sample header `index`; nullopt when the file is not a SoundFont or the header is out of bounds. */
std::optional<SoundFontSampleLocation> locateSoundFontSample (juce::InputStream&, int index);

/** A reader for one zone's sample: `container.index`, and `container.pair` as the right channel when ≥ 0. */
std::unique_ptr<stream::FrameReader> openSoundFontSample (const juce::File&, int index, int pair);

/**
    A ReaderSource for the store and the instrument host: samples in an `sf2` container open here,
    every other source passes to `next` (the plain files' source, or a pack's).
*/
std::shared_ptr<stream::ReaderSource> makeSoundFontReaderSource (std::shared_ptr<stream::ReaderSource> next);

} // namespace agate::formats
