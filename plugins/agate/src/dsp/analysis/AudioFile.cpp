#include "dsp/analysis/AudioFile.h"

#include "dsp/stream/CleanSamples.h"
#include "dsp/stream/FrameReader.h"
#include "dsp/stream/HeldLength.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstddef>
#include <cstring>

namespace agate::analysis
{

namespace
{
    std::uint32_t le32 (const unsigned char* p) noexcept { return (std::uint32_t) p[0] | ((std::uint32_t) p[1] << 8) | ((std::uint32_t) p[2] << 16) | ((std::uint32_t) p[3] << 24); }

    std::optional<engine::LoopSettings> headerLoop (int type, std::int64_t start, std::int64_t endExclusive, std::int64_t frames)
    {
        if (endExclusive <= start || start < 0)
            return std::nullopt;
        // A loop over the whole file is an editor's default, not a loop (NOTES.md, Where the root key comes from).
        if (start == 0 && frames > 0 && endExclusive >= frames)
            return std::nullopt;
        engine::LoopSettings loop;
        loop.mode = type == 1 ? engine::LoopMode::alternate : type == 2 ? engine::LoopMode::reverse : engine::LoopMode::forward;
        loop.start = start;
        loop.end = frames > 0 ? std::min (endExclusive, frames) : endExclusive;
        return loop;
    }

