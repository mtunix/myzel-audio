#include "dsp/stream/FrameReader.h"

#include "dsp/stream/CleanSamples.h"
#include "dsp/stream/HeldLength.h"
#include "formats/PackZip.h"
#include "formats/SoundFontReader.h"

#include <algorithm>
#include <array>

namespace agate::stream
{

JuceFrameReader::JuceFrameReader (std::unique_ptr<juce::AudioFormatReader> r) : reader (std::move (r))
{
    sampleRate = reader->sampleRate;
    lengthInFrames = reader->lengthInSamples;
    numChannels = (int) reader->numChannels;
    bitsPerSample = (int) reader->bitsPerSample;
}

int JuceFrameReader::read (float* const* dest, int numDest, std::int64_t start, int n)
{
    return reader->read (dest, numDest, start, n) ? n : -1;
}

namespace
{
    class FileReaderSource final : public ReaderSource
    {
    public:
        std::unique_ptr<FrameReader> open (const SampleSource& source) override
        {
            // A SoundFont's sample is read where it sits in the bank (../../formats/NOTES.md, SF2 and SF3).
            if (source.container.type == engine::SampleContainer::Type::sf2)
                return formats::openSoundFontSample (source.file, source.container.index, source.container.pair);

            std::unique_ptr<juce::InputStream> stream;
            if (source.container.type == engine::SampleContainer::Type::zip)
                stream = formats::zip::openArchiveEntry (source.file, source.container.entry);   // read in place (../../formats/NOTES.md, `.agatepack`)
            else if (source.container.type == engine::SampleContainer::Type::none)
                stream = source.file.createInputStream();

            if (stream == nullptr)
                return nullptr;

            // A manager per open: workers open files concurrently and the formats keep no state.
            juce::AudioFormatManager formats;
            formats.registerFormat (new juce::WavAudioFormat(), true);
            formats.registerFormat (new juce::AiffAudioFormat(), false);
            formats.registerFormat (new juce::FlacAudioFormat(), false);
            formats.registerFormat (new juce::OggVorbisAudioFormat(), false);

            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::move (stream)));
            if (reader == nullptr || reader->numChannels == 0)
                return nullptr;
            boundLength (*reader);

            return std::make_unique<JuceFrameReader> (std::move (reader));
        }
    };
} // namespace

std::shared_ptr<ReaderSource> makeFileReaderSource() { return std::make_shared<FileReaderSource>(); }

bool readFrames (FrameReader& reader, float* const* dest, int channels, std::int64_t start, int n)
{
    // A run may lie partly or wholly outside the file (the padding past either end).
    const auto inFirst = std::clamp<std::int64_t> (start, 0, reader.lengthInFrames);
    const auto inEnd = std::clamp<std::int64_t> (start + n, inFirst, reader.lengthInFrames);
    const auto lead = (int) std::clamp<std::int64_t> (inFirst - start, 0, n);
    const auto body = (int) (inEnd - inFirst);

    for (int c = 0; c < channels; ++c)
    {
        std::fill (dest[c], dest[c] + lead, 0.0f);
        std::fill (dest[c] + lead + body, dest[c] + n, 0.0f);
    }

    std::array<float*, 2> at {};
    int done = 0, emptyReads = 0;
    while (done < body)
    {
        for (int c = 0; c < channels; ++c)
            at[(size_t) c] = dest[c] + lead + done;

        const auto got = reader.read (at.data(), channels, inFirst + done, body - done);
        if (got < 0)
            return false;

        // A reader that keeps returning nothing has failed, whatever it says.
        if (got == 0 && ++emptyReads > 16)
            return false;

        done += std::min (got, body - done);
    }

    for (int c = 0; c < channels; ++c)
        cleanSamples (dest[c] + lead, body);
    return true;
}

} // namespace agate::stream
