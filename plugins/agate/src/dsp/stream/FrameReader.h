#pragma once

#include "dsp/stream/Stream.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>
#include <memory>

// How the loader reads a file (NOTES.md, Load, The fault-injecting reader): a FrameReader per open
// file, opened by a ReaderSource. Loader threads only.

namespace agate::stream
{

/** One open file, used by one loader thread at a time. */
class FrameReader
{
public:
    virtual ~FrameReader() = default;

    double sampleRate = 0.0;
    std::int64_t lengthInFrames = 0;
    int numChannels = 0;                    // the file's own count
    int bitsPerSample = 0;

    /**
        Decodes up to n frames from `start` (inside the file) into dest[0 … numDest − 1] as float:
        the number read, which may be fewer than asked, or −1 when the file failed.
    */
    virtual int read (float* const* dest, int numDest, std::int64_t start, int n) = 0;
};

/** Opens the files of a store: real files, or, for tests and AgateMeasure, in-memory ones with faults. */
class ReaderSource
{
public:
    virtual ~ReaderSource() = default;

    /** Loader thread. Nullptr when the file cannot be opened. */
    virtual std::unique_ptr<FrameReader> open (const SampleSource&) = 0;
};

/** WAV, AIFF, FLAC and Ogg Vorbis through JUCE's stream readers, never memory-mapped (NOTES.md, Load 1). */
std::shared_ptr<ReaderSource> makeFileReaderSource();

/** A FrameReader over a JUCE reader: one read() per call, all or nothing. */
class JuceFrameReader final : public FrameReader
{
public:
    explicit JuceFrameReader (std::unique_ptr<juce::AudioFormatReader>);
    int read (float* const* dest, int numDest, std::int64_t start, int n) override;

private:
    std::unique_ptr<juce::AudioFormatReader> reader;
};

/** The first two channels of a file (a mono file stays mono; NOTES.md, Load 3). */
inline int storedChannels (int fileChannels) noexcept { return fileChannels >= 2 ? 2 : 1; }

/**
    Frames [start, start + n) of the stored channels, zeros outside the file, reading again after a
    short read. False when the file failed (or kept returning nothing).
*/
bool readFrames (FrameReader&, float* const* dest, int channels, std::int64_t start, int n);

} // namespace agate::stream