    HeaderData aiffHeader (const juce::StringPairArray& values, std::int64_t frames)
    {
        HeaderData h;
        if (! values.containsKey ("MidiUnityNote"))
            return h;
        const auto unity = values["MidiUnityNote"].getIntValue();
        if (unity >= 1 && unity <= 127)
        {
            h.unityNote = unity;
            h.fineTune = (float) values["Detune"].getIntValue();
        }
        const auto lowVel = values["LowVelocity"].getIntValue(), highVel = values["HighVelocity"].getIntValue();
        if (values.containsKey ("LowVelocity") && lowVel >= 1 && highVel <= 127 && lowVel <= highVel)
            h.velocity = engine::IntRange { lowVel, highVel };
        const auto lowNote = values["LowNote"].getIntValue(), highNote = values["HighNote"].getIntValue();
        if (values.containsKey ("LowNote") && lowNote >= 0 && highNote <= 127 && lowNote <= highNote)
            h.keys = engine::IntRange { lowNote, highNote };

        // INST's sustain loop: type 0 none, 1 forward, 2 forward-backward; its ends are MARK identifiers.
        const auto type = values["Loop0Type"].getIntValue();
        if (type == 1 || type == 2)
        {
            const auto startId = values["Loop0StartIdentifier"].getIntValue(), endId = values["Loop0EndIdentifier"].getIntValue();
            std::optional<std::int64_t> start, end;
            for (int i = 0; i < 1024; ++i)
            {
                const auto prefix = "Cue" + juce::String (i);
                if (! values.containsKey (prefix + "Identifier"))
                    break;
                const auto id = values[prefix + "Identifier"].getIntValue();
                const auto offset = values[prefix + "Offset"].getLargeIntValue();
                if (id == startId)
                    start = offset;
                if (id == endId)
                    end = offset;
            }
            if (start && end)
                h.loop = headerLoop (type == 2 ? 1 : 0, *start, *end, frames);
        }
        return h;
    }
}

HeaderData readWavHeader (const void* data, std::size_t size, std::int64_t frames)
{
    HeaderData h;
    const auto* p = static_cast<const unsigned char*> (data);
    if (size < 12 || std::memcmp (p, "RIFF", 4) != 0 || std::memcmp (p + 8, "WAVE", 4) != 0)
        return h;

    std::optional<int> smplUnity, instUnity;
    float smplFine = 0.0f, instFine = 0.0f;
    std::size_t pos = 12;
    while (pos + 8 <= size)
    {
        const auto* id = p + pos;
        const auto length = (std::size_t) le32 (p + pos + 4);
        const auto* body = p + pos + 8;
        const auto available = std::min (length, size - pos - 8);

        if (std::memcmp (id, "smpl", 4) == 0 && available >= 36)
        {
            const auto unity = (int) le32 (body + 12);
            const auto fraction = le32 (body + 16);
            const auto loops = le32 (body + 28);
            if (unity >= 1 && unity <= 127)
            {
                smplUnity = unity;
                // The sample's pitch above the unity note in 2⁻³² semitone (NOTES.md: not verified against the specification).
                smplFine = (float) (-100.0 * (double) fraction / 4294967296.0);
            }
            if (loops >= 1 && available >= 36 + 24)
            {
                const auto* loop = body + 36;
                const auto type = (int) le32 (loop + 4);
                const auto start = (std::int64_t) le32 (loop + 8), end = (std::int64_t) le32 (loop + 12);
                h.loop = headerLoop (type, start, end + 1, frames);
            }
        }
        else if (std::memcmp (id, "inst", 4) == 0 && available >= 7)
        {
            const auto unity = (int) body[0];
            if (unity >= 1 && unity <= 127)
            {
                instUnity = unity;
                instFine = (float) (signed char) body[1];
            }
            const int lowNote = body[3], highNote = body[4], lowVel = body[5], highVel = body[6];
            if (lowNote <= highNote && highNote <= 127)
                h.keys = engine::IntRange { lowNote, highNote };
            if (lowVel >= 1 && lowVel <= highVel && highVel <= 127)
                h.velocity = engine::IntRange { lowVel, highVel };
        }
        else if (std::memcmp (id, "acid", 4) == 0 && available >= 24)
        {
            const auto flags = le32 (body);
            h.oneShot = (flags & 1u) != 0;
            const auto beats = le32 (body + 12);
            float tempo;
            const auto bits = le32 (body + 20);
            std::memcpy (&tempo, &bits, 4);
            if (beats > 0)
                h.beats = (double) beats;
            if (std::isfinite (tempo) && tempo > 0.0f)
                h.tempo = (double) tempo;
        }
        pos += 8 + length + (length & 1u);
    }

    // smpl wins when both chunks name a unity note (NOTES.md, Where the root key comes from).
    if (smplUnity)
    {
        h.unityNote = smplUnity;
        h.fineTune = smplFine;
    }
    else if (instUnity)
    {
        h.unityNote = instUnity;
        h.fineTune = instFine;
    }
    return h;
}

HeaderData readHeader (std::unique_ptr<juce::InputStream> source, const juce::String& name, std::int64_t frames)
{
    if (source == nullptr)
        return {};
    const auto ext = name.fromLastOccurrenceOf (".", true, false).toLowerCase();
    if (ext == ".wav" || ext == ".wave" || ext == ".bwf")
    {
        auto& in = *source;
        juce::MemoryBlock bytes;
        // Header chunks sit before or after the audio; a file past 64 MB is walked instead of read whole.
        if (in.getTotalLength() <= (64 << 20))
        {
            in.readIntoMemoryBlock (bytes);
            return readWavHeader (bytes.getData(), bytes.getSize(), frames);
        }
        juce::MemoryOutputStream chunks;
        unsigned char head[12];
        if (in.read (head, 12) != 12)
            return {};
        chunks.write (head, 12);
        while (! in.isExhausted())
        {
            unsigned char chunk[8];
            if (in.read (chunk, 8) != 8)
                break;
            const auto length = (std::int64_t) le32 (chunk + 4);
            const auto padded = length + (length & 1);
            if (std::memcmp (chunk, "data", 4) == 0)
            {
                in.skipNextBytes (padded);
                continue;
            }
            chunks.write (chunk, 8);
            if (length > (1 << 20))
            {
                in.skipNextBytes (padded);
                chunks.writeRepeatedByte (0, (std::size_t) padded);
                continue;
            }
            juce::MemoryBlock body;
            in.readIntoMemoryBlock (body, (std::ptrdiff_t) padded);
            chunks.write (body.getData(), body.getSize());
        }
        return readWavHeader (chunks.getData(), chunks.getDataSize(), frames);
    }

    if (ext == ".aif" || ext == ".aiff" || ext == ".aifc")
    {
        juce::AiffAudioFormat aiff;
        std::unique_ptr<juce::AudioFormatReader> reader (aiff.createReaderFor (source.release(), true));
        if (reader != nullptr)
            return aiffHeader (reader->metadataValues, frames);
    }
    return {};
}

HeaderData readHeader (const juce::File& file, std::int64_t frames) { return readHeader (file.createInputStream(), file.getFileName(), frames); }

namespace
{
    /** Decodes [start, end) of what `info` describes; `read` fills every channel with up to n frames and says how many, −1 on failure. */
    template <typename Read>
    std::optional<Audio> decode (const FileInfo& info, std::int64_t start, std::int64_t end, juce::String& why, CancelToken cancel, Read&& read)
    {
        if (info.rate <= 0.0 || info.channels <= 0)
        {
            why = "the file has no audio";
            return std::nullopt;
        }

        if (! (info.rate >= minAnalysisRate && info.rate <= maxAnalysisRate))
        {
            why = "its sample rate is " + juce::String ((juce::int64) info.rate) + " Hz; the analysis works from "
                + juce::String ((int) minAnalysisRate) + " Hz to " + juce::String ((int) maxAnalysisRate / 1000) + " kHz";
            return std::nullopt;
        }

        const auto last = end < 0 ? info.frames : std::min (end, info.frames);
        const auto first = std::clamp<std::int64_t> (start, 0, last);
        const auto length = last - first;
        if ((double) length / info.rate > maxAnalysisSeconds)
        {
            why = "longer than 30 minutes";
            return std::nullopt;
        }

        Audio audio;
        audio.rate = info.rate;
        audio.offset = first;
        audio.channels.assign ((std::size_t) info.channels, std::vector<float> ((std::size_t) length));
        constexpr int block = 65536;
        juce::AudioBuffer<float> buffer (info.channels, block);
        int emptyReads = 0;
        for (std::int64_t done = 0; done < length;)
        {
            if (cancel.cancelled())
            {
                why = "cancelled";
                return std::nullopt;
            }
            const auto wanted = (int) std::min<std::int64_t> (block, length - done);
            const auto n = std::min (wanted, (int) read (buffer, first + done, wanted));
            if (n < 0 || (n == 0 && ++emptyReads > 16))
            {
                why = "the file could not be read";
                return std::nullopt;
            }
            for (int c = 0; c < info.channels; ++c)
            {
                auto* const dest = audio.channels[(std::size_t) c].data() + done;
                std::memcpy (dest, buffer.getReadPointer (c), (std::size_t) n * sizeof (float));
                stream::cleanSamples (dest, n);
            }
            done += n;
        }

        audio.mono.assign ((std::size_t) length, 0.0f);
        const auto scale = 1.0f / (float) info.channels;
        for (std::int64_t i = 0; i < length; ++i)
        {
            float sum = 0.0f;
            for (const auto& ch : audio.channels)
                sum += ch[(std::size_t) i];
            audio.mono[(std::size_t) i] = info.channels == 1 ? sum : sum * scale;
        }
        return audio;
    }
}

std::optional<Audio> readAudio (const juce::File& file, std::int64_t start, std::int64_t end, FileInfo& info, juce::String& why,
                                CancelToken cancel)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        why = file.existsAsFile() ? "the file is not a format Agate reads" : "the file is missing";
        return std::nullopt;
    }
    stream::boundLength (*reader);
    info.rate = reader->sampleRate;
    info.channels = (int) reader->numChannels;
    info.frames = reader->lengthInSamples;
    info.bits = (int) reader->bitsPerSample;
    info.floatingPoint = reader->usesFloatingPointData;
    info.format = reader->getFormatName();
    return decode (info, start, end, why, cancel, [&] (juce::AudioBuffer<float>& buffer, std::int64_t at, int n)
                   { return reader->read (&buffer, 0, n, at, true, true) ? n : -1; });
}

std::optional<Audio> readAudio (stream::FrameReader& reader, std::int64_t start, std::int64_t end, FileInfo& info, juce::String& why,
                                CancelToken cancel)
{
    info = {};
    info.rate = reader.sampleRate;
    info.channels = reader.numChannels;
    info.frames = reader.lengthInFrames;
    info.bits = reader.bitsPerSample;
    return decode (info, start, end, why, cancel, [&] (juce::AudioBuffer<float>& buffer, std::int64_t at, int n)
                   { return reader.read (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), at, n); });
}

} // namespace agate::analysis
