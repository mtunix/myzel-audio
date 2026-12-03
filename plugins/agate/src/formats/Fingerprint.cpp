#include "formats/Fingerprint.h"

#include <cstring>
#include <vector>

namespace agate::formats
{

namespace
{
    constexpr std::uint64_t prime1 = 0x9E3779B185EBCA87ull;
    constexpr std::uint64_t prime2 = 0xC2B2AE3D27D4EB4Full;
    constexpr std::uint64_t prime3 = 0x165667B19E3779F9ull;
    constexpr std::uint64_t prime4 = 0x85EBCA77C2B2AE63ull;
    constexpr std::uint64_t prime5 = 0x27D4EB2F165667C5ull;

    constexpr std::uint64_t rotl (std::uint64_t x, int r) noexcept { return (x << r) | (x >> (64 - r)); }

    std::uint64_t read64 (const unsigned char* p) noexcept
    {
        std::uint64_t v;
        std::memcpy (&v, p, 8);
        return juce::ByteOrder::swapIfBigEndian (v);
    }

    std::uint32_t read32 (const unsigned char* p) noexcept
    {
        std::uint32_t v;
        std::memcpy (&v, p, 4);
        return juce::ByteOrder::swapIfBigEndian (v);
    }

    constexpr std::uint64_t accumulate (std::uint64_t acc, std::uint64_t lane) noexcept
    {
        return rotl (acc + lane * prime2, 31) * prime1;
    }

    constexpr std::uint64_t mergeAccumulator (std::uint64_t h, std::uint64_t acc) noexcept
    {
        return (h ^ accumulate (0, acc)) * prime1 + prime4;
    }

    /** The spec's steps 4–6: the length, the remaining bytes, the avalanche. */
    std::uint64_t finish (std::uint64_t h, std::uint64_t length, const unsigned char* p, std::size_t remaining) noexcept
    {
        h += length;

        for (; remaining >= 8; p += 8, remaining -= 8)
            h = rotl (h ^ accumulate (0, read64 (p)), 27) * prime1 + prime4;

        if (remaining >= 4)
        {
            h = rotl (h ^ ((std::uint64_t) read32 (p) * prime1), 23) * prime2 + prime3;
            p += 4;
            remaining -= 4;
        }

        for (; remaining > 0; ++p, --remaining)
            h = rotl (h ^ ((std::uint64_t) *p * prime5), 11) * prime1;

        h ^= h >> 33;
        h *= prime2;
        h ^= h >> 29;
        h *= prime3;
        h ^= h >> 32;
        return h;
    }

    std::uint64_t convergeAccumulators (const std::uint64_t (&acc)[4]) noexcept
    {
        auto h = rotl (acc[0], 1) + rotl (acc[1], 7) + rotl (acc[2], 12) + rotl (acc[3], 18);
        for (auto a : acc)
            h = mergeAccumulator (h, a);
        return h;
    }

    void consumeStripe (std::uint64_t (&acc)[4], const unsigned char* p) noexcept
    {
        for (int i = 0; i < 4; ++i)
            acc[i] = accumulate (acc[i], read64 (p + 8 * i));
    }
} // namespace

std::uint64_t xxh64 (const void* data, std::size_t size, std::uint64_t seed) noexcept
{
    Xxh64 hash (seed);
    hash.update (data, size);
    return hash.digest();
}

Xxh64::Xxh64 (std::uint64_t s) noexcept
    : seed (s)
{
    acc[0] = seed + prime1 + prime2;
    acc[1] = seed + prime2;
    acc[2] = seed;
    acc[3] = seed - prime1;
}

void Xxh64::update (const void* data, std::size_t size) noexcept
{
    if (size == 0)
        return;

    auto* p = static_cast<const unsigned char*> (data);
    total += size;

    if (buffered > 0)
    {
        const auto take = std::min (size, sizeof (buffer) - buffered);
        std::memcpy (buffer + buffered, p, take);
        buffered += take;
        p += take;
        size -= take;

        if (buffered < sizeof (buffer))
            return;

        consumeStripe (acc, buffer);
        buffered = 0;
    }

    for (; size >= 32; p += 32, size -= 32)
        consumeStripe (acc, p);

    if (size > 0)
    {
        std::memcpy (buffer, p, size);
        buffered = size;
    }
}

std::uint64_t Xxh64::digest() const noexcept
{
    const auto h = total >= 32 ? convergeAccumulators (acc) : seed + prime5;
    return finish (h, total, buffer, buffered);
}

juce::String toHex (std::uint64_t v)
{
    return juce::String::toHexString ((juce::int64) v).paddedLeft ('0', 16);
}

std::optional<std::uint64_t> fromHex (const juce::String& s)
{
    if (s.length() != 16 || ! s.containsOnly ("0123456789abcdefABCDEF"))
        return std::nullopt;

    std::uint64_t v = 0;
    for (auto c : s)
        v = (v << 4) | (std::uint64_t) juce::CharacterFunctions::getHexDigitValue (c);

    return v;
}

std::optional<engine::Fingerprint> fingerprintOf (juce::InputStream& in)
{
    const auto size = (std::int64_t) in.getTotalLength();
    if (size < 0)
        return std::nullopt;

    const auto head = std::min (size, fingerprintSpan);
    const auto tail = std::min (size - head, fingerprintSpan);

    std::vector<char> bytes ((size_t) (head + tail));

    if (head > 0 && (! in.setPosition (0) || in.read (bytes.data(), (int) head) != (int) head))
        return std::nullopt;

    if (tail > 0 && (! in.setPosition (size - tail) || in.read (bytes.data() + head, (int) tail) != (int) tail))
        return std::nullopt;

    return engine::Fingerprint { size, xxh64 (bytes.data(), bytes.size()) };
}

std::optional<engine::Fingerprint> fingerprintOf (const juce::File& file)
{
    juce::FileInputStream in (file);

    if (! in.openedOk() || ! file.existsAsFile())
        return std::nullopt;

    return fingerprintOf (in);
}

} // namespace agate::formats
