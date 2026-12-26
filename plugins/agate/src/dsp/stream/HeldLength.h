#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cstdint>

// A length is a header's word (NOTES.md, Load): one that claims more than the file can hold would be
// allocated and read as silence. Bounded once, where a reader is opened.

namespace agate::stream
{

/** No codec Agate reads packs more frames into a byte: FLAC at most 65 535 in 10, Vorbis 4 096 in 1. */
inline constexpr std::int64_t mostFramesPerByte = 8192;

/** Bounds the reader's length by what its stream's bytes can hold; a length a file can hold stays as it is. */
inline void boundLength (juce::AudioFormatReader& reader)
{
    const auto bytes = reader.input != nullptr ? reader.input->getTotalLength() : -1;
    if (bytes < 0)
        return;

    const auto& name = reader.getFormatName();
    const auto pcm = name == "WAV file" || name == "AIFF file";
    const auto bytesPerFrame = (std::int64_t) reader.numChannels * (std::int64_t) reader.bitsPerSample / 8;
    const auto most = pcm && bytesPerFrame > 0 ? bytes / bytesPerFrame : bytes * mostFramesPerByte;
    reader.lengthInSamples = std::clamp<juce::int64> (reader.lengthInSamples, 0, most);
}

} // namespace agate::stream
