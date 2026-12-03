#pragma once

#include "dsp/stream/FrameReader.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>

// The fault-injecting reader of Gate 6 (NOTES.md, The fault-injecting reader): in-memory audio files
// opened through a ReaderSource, each read delayed, jittered, stalled, shortened or failed on request.
// For the tests and AgateMeasure; the plugin never makes one.

namespace agate::stream
{

/** The buffer encoded in memory by one of JUCE's formats (WAV, AIFF, FLAC, Ogg Vorbis). */
juce::MemoryBlock encodeAudio (juce::AudioFormat&, const juce::AudioBuffer<float>&, double sampleRate, int bitsPerSample,
                               bool floatingPoint = false, int qualityIndex = 0);

/** One in-memory file and its faults, shared by every reader opened on it. Faults may change at any time. */
class FaultFile
{
public:
    explicit FaultFile (juce::MemoryBlock encoded, std::uint32_t seed = 1);

    std::atomic<double> delayMs { 0.0 };            // before every read
    std::atomic<double> jitterMs { 0.0 };           // plus a uniform [0, jitterMs), seeded
    std::atomic<std::int64_t> stallFrom { -1 };     // the first read that reaches this frame starts a stall ...
    std::atomic<double> stallMs { 0.0 };            // ... that blocks every read reaching it this long; 0: until release()
    std::atomic<double> shortFraction { 1.0 };      // a read returns this fraction of the frames asked, at least one
    std::atomic<std::int64_t> failFrom { -1 };      // a read that reaches this frame fails

    /** Every read blocks from now until release(). */
    void hold() noexcept { held.store (true); }

    /** Ends a hold and a stall in progress. */
    void release() noexcept;

    /** True once the stall has started (it happens once). */
    bool stallStarted() const noexcept { return stallUntil.load() >= 0.0; }

    std::atomic<int> opens { 0 }, reads { 0 }, stalledReads { 0 }, failedReads { 0 };

    const juce::MemoryBlock& encoded() const noexcept { return bytes; }

private:
    friend class FaultInjectingReader;

    /** Reader threads: the delay, the jitter, the hold and the stall of one read that reaches frame end − 1. */
    void wait (std::int64_t end);

    juce::MemoryBlock bytes;
    std::atomic<bool> held { false };
    std::atomic<double> stallUntil { -1.0 };        // Time::getMillisecondCounterHiRes(); −1 not started
    std::mutex randomLock;
    juce::Random random;
};

/** A FrameReader over an in-memory file, read through JUCE's reader for its format. */
class FaultInjectingReader final : public FrameReader
{
public:
    FaultInjectingReader (std::shared_ptr<FaultFile>, std::unique_ptr<juce::AudioFormatReader>);
    int read (float* const* dest, int numDest, std::int64_t start, int n) override;

private:
    std::shared_ptr<FaultFile> file;
    std::unique_ptr<juce::AudioFormatReader> reader;
};

/** Opens the in-memory files registered under a path; any other path cannot be opened. */
class FaultReaderSource final : public ReaderSource
{
public:
    void add (const juce::File& path, std::shared_ptr<FaultFile>);
    std::unique_ptr<FrameReader> open (const SampleSource&) override;

private:
    std::mutex lock;
    std::map<juce::String, std::shared_ptr<FaultFile>> files;
};

} // namespace agate::stream
