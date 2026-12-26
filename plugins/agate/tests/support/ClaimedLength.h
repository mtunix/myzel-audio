#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

// Small sound files whose headers claim more audio than they hold (src/dsp/stream/NOTES.md, Load).

namespace agate::testing
{

/** 16-bit stereo of a rising ramp, so that a frame read tells where it came from. */
inline juce::AudioBuffer<float> rampAudio (int frames)
{
    juce::AudioBuffer<float> audio (2, frames);
    for (int i = 0; i < frames; ++i)
        for (int c = 0; c < 2; ++c)
            audio.setSample (c, i, (float) (i + 1) / 32768.0f * (c == 0 ? 1.0f : -1.0f));
    return audio;
}

inline juce::MemoryBlock encodedAs (juce::AudioFormat& format, const juce::AudioBuffer<float>& audio, double rate = 48000.0)
{
    juce::MemoryBlock bytes;
    {
        // The writer completes the header, and the stream trims the block, when they go.
        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::MemoryOutputStream> (bytes, false);
        const auto writer = format.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (rate).withNumChannels (audio.getNumChannels()).withBitsPerSample (16));
        if (writer != nullptr)
            writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }
    return bytes;
}

/** Overwrites the 32-bit size `offset` bytes after the first `chunk`. */
inline void claim (juce::MemoryBlock& bytes, const char* chunk, int offset, std::uint32_t value, bool bigEndian)
{
    for (size_t at = 0; at + (size_t) offset + 4 <= bytes.getSize(); ++at)
        if (std::memcmp (static_cast<const char*> (bytes.getData()) + at, chunk, 4) == 0)
        {
            const auto stored = bigEndian ? juce::ByteOrder::swapIfLittleEndian (value) : juce::ByteOrder::swapIfBigEndian (value);
            bytes.copyFrom (&stored, (int) at + offset, 4);
            return;
        }
    jassertfalse;
}

/** A WAV whose data chunk itself claims more than the file has left. */
inline juce::MemoryBlock claimingWav (int frames, std::uint32_t claimedFrames)
{
    juce::WavAudioFormat wav;
    auto bytes = encodedAs (wav, rampAudio (frames));
    claim (bytes, "RIFF", 4, std::numeric_limits<std::uint32_t>::max() - 7u, false);
    claim (bytes, "data", 4, claimedFrames * 4u, false);
    return bytes;
}

/** An RF64 WAV: the data chunk's own size is right, the 64-bit one in ds64, which counts, is not. */
inline juce::MemoryBlock claimingRf64 (int frames, std::int64_t claimedFrames)
{
    juce::MemoryBlock bytes;
    juce::MemoryOutputStream out (bytes, false);
    out.write ("RF64", 4);
    out.writeInt (-1);
    out.write ("WAVEds64", 8);
    out.writeInt (28);
    out.writeInt64 (claimedFrames * 4 + 72);
    out.writeInt64 (claimedFrames * 4);
    out.writeInt64 (claimedFrames);
    out.writeInt (0);
    out.write ("fmt ", 4);
    out.writeInt (16);
    out.writeShort (1);
    out.writeShort (2);
    out.writeInt (48000);
    out.writeInt (48000 * 4);
    out.writeShort (4);
    out.writeShort (16);
    out.write ("data", 4);
    out.writeInt (frames * 4);
    const auto audio = rampAudio (frames);
    for (int i = 0; i < frames; ++i)
        for (int c = 0; c < 2; ++c)
            out.writeShort ((short) juce::roundToInt (audio.getSample (c, i) * 32768.0f));
    out.flush();
    return bytes;
}

/** The formats whose headers name a length, each with `frames` in it and about a thousand million claimed. */
inline std::vector<std::pair<juce::String, juce::MemoryBlock>> claimingFiles (int frames)
{
    constexpr std::uint32_t claimed = 1000000000u;
    std::vector<std::pair<juce::String, juce::MemoryBlock>> files;
    files.emplace_back ("claims.wav", claimingRf64 (frames, claimed));

    juce::AiffAudioFormat aiff;
    auto a = encodedAs (aiff, rampAudio (frames));
    claim (a, "COMM", 10, claimed, true);
    claim (a, "SSND", 4, std::numeric_limits<std::int32_t>::max(), true);
    files.emplace_back ("claims.aiff", std::move (a));

    // STREAMINFO's length: the low 32 bits of the word at byte 18 of the file.
    juce::FlacAudioFormat flac;
    auto f = encodedAs (flac, rampAudio (frames));
    claim (f, "fLaC", 22, claimed, true);
    files.emplace_back ("claims.flac", std::move (f));
    return files;
}

} // namespace agate::testing
