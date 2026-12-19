#include "dsp/analysis/Crop.h"

#include "dsp/analysis/AudioFile.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <numbers>
#include <unordered_map>

namespace agate::analysis
{

namespace
{
    bool crossesZero (const std::vector<float>& m, std::int64_t i) noexcept
    {
        if (i <= 0 || i >= (std::int64_t) m.size())
            return i == 0;
        const auto a = m[(std::size_t) i - 1], b = m[(std::size_t) i];
        return (a < 0.0f) != (b < 0.0f) || ! (std::abs (b) > 0.0f);
    }
}

double raisedCosine (double x) noexcept
{
    return 0.5 - 0.5 * std::cos (std::numbers::pi * std::clamp (x, 0.0, 1.0));
}

CropResult findCrop (const Audio& audio, float thresholdDb)
{
    CropResult r;
    const auto length = audio.frames();
    const auto fs = audio.rate;
    r.start = audio.offset;
    r.end = audio.offset + length;
    const auto block = std::max<std::int64_t> (1, (std::int64_t) std::nearbyint (0.001 * fs));
    const auto blocks = (length + block - 1) / block;

    float peak = 0.0f;
    std::vector<float> envelope ((std::size_t) blocks, 0.0f);
    for (const auto& ch : audio.channels)
        for (std::int64_t i = 0; i < length; ++i)
        {
            auto& e = envelope[(std::size_t) (i / block)];
            e = std::max (e, std::abs (ch[(std::size_t) i]));
            peak = std::max (peak, e);
        }
    if (peak <= 0.0f)
    {
        r.silent = true;
        return r;
    }
    const auto threshold = peak * (float) std::pow (10.0, (double) std::clamp (thresholdDb, -90.0f, -30.0f) / 20.0);
    std::int64_t first = -1, last = -1;
    for (std::int64_t b = 0; b < blocks; ++b)
        if (envelope[(std::size_t) b] > threshold)
        {
            if (first < 0)
                first = b;
            last = b;
        }

    const auto& m = audio.mono;
    auto start = std::max<std::int64_t> (0, first * block - (std::int64_t) std::nearbyint (0.005 * fs));
    for (auto i = start; i >= std::max<std::int64_t> (0, start - block); --i)
        if (crossesZero (m, i))
        {
            start = i;
            break;
        }

    auto end = std::min (length, (last + 1) * block + block);
    for (auto i = end; i <= std::min (length, end + block); ++i)
        if (i == length || crossesZero (m, i))
        {
            end = i;
            break;
        }
    end = std::min (length, std::max (end, start + (std::int64_t) std::nearbyint (0.01 * fs)));

    r.start = audio.offset + start;
    r.end = audio.offset + end;
    const auto fade = std::min<std::int64_t> ((std::int64_t) std::nearbyint (0.001 * fs), (end - start) / 2);
    r.fadeIn = r.fadeOut = fade;
    return r;
}

void runCropStage (StageContext& context)
{
    context.result.crop = findCrop (context.audio, context.request.options.cropThresholdDb);
}

std::vector<std::vector<float>> applyCrop (const std::vector<std::vector<float>>& channels, const CropResult& c)
{
    std::vector<std::vector<float>> out;
    for (const auto& ch : channels)
    {
        const auto start = std::clamp<std::int64_t> (c.start, 0, (std::int64_t) ch.size());
        const auto end = std::clamp<std::int64_t> (c.end, start, (std::int64_t) ch.size());
        std::vector<float> y (ch.begin() + start, ch.begin() + end);
        const auto n = (std::int64_t) y.size();
        for (std::int64_t i = 0; i < std::min (c.fadeIn, n); ++i)
            y[(std::size_t) i] *= (float) raisedCosine ((double) i / (double) c.fadeIn);
        for (std::int64_t i = std::max<std::int64_t> (0, n - c.fadeOut); i < n; ++i)
            y[(std::size_t) i] *= (float) raisedCosine ((double) (n - i) / (double) c.fadeOut);
        out.push_back (std::move (y));
    }
    return out;
}

juce::String writeCroppedFile (const CropFileRequest& request)
{
    if (request.destination == request.source)
        return "Crop never writes over its source";
    FileInfo info;
    juce::String why;
    auto audio = readAudio (request.source, request.crop.start, request.crop.end, info, why);
    if (! audio)
        return why;

    auto relative = request.crop;
    relative.start = 0;
    relative.end = request.crop.end - request.crop.start;
    const auto cropped = applyCrop (audio->channels, relative);

    std::unordered_map<juce::String, juce::String> metadata;
    if (request.rootKey)
    {
        metadata.insert_or_assign ("MidiUnityNote", juce::String (*request.rootKey));
        metadata.insert_or_assign ("MidiPitchFraction", "0");
    }
    if (request.loop && request.loop->mode != engine::LoopMode::off)
    {
        const auto s = request.loop->start - request.crop.start;
        const auto e = request.loop->end - request.crop.start;
        if (s >= 0 && e > s && e <= relative.end)
        {
            if (! request.rootKey)
                metadata.insert_or_assign ("MidiUnityNote", "60");
            metadata.insert_or_assign ("NumSampleLoops", "1");
            metadata.insert_or_assign ("Loop0Type", juce::String (request.loop->mode == engine::LoopMode::alternate ? 1 : request.loop->mode == engine::LoopMode::reverse ? 2 : 0));
            metadata.insert_or_assign ("Loop0Start", juce::String (s));
            metadata.insert_or_assign ("Loop0End", juce::String (e - 1));        // smpl's end is inclusive
        }
    }

    // Written beside the destination and moved over it once complete: a failed write never leaves a partial file there.
    const auto temporary = request.destination.getSiblingFile (request.destination.getFileName() + ".part");
    temporary.deleteFile();
    auto stream = temporary.createOutputStream();
    if (stream == nullptr)
        return "the new file could not be created";
    juce::WavAudioFormat wav;
    const auto bits = info.floatingPoint ? 32 : 24;
    std::unique_ptr<juce::OutputStream> out (stream.release());
    auto options = juce::AudioFormatWriterOptions {}
                       .withSampleRate (info.rate)
                       .withNumChannels (info.channels)
                       .withBitsPerSample (bits)
                       .withMetadataValues (metadata)
                       .withSampleFormat (info.floatingPoint ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                             : juce::AudioFormatWriterOptions::SampleFormat::automatic);
    auto writer = wav.createWriterFor (out, options);
    if (writer == nullptr)
        return "the WAV writer refused the format";
    std::vector<const float*> pointers;
    for (const auto& ch : cropped)
        pointers.push_back (ch.data());
    const auto wrote = writer->writeFromFloatArrays (pointers.data(), (int) pointers.size(), (int) relative.end);
    writer.reset();
    if (! wrote || ! temporary.moveFileTo (request.destination))
    {
        temporary.deleteFile();
        return "the new file could not be written";
    }
    return {};
}

} // namespace agate::analysis
