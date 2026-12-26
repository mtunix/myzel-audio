#include "dsp/flex/RenderFlex.h"

#include "dsp/flex/FlexVoice.h"
#include "dsp/player/Player.h"
#include "dsp/stream/CleanSamples.h"
#include "dsp/stream/HeldLength.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <vector>

namespace agate::flex
{

juce::AudioBuffer<float> renderFlex (const juce::AudioBuffer<float>& audio, double fileRate, const RenderSettings& r,
                                     std::int64_t* stretchedLength)
{
    const auto frames = (std::int64_t) audio.getNumSamples();
    const auto channels = std::clamp (audio.getNumChannels(), 1, 2);
    const auto end = r.end < 0 ? frames : std::min (r.end, frames);
    const auto start = std::clamp<std::int64_t> (r.start, 0, end);
    const auto voice = FlexVoice::make ({ r.type, channels, fileRate }, 0);
    if (end <= start || voice == nullptr)
        return {};

    // The file as one resident region, padded with zeros as the store pads a file's ends.
    std::array<std::vector<float>, 2> planes;
    for (int c = 0; c < channels; ++c)
    {
        planes[(size_t) c].assign ((size_t) (frames + 2 * stream::padFrames), 0.0f);
        std::copy_n (audio.getReadPointer (c), frames, planes[(size_t) c].begin() + stream::padFrames);
    }

    stream::SampleData data;
    data.fileRate = fileRate;
    data.channels = channels;
    data.frames = frames;
    data.numRegions = 1;
    data.wholeFile = true;
    auto& region = data.regions[0];
    region.count = frames;
    for (int c = 0; c < channels; ++c)
    {
        region.even[(size_t) c] = planes[(size_t) c].data() + stream::padFrames;
        region.odd[(size_t) c] = region.even[(size_t) c];
    }
    data.ready.store (true);

    Start s;
    s.source = { &data, nullptr };
    s.region.start = start;
    s.region.end = end;
    s.speed = std::clamp (r.speed, 1.0 / 32.0, 32.0);

    // The FIFO's frames in ticks, as the live voice's player reads them at ratio 1.
    std::array<std::vector<float>, 2> out;
    if (voice->start (s) != Supply::enough)
        return {};

    auto view = voice->output();
    for (std::int64_t x = 0;; x += player::tickSamples)
    {
        if (voice->finished (x))
            break;
        if (voice->refill (x, 1.0, s.speed, 1.0, 0) != Supply::enough)
            return {};

        for (auto f = x; f < x + player::tickSamples; ++f)
        {
            stream::FrameRun run;
            if (! view.find (f, run))
                return {};
            for (int c = 0; c < channels; ++c)
                out[(size_t) c].push_back (*run.evenAt (c, f));
        }
        view.keep (x + player::tickSamples - stream::padFrames, x + player::tickSamples + stream::padFrames);
    }

    if (stretchedLength != nullptr)
        *stretchedLength = voice->endFrame() != Timeline::unknown ? std::min<std::int64_t> (voice->endFrame(), (std::int64_t) out[0].size())
                                                                 : (std::int64_t) out[0].size();

    juce::AudioBuffer<float> result (channels, (int) out[0].size());
    for (int c = 0; c < channels; ++c)
        std::copy (out[(size_t) c].begin(), out[(size_t) c].end(), result.getWritePointer (c));
    return result;
}

bool renderFlexFile (const juce::File& source, const juce::File& destination, const RenderSettings& r, juce::String* error,
                     std::int64_t* stretchedLength)
{
    auto fail = [error] (const juce::String& why)
    {
        if (error != nullptr)
            *error = why;
        return false;
    };

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (source));
    if (reader == nullptr)
        return fail ("cannot read " + source.getFullPathName());

    if (! acceptsFileRate (reader->sampleRate))
        return fail (fileRateRefusal (reader->sampleRate));

    stream::boundLength (*reader);
    const auto channels = (int) std::clamp<unsigned int> (reader->numChannels, 1, 2);
    juce::AudioBuffer<float> audio (channels, (int) reader->lengthInSamples);
    if (! reader->read (&audio, 0, audio.getNumSamples(), 0, true, channels > 1))
        return fail ("cannot read " + source.getFullPathName());
    for (int c = 0; c < channels; ++c)
        stream::cleanSamples (audio.getWritePointer (c), audio.getNumSamples());

    const auto rendered = renderFlex (audio, reader->sampleRate, r, stretchedLength);
    if (rendered.getNumSamples() == 0)
        return fail ("nothing to render");

    if (! destination.getParentDirectory().createDirectory())
        return fail ("cannot create " + destination.getParentDirectory().getFullPathName());

    const auto temporary = destination.getSiblingFile (destination.getFileName() + ".part");
    {
        juce::WavAudioFormat wav;
        auto stream = temporary.createOutputStream();
        if (stream == nullptr)
            return fail ("cannot write " + temporary.getFullPathName());

        std::unique_ptr<juce::OutputStream> owned (stream.release());
        const auto options = juce::AudioFormatWriterOptions {}
                                 .withSampleRate (reader->sampleRate)
                                 .withNumChannels (channels)
                                 .withBitsPerSample (32)
                                 .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        const auto writer = wav.createWriterFor (owned, options);
        if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (rendered, 0, rendered.getNumSamples()))
            return fail ("cannot write " + temporary.getFullPathName());
    }

    if (! temporary.moveFileTo (destination))
        return fail ("cannot write " + destination.getFullPathName());
    return true;
}

juce::File renderedFileFor (const juce::File& instrument, const juce::String& zoneId)
{
    return instrument.getSiblingFile (instrument.getFileNameWithoutExtension() + " Flex").getChildFile (zoneId + ".wav");
}

} // namespace agate::flex
