#include "dsp/stream/FaultReader.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <thread>

namespace agate::stream
{

namespace
{
    double nowMs() noexcept { return juce::Time::getMillisecondCounterHiRes(); }

    void sleepMs (double ms)
    {
        if (ms > 0.0)
            std::this_thread::sleep_for (std::chrono::microseconds ((std::int64_t) (ms * 1000.0)));
    }
} // namespace

juce::MemoryBlock encodeAudio (juce::AudioFormat& format, const juce::AudioBuffer<float>& audio, double sampleRate, int bitsPerSample,
                               bool floatingPoint, int qualityIndex)
{
    juce::MemoryBlock block;
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false);
        const auto options = juce::AudioFormatWriterOptions {}
                                 .withSampleRate (sampleRate)
                                 .withNumChannels (audio.getNumChannels())
                                 .withBitsPerSample (bitsPerSample)
                                 .withQualityOptionIndex (qualityIndex)
                                 .withSampleFormat (floatingPoint ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                  : juce::AudioFormatWriterOptions::SampleFormat::automatic);
        auto writer = format.createWriterFor (stream, options);
        jassert (writer != nullptr);
        if (writer != nullptr)
            writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }
    return block;
}

//==============================================================================
FaultFile::FaultFile (juce::MemoryBlock encoded, std::uint32_t seed) : bytes (std::move (encoded)), random ((juce::int64) seed) {}

void FaultFile::release() noexcept
{
    held.store (false);
    const auto now = nowMs();
    for (auto until = stallUntil.load(); until > now && ! stallUntil.compare_exchange_weak (until, now);)
    {
    }
}

void FaultFile::wait (std::int64_t end)
{
    auto delay = delayMs.load();
    if (const auto jitter = jitterMs.load(); jitter > 0.0)
    {
        const std::lock_guard<std::mutex> guard (randomLock);
        delay += jitter * random.nextDouble();
    }
    sleepMs (delay);

    if (const auto from = stallFrom.load(); from >= 0 && end > from)
    {
        auto notStarted = -1.0;
        const auto ms = stallMs.load();
        stallUntil.compare_exchange_strong (notStarted, ms > 0.0 ? nowMs() + ms : std::numeric_limits<double>::max());

        if (nowMs() < stallUntil.load())
        {
            ++stalledReads;
            while (nowMs() < stallUntil.load())
                sleepMs (0.5);
        }
    }

    while (held.load())
        sleepMs (0.5);
}

//==============================================================================
FaultInjectingReader::FaultInjectingReader (std::shared_ptr<FaultFile> f, std::unique_ptr<juce::AudioFormatReader> r)
    : file (std::move (f)), reader (std::move (r))
{
    sampleRate = reader->sampleRate;
    lengthInFrames = reader->lengthInSamples;
    numChannels = (int) reader->numChannels;
    bitsPerSample = (int) reader->bitsPerSample;
}

int FaultInjectingReader::read (float* const* dest, int numDest, std::int64_t start, int n)
{
    ++file->reads;
    file->wait (start + n);

    if (const auto from = file->failFrom.load(); from >= 0 && start + n > from)
    {
        ++file->failedReads;
        return -1;
    }

    const auto fraction = std::clamp (file->shortFraction.load(), 0.0, 1.0);
    const auto count = fraction < 1.0 ? std::clamp ((int) ((double) n * fraction), 1, n) : n;
    return reader->read (dest, numDest, start, count) ? count : -1;
}

//==============================================================================
void FaultReaderSource::add (const juce::File& path, std::shared_ptr<FaultFile> file)
{
    const std::lock_guard<std::mutex> guard (lock);
    files[path.getFullPathName()] = std::move (file);
}

std::unique_ptr<FrameReader> FaultReaderSource::open (const SampleSource& source)
{
    std::shared_ptr<FaultFile> file;
    {
        const std::lock_guard<std::mutex> guard (lock);
        const auto it = files.find (source.file.getFullPathName());
        if (it == files.end())
            return nullptr;
        file = it->second;
    }

    juce::AudioFormatManager formats;
    formats.registerFormat (new juce::WavAudioFormat(), true);
    formats.registerFormat (new juce::AiffAudioFormat(), false);
    formats.registerFormat (new juce::FlacAudioFormat(), false);
    formats.registerFormat (new juce::OggVorbisAudioFormat(), false);

    std::unique_ptr<juce::AudioFormatReader> reader (
        formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (file->encoded(), false)));
    if (reader == nullptr || reader->numChannels == 0)
        return nullptr;

    ++file->opens;
    return std::make_unique<FaultInjectingReader> (std::move (file), std::move (reader));
}

} // namespace agate::stream
