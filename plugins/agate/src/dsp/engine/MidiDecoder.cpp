#include "dsp/engine/MidiDecoder.h"

#include <algorithm>

namespace agate::engine
{

void MidiDecoder::reset() noexcept
{
    rpnMsb.fill ((std::uint8_t) none);
    rpnLsb.fill ((std::uint8_t) none);
}

int MidiDecoder::decode (const std::uint8_t* bytes, int size, std::int32_t time, std::span<Event, maxEventsPerMessage> out) noexcept
{
    if (bytes == nullptr || size < 1 || bytes[0] < 0x80 || bytes[0] >= 0xf0)
        return 0;

    const auto status = bytes[0] & 0xf0;
    const auto channel = bytes[0] & 0x0f;
    const auto needed = (status == 0xc0 || status == 0xd0) ? 2 : 3;
    if (size < needed)
        return 0;

    const int d1 = bytes[1] & 0x7f;
    const int d2 = needed == 3 ? bytes[2] & 0x7f : 0;

    Event e;
    e.time = time;
    e.channel = (std::int8_t) channel;

    switch (status)
    {
        case 0x80:
        case 0x90:
            e.type = (status == 0x90 && d2 > 0) ? EventType::noteOn : EventType::noteOff;
            e.key = (std::int16_t) d1;
            e.value = (float) d2 / 127.0f;
            break;

        case 0xa0:
            e.type = EventType::polyPressure;
            e.key = (std::int16_t) d1;
            e.value = (float) d2 / 127.0f;
            break;

        case 0xb0:
        {
            e.type = EventType::controlChange;
            e.number = (std::int16_t) d1;
            e.value = (float) d2;
            out[0] = e;

            // Data entry applies to the RPN selected; an NRPN selection deselects the RPN.
            if (d1 == 101 || d1 == 100)
                (d1 == 101 ? rpnMsb : rpnLsb)[(size_t) channel] = (std::uint8_t) d2;
            else if (d1 == 99 || d1 == 98)
                rpnMsb[(size_t) channel] = rpnLsb[(size_t) channel] = (std::uint8_t) none;
            else if (d1 == 6 && rpnMsb[(size_t) channel] == 0 && rpnLsb[(size_t) channel] == 6 && (channel == 0 || channel == 15))
            {
                Event layout;
                layout.time = time;
                layout.type = EventType::mpeLayout;
                layout.channel = (std::int8_t) channel;
                layout.number = channel == 0 ? 0 : 1;
                layout.value = (float) std::min (d2, 15);
                out[1] = layout;
                return 2;
            }

            return 1;
        }

        case 0xc0:
            return 0;

        case 0xd0:
            e.type = EventType::channelPressure;
            e.value = (float) d1 / 127.0f;
            break;

        case 0xe0:
            e.type = EventType::pitchBend;
            e.value = (float) ((d2 << 7 | d1) - 8192) / 8192.0f;
            break;

        default:
            return 0;
    }

    out[0] = e;
    return 1;
}

} // namespace agate::engine
