#include "formats/SoundFontReader.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace agate::formats
{

namespace
{
    /** 16-bit little-endian frames (with `sm24`'s low bytes when the bank has them), read in place. */
    class PcmReader final : public stream::FrameReader
    {
    public:
        PcmReader (std::unique_ptr<juce::FileInputStream> s, std::vector<SoundFontSampleLocation> sides)
            : in (std::move (s)), channels (std::move (sides))
        {
            sampleRate = channels.front().rate;
            numChannels = (int) channels.size();
            lengthInFrames = channels.front().frames;
            for (const auto& c : channels)
                lengthInFrames = std::min (lengthInFrames, c.frames);
            bitsPerSample = channels.front().lowStart >= 0 ? 24 : 16;
            high.resize ((size_t) chunk * 2);
            low.resize ((size_t) chunk);
        }

        int read (float* const* dest, int numDest, std::int64_t start, int n) override
        {
            if (start < 0 || start >= lengthInFrames || n <= 0)
                return 0;
            n = (int) std::min<std::int64_t> (n, lengthInFrames - start);

            for (int c = 0; c < numDest; ++c)
            {
                const auto& side = channels[(size_t) std::min (c, numChannels - 1)];
                for (int done = 0; done < n;)
                {
                    const auto count = std::min (chunk, n - done);
                    const auto at = start + done;
                    if (! in->setPosition (side.dataStart + 2 * at) || in->read (high.data(), count * 2) != count * 2)
                        return -1;

                    auto* out = dest[c] + done;
                    if (side.lowStart >= 0)
                    {
                        if (! in->setPosition (side.lowStart + at) || in->read (low.data(), count) != count)
                            return -1;
                        for (int i = 0; i < count; ++i)
                        {
                            const auto word = (std::int32_t) (std::int16_t) (high[(size_t) i * 2] | (high[(size_t) i * 2 + 1] << 8));
                            out[i] = (float) (word * 256 + low[(size_t) i]) * (1.0f / 8388608.0f);
                        }
                    }
                    else
                    {
                        for (int i = 0; i < count; ++i)
                            out[i] = (float) (std::int16_t) (high[(size_t) i * 2] | (high[(size_t) i * 2 + 1] << 8)) * (1.0f / 32768.0f);
                    }
                    done += count;
                }
            }
            return n;
        }

    private:
        static constexpr int chunk = 8192;
        std::unique_ptr<juce::FileInputStream> in;
        std::vector<SoundFontSampleLocation> channels;
        std::vector<std::uint8_t> high, low;
    };

    /** SF3: each side an Ogg Vorbis stream, decoded whole at the first read (NOTES.md, SF3: always resident). */
    class VorbisReader final : public stream::FrameReader
    {
    public:
        static std::unique_ptr<VorbisReader> open (juce::InputStream& in, const std::vector<SoundFontSampleLocation>& sides)
        {
            auto r = std::unique_ptr<VorbisReader> (new VorbisReader());
            for (const auto& side : sides)
            {
                juce::MemoryBlock block;
                if (! in.setPosition (side.dataStart) || in.readIntoMemoryBlock (block, (std::ptrdiff_t) side.dataBytes) != (size_t) side.dataBytes)
                    return nullptr;

                r->blocks.push_back (std::move (block));
                juce::OggVorbisAudioFormat ogg;
                std::unique_ptr<juce::AudioFormatReader> reader (ogg.createReaderFor (new juce::MemoryInputStream (r->blocks.back(), false), true));
                if (reader == nullptr || reader->lengthInSamples <= 0)
                    return nullptr;

                if (r->readers.empty())
                {
                    r->sampleRate = side.rate;
                    r->lengthInFrames = reader->lengthInSamples;
                }
                r->lengthInFrames = std::min<std::int64_t> (r->lengthInFrames, reader->lengthInSamples);
                r->readers.push_back (std::move (reader));
            }
            r->numChannels = (int) r->readers.size();
            r->bitsPerSample = 16;
            return r;
        }

        int read (float* const* dest, int numDest, std::int64_t start, int n) override
        {
            if (start < 0 || start >= lengthInFrames || n <= 0)
                return 0;
            if (! decoded && ! decode())
                return -1;

            n = (int) std::min<std::int64_t> (n, lengthInFrames - start);
            for (int c = 0; c < numDest; ++c)
                std::copy_n (audio.getReadPointer (std::min (c, numChannels - 1), (int) start), n, dest[c]);
            return n;
        }

    private:
        VorbisReader() = default;

        bool decode()
        {
            if (lengthInFrames > std::numeric_limits<int>::max())
                return false;
            audio.setSize (numChannels, (int) lengthInFrames);
            for (int c = 0; c < numChannels; ++c)
            {
                float* channel[] { audio.getWritePointer (c) };
                if (! readers[(size_t) c]->read (channel, 1, 0, (int) lengthInFrames))
                    return false;
            }
            // The decoder and its bytes are not needed once the audio is in memory.
            readers.clear();
            blocks.clear();
            decoded = true;
            return true;
        }

        std::vector<juce::MemoryBlock> blocks;
        std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
        juce::AudioBuffer<float> audio;
        bool decoded = false;
    };

    class SoundFontReaderSource final : public stream::ReaderSource
    {
    public:
        explicit SoundFontReaderSource (std::shared_ptr<stream::ReaderSource> n) : next (std::move (n)) {}

        std::unique_ptr<stream::FrameReader> open (const stream::SampleSource& source) override
        {
            if (source.container.type == engine::SampleContainer::Type::sf2)
                return openSoundFontSample (source.file, source.container.index, source.container.pair);
            return next != nullptr ? next->open (source) : nullptr;
        }

    private:
        std::shared_ptr<stream::ReaderSource> next;
    };
} // namespace

std::unique_ptr<stream::FrameReader> openSoundFontSample (const juce::File& file, int index, int pair)
{
    auto in = std::make_unique<juce::FileInputStream> (file);
    if (! in->openedOk())
        return nullptr;

    std::vector<SoundFontSampleLocation> sides;
    for (const auto i : { index, pair })
    {
        if (i < 0 && ! sides.empty())
            break;
        auto l = locateSoundFontSample (*in, i);
        if (! l.has_value())
            return nullptr;
        sides.push_back (*l);
    }

    if (sides.size() == 2 && sides[0].vorbis != sides[1].vorbis)
        return nullptr;

    if (sides.front().vorbis)
        return VorbisReader::open (*in, sides);

    if (sides.front().frames <= 0)
        return nullptr;
    return std::make_unique<PcmReader> (std::move (in), std::move (sides));
}

std::shared_ptr<stream::ReaderSource> makeSoundFontReaderSource (std::shared_ptr<stream::ReaderSource> next)
{
    return std::make_shared<SoundFontReaderSource> (std::move (next));
}

} // namespace agate::formats
