#pragma once

#include "plugin/PluginProcessor.h"

#include "dsp/engine/InstrumentModel.h"

#include <cmath>
#include <memory>
#include <optional>
#include <vector>

// The processor with a real instrument, without Catch, for the integration tests and AgateMeasure:
// sample files on disk, the instrument built in code, the loads awaited on the calling thread (the
// message thread's role), and MIDI rendered block by block.

namespace agate::testing
{

/** Record in, Main out and the eight aux outputs, each aux on or off as `auxOn` says (bit i: Out i + 2). */
inline juce::AudioProcessor::BusesLayout layout (juce::AudioChannelSet record, juce::AudioChannelSet main, unsigned auxOn = 0)
{
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (record);
    l.outputBuses.add (main);
    for (int i = 0; i < AgateProcessor::numAuxOutputs; ++i)
        l.outputBuses.add ((auxOn >> i) & 1u ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
    return l;
}

/** Sets a parameter by ID to a plain value, as a host does; false when there is no such parameter. */
inline bool setParameter (AgateProcessor& p, const char* id, float plainValue)
{
    auto* rp = p.getState().getParameter (id);
    if (rp == nullptr)
        return false;
    rp->setValueNotifyingHost (rp->convertTo0to1 (plainValue));
    return true;
}

/** A folder of its own under the temp directory, deleted with the object. */
struct TempFolder
{
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("agate-tests-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));

    TempFolder() { dir.createDirectory(); }
    ~TempFolder() { dir.deleteRecursively(); }
};

inline bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, double rate, int bits)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    if (stream == nullptr)
        return false;

    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions()
                             .withSampleRate (rate)
                             .withNumChannels (audio.getNumChannels())
                             .withBitsPerSample (bits)
                             .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                           : juce::AudioFormatWriterOptions::SampleFormat::integral);
    auto writer = wav.createWriterFor (stream, options);
    if (writer == nullptr)
        return false;

    return writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}

inline engine::SampleRef sampleRef (const juce::String& id, const juce::File& file)
{
    engine::SampleRef s;
    s.id = id;
    s.name = file.getFileNameWithoutExtension();
    s.absolutePath = file.getFullPathName();
    return s;
}

/** A zone over the whole file at its root, every key and velocity. */
inline engine::Zone zoneOf (const juce::String& id, const juce::String& sampleId, int rootKey)
{
    engine::Zone z;
    z.id = id;
    z.sampleId = sampleId;
    z.rootKey = rootKey;
    return z;
}

/** Services the instrument host until it settles: samples found, loaded and in a published snapshot. */
inline bool waitUntilSettled (AgateProcessor& p, int timeoutMs = 30000)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < until)
    {
        p.getInstrumentHost().service();
        if (p.getInstrumentHost().isSettled())
            return true;
        juce::Thread::sleep (2);
    }
    return false;
}

/** Renders `total` samples in blocks, the MIDI cut per block outside processBlock; every output channel. */
inline juce::AudioBuffer<float> render (AgateProcessor& p, const juce::MidiBuffer& midi, int total, int blockSize)
{
    const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    juce::AudioBuffer<float> out (channels, total);
    juce::AudioBuffer<float> block (channels, blockSize);

    for (int start = 0; start < total; start += blockSize)
    {
        const auto n = std::min (blockSize, total - start);
        juce::MidiBuffer slice;
        for (const auto m : midi)
            if (m.samplePosition >= start && m.samplePosition < start + n)
                slice.addEvent (m.getMessage(), m.samplePosition - start);

        juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), channels, 0, n);
        view.clear();
        p.processBlock (view, slice);

        for (int c = 0; c < channels; ++c)
            out.copyFrom (c, start, view, c, 0, n);
    }
    return out;
}

inline bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)))
                return false;
    return true;
}

/** The first sample where two renders differ in any channel, or −1. */
inline int firstDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return 0;

    for (int i = 0; i < a.getNumSamples(); ++i)
        for (int c = 0; c < a.getNumChannels(); ++c)
            if (! juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i)) || std::signbit (a.getSample (c, i)) != std::signbit (b.getSample (c, i)))
                return i;
    return -1;
}

/** What a file decodes to, as the loader reads it (plane E); nullopt when it does not open. */
inline std::optional<juce::AudioBuffer<float>> decodeFile (const juce::File& file, double* rate = nullptr)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return std::nullopt;

    juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
    if (rate != nullptr)
        *rate = reader->sampleRate;
    return audio;
}

} // namespace agate::testing
