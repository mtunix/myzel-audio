#pragma once

// Helpers for the tests of .multisample, .agatepack, relink and the embedded session state: scratch
// folders, synthetic audio files, the committed test material, a buffer between pages that fault
// when read (POSIX), and the comparison of instruments on a format's carried field set.

#include "dsp/engine/InstrumentModel.h"
#include "formats/AgateDocument.h"
#include "formats/Fingerprint.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstring>
#include <optional>
#include <string>
#include <vector>

#if JUCE_LINUX || JUCE_MAC || JUCE_BSD
 #include <sys/mman.h>
 #include <unistd.h>
 #define AGATE_PACK_GUARD_PAGES 1
#else
 #define AGATE_PACK_GUARD_PAGES 0
#endif

namespace agate::testing::pack
{

inline juce::File formatsData (const juce::String& relative)
{
    return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats").getChildFile (relative);
}

/** A scratch folder, deleted with its contents at the end of the test. */
struct Scratch
{
    juce::File dir;

    explicit Scratch (const char* name)
    {
        dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                  .getChildFile ("agate-pack-tests")
                  .getChildFile (juce::String (name) + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        REQUIRE (dir.createDirectory());
    }

    ~Scratch() { dir.deleteRecursively(); }

    Scratch (const Scratch&) = delete;
    Scratch& operator= (const Scratch&) = delete;
};

/** A deterministic tone with a seed-dependent shape, `frames` long. */
inline juce::AudioBuffer<float> toneOf (int channels, int frames, int seed)
{
    juce::AudioBuffer<float> audio (channels, frames);
    juce::Random rng (seed);
    const auto f = 0.01 + 0.04 * rng.nextDouble();
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            audio.setSample (c, i, (float) (0.4 * std::sin (f * i + c) + 0.05 * (rng.nextFloat() - 0.5f)));
    return audio;
}

/** Writes WAV, AIFF or FLAC by the file's extension; integer PCM at `bits`, or 32-bit float. */
inline void writeAudio (const juce::File& file, const juce::AudioBuffer<float>& audio, double rate, int bits, bool floatingPoint = false)
{
    REQUIRE (file.getParentDirectory().createDirectory());
    file.deleteFile();
    std::unique_ptr<juce::AudioFormat> format;
    const auto ext = file.getFileExtension().toLowerCase();
    if (ext == ".aif" || ext == ".aiff")
        format = std::make_unique<juce::AiffAudioFormat>();
    else if (ext == ".flac")
        format = std::make_unique<juce::FlacAudioFormat>();
    else
        format = std::make_unique<juce::WavAudioFormat>();

    std::unique_ptr<juce::OutputStream> out = file.createOutputStream();
    REQUIRE (out != nullptr);
    auto writer = format->createWriterFor (out, juce::AudioFormatWriterOptions {}
                                                    .withSampleRate (rate)
                                                    .withNumChannels (audio.getNumChannels())
                                                    .withBitsPerSample (bits)
                                                    .withSampleFormat (floatingPoint ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                                     : juce::AudioFormatWriterOptions::SampleFormat::automatic));
    REQUIRE (writer != nullptr);
    REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
}

/** What a reader decodes, every channel, as float. */
inline std::optional<juce::AudioBuffer<float>> decode (std::unique_ptr<juce::InputStream> stream)
{
    if (stream == nullptr)
        return std::nullopt;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::move (stream)));
    if (reader == nullptr)
        return std::nullopt;
    juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
    if (! reader->read (&audio, 0, (int) reader->lengthInSamples, 0, true, true))
        return std::nullopt;
    return audio;
}

inline bool sameAudio (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;
    for (int c = 0; c < a.getNumChannels(); ++c)
        if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) a.getNumSamples()) != 0)
            return false;
    return true;
}

inline std::string bytesOf (const juce::File& file)
{
    juce::MemoryBlock block;
    REQUIRE (file.loadFileAsData (block));
    return std::string (static_cast<const char*> (block.getData()), block.getSize());
}

/** XXH64 over the whole file (the fingerprint reads only its head and tail). */
inline std::uint64_t fullXxh64 (const juce::File& file)
{
    formats::Xxh64 hash;
    juce::FileInputStream in (file);
    REQUIRE (in.openedOk());
    std::vector<char> block (1 << 20);
    for (;;)
    {
        const auto got = in.read (block.data(), (int) block.size());
        if (got <= 0)
            break;
        hash.update (block.data(), (size_t) got);
    }
    return hash.digest();
}

//==============================================================================
/** Room for inputs up to `capacity` bytes, ending at a page that faults when read (POSIX). */
class GuardedBytes
{
public:
    explicit GuardedBytes (size_t capacity)
    {
       #if AGATE_PACK_GUARD_PAGES
        page = (size_t) sysconf (_SC_PAGESIZE);
        dataPages = (capacity + page - 1) / page + 1;
        total = (dataPages + 2) * page;
        auto* p = mmap (nullptr, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        REQUIRE (p != MAP_FAILED);
        base = static_cast<char*> (p);
        REQUIRE (mprotect (base, page, PROT_NONE) == 0);
        REQUIRE (mprotect (base + (dataPages + 1) * page, page, PROT_NONE) == 0);
       #else
        fallback.resize (capacity);
       #endif
    }

    ~GuardedBytes()
    {
       #if AGATE_PACK_GUARD_PAGES
        munmap (base, total);
       #endif
    }

    GuardedBytes (const GuardedBytes&) = delete;
    GuardedBytes& operator= (const GuardedBytes&) = delete;

    const char* place (const std::string& bytes)
    {
       #if AGATE_PACK_GUARD_PAGES
        REQUIRE (bytes.size() <= (dataPages - 1) * page);
        auto* at = base + page + dataPages * page - bytes.size();
        std::memcpy (at, bytes.data(), bytes.size());
        return at;
       #else
        fallback.assign (bytes.begin(), bytes.end());
        return fallback.data();
       #endif
    }

private:
   #if AGATE_PACK_GUARD_PAGES
    size_t page = 0, dataPages = 0, total = 0;
    char* base = nullptr;
   #else
    std::vector<char> fallback;
   #endif
};

} // namespace agate::testing::pack
