#pragma once

#include "dsp/engine/Instrument.h"

#include <algorithm>
#include <cstdint>

// Agate's own MPE zone layout (NOTES.md, Expression; ../../plugin/NOTES.md, (b): JUCE's MPEInstrument
// locks and allocates). The lower zone's master is channel 1 and its members follow it upwards; the
// upper zone's master is channel 16 and its members follow it downwards. Channels are 0…15 here.

namespace agate::engine
{

enum class ChannelRole : std::uint8_t
{
    plain,          // no MPE zone: the channel is the instrument's, as every channel is with MPE off
    lowerMaster,
    upperMaster,
    lowerMember,
    upperMember
};

struct MpeLayout
{
    int lowerMembers = 0, upperMembers = 0;     // 0: the zone is off

    /** The instrument's setting; `both` splits the fourteen member channels evenly (NOTES.md, Implementation). */
    static MpeLayout fromMode (MpeMode mode) noexcept
    {
        switch (mode)
        {
            case MpeMode::lower: return { 15, 0 };
            case MpeMode::upper: return { 0, 15 };
            case MpeMode::both:  return { 7, 7 };
            case MpeMode::off:   break;
        }

        return {};
    }

    bool active() const noexcept { return lowerMembers > 0 || upperMembers > 0; }

    ChannelRole role (int channel) const noexcept
    {
        if (lowerMembers > 0)
        {
            if (channel == 0)
                return ChannelRole::lowerMaster;
            if (channel >= 1 && channel <= lowerMembers)
                return ChannelRole::lowerMember;
        }

        if (upperMembers > 0)
        {
            if (channel == 15)
                return ChannelRole::upperMaster;
            if (channel >= 15 - upperMembers && channel <= 14)
                return ChannelRole::upperMember;
        }

        return ChannelRole::plain;
    }

    bool isMember (int channel) const noexcept
    {
        const auto r = role (channel);
        return r == ChannelRole::lowerMember || r == ChannelRole::upperMember;
    }

    /** The channel the MIDI-channel rule sees, 1…16: a member counts as its zone's master (NOTES.md, Selection rules). */
    int ruleChannel (int channel) const noexcept
    {
        switch (role (channel))
        {
            case ChannelRole::lowerMember: return 1;
            case ChannelRole::upperMember: return 16;
            case ChannelRole::plain:
            case ChannelRole::lowerMaster:
            case ChannelRole::upperMaster: break;
        }

        return channel + 1;
    }

    /** An MPE configuration message (RPN 6): a zone that grows shrinks the other one so they never overlap. */
    void setZone (bool upper, int members) noexcept
    {
        members = std::clamp (members, 0, 15);
        auto& mine = upper ? upperMembers : lowerMembers;
        auto& other = upper ? lowerMembers : upperMembers;
        mine = members;

        if (mine == 15)
            other = 0;
        else if (mine > 0 && other > 0 && mine + other > 14)
            other = std::max (0, 14 - mine);
    }
};

} // namespace agate::engine
