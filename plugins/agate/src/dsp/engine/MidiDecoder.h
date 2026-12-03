#pragma once

#include "dsp/engine/Events.h"

#include <array>
#include <cstdint>
#include <span>

namespace agate::engine
{

/**
    MIDI 1.0 channel messages to engine Events, for every format's MIDI path (NOTES.md, Expression;
    ../../plugin/NOTES.md, (b)). It tracks the RPN selection per channel so an MPE configuration
    message (RPN 6 on channel 1 or 16) also yields an mpeLayout event; every message still passes
    through, so the engine sees the RPN CCs as it sees any CC. Audio thread: fixed state, no
    allocation, no lock (JUCE's MPEInstrument takes both).
*/
class MidiDecoder
{
public:
    static constexpr int maxEventsPerMessage = 2;

    MidiDecoder() noexcept { reset(); }

    void reset() noexcept;

    /** Decodes one message; writes up to maxEventsPerMessage events and returns how many. System messages give none. */
    int decode (const std::uint8_t* bytes, int size, std::int32_t time, std::span<Event, maxEventsPerMessage> out) noexcept;

private:
    static constexpr int none = 127;

    std::array<std::uint8_t, 16> rpnMsb {}, rpnLsb {};
};

} // namespace agate::engine
