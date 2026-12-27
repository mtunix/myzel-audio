#pragma once

#include <cstdint>

namespace spinel::learn
{

/** What a double is doing; its lead's window shows the same (link::DoubleSlot::status). */
enum class Status : std::uint32_t
{
    noLead,         // nobody to follow
    notLearned,
    armed,          // Learn pressed, waiting for the song to play
    listening,
    working,
    learned,
    changed,        // the double is not the one that was learned, here or in some part heard since
    leadChanged,    // the lead is not: the double still goes to where it was
    leadSilent,     // the last Learn heard no lead,
    doubleSilent,   // no double,
    tooShort        // or not enough of either
};

inline bool isLearning (Status s) noexcept { return s == Status::armed || s == Status::listening || s == Status::working; }

} // namespace spinel::learn
