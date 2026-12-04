#pragma once

#include "dsp/engine/Instrument.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

// What the engine publishes for the UI, AgateMeasure and the saved state (PLAN.md, UI: zones light
// while they play, the voice and memory read-out, the Wave view's playheads, the status line's
// underruns; the latched key switch): plain atomics, written by the audio thread once per block
// (memoryBytes by the message thread, keySwitch as it changes), read anywhere without a lock.

namespace agate::engine
{

/** One pool voice: its zone's handle and its play position in file frames, packed so a reader never sees one voice's zone with another's position. */
struct VoiceTelemetry
{
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free);

    std::atomic<std::uint64_t> zoneAndFrame { 0 };     // 0: idle
    std::atomic<float> level { 0.0f };                  // ENV 1 × static gain at the last tick

    static constexpr std::uint64_t pack (Handle zone, std::int64_t frame) noexcept
    {
        return (std::uint64_t) zone << 32 | (std::uint32_t) std::max<std::int64_t> (0, std::min<std::int64_t> (frame, 0xffffffffLL));
    }

    static constexpr Handle zoneOf (std::uint64_t packed) noexcept { return (Handle) (packed >> 32); }
    static constexpr std::int64_t frameOf (std::uint64_t packed) noexcept { return (std::int64_t) (packed & 0xffffffffu); }
};

struct EngineTelemetry
{
    std::array<VoiceTelemetry, maxPoolVoices> voices;   // by pool slot

    std::atomic<int> activeVoices { 0 };                // counting voices (playing or releasing, not fading)
    std::atomic<int> polyphony { 64 };                  // the current snapshot's cap
    std::atomic<std::uint32_t> underruns { 0 };         // incremented by the audio thread; the UI may exchange (0)
    std::atomic<std::uint32_t> hardUnderruns { 0 };
    std::atomic<std::uint32_t> steals { 0 };
    std::atomic<std::uint32_t> forcedCuts { 0 };        // a fading voice cut because the whole pool was busy
    std::atomic<std::int64_t> memoryBytes { 0 };        // regions, rings and Flex slots of the current snapshot

    /** The latched key switch (mode last), −1 none, with the keySwitchEpoch of the snapshot it belongs to, packed so a reader never sees one epoch's key with another's. */
    std::atomic<std::uint64_t> keySwitch { packKeySwitch (0, -1) };

    static constexpr std::uint64_t packKeySwitch (std::uint32_t epoch, int key) noexcept
    {
        return (std::uint64_t) epoch << 32 | (std::uint32_t) (std::clamp (key, -1, numKeys - 1) + 1);
    }

    static constexpr std::uint32_t epochOf (std::uint64_t packed) noexcept { return (std::uint32_t) (packed >> 32); }
    static constexpr int keyOf (std::uint64_t packed) noexcept { return (int) (packed & 0xffffffffu) - 1; }

    /** Voices on a zone now (the Map lights it while this is not 0); any thread. */
    int voicesOn (Handle zone) const noexcept
    {
        int n = 0;
        for (const auto& v : voices)
            if (zone != noHandle && VoiceTelemetry::zoneOf (v.zoneAndFrame.load (std::memory_order_relaxed)) == zone)
                ++n;
        return n;
    }
};

} // namespace agate::engine
