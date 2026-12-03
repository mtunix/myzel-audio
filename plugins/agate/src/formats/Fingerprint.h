#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <cstddef>
#include <cstdint>
#include <optional>

// The sample fingerprint (NOTES.md, Fingerprint; PLAN.md Settled 17): the file's size and XXH64
// (seed 0) over its first 64 KiB and its last min (64 KiB, size − 64 KiB) bytes, written as 16
// lowercase hex digits. XXH64 is implemented here from xxHash's specification (doc/xxhash_spec.md,
// BSD-2-Clause, Yann Collet) and checked against its published test vectors.

namespace agate::formats
{

inline constexpr std::int64_t fingerprintSpan = 65536;

std::uint64_t xxh64 (const void* data, std::size_t size, std::uint64_t seed = 0) noexcept;

/** XXH64 over a stream of blocks, equal to the one-shot hash of their concatenation. */
class Xxh64
{
public:
    explicit Xxh64 (std::uint64_t seed = 0) noexcept;

    void update (const void* data, std::size_t size) noexcept;
    std::uint64_t digest() const noexcept;

private:
    std::uint64_t acc[4] {};
    std::uint64_t seed;
    std::uint64_t total = 0;
    unsigned char buffer[32] {};
    std::size_t buffered = 0;
};

/** 16 lowercase hex digits. */
juce::String toHex (std::uint64_t);

/** Exactly 16 hex digits, either case; anything else fails. */
std::optional<std::uint64_t> fromHex (const juce::String&);

/** The fingerprint of a stream of known length, read from its start and its end; nullopt if a read fails. */
std::optional<engine::Fingerprint> fingerprintOf (juce::InputStream&);

/** The fingerprint of a file (two reads of at most 64 KiB); nullopt if it cannot be read. */
std::optional<engine::Fingerprint> fingerprintOf (const juce::File&);

} // namespace agate::formats
