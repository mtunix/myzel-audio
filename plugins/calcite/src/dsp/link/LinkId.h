#pragma once

#include <juce_core/juce_core.h>

#include <random>

namespace calcite::link
{

/** A Tap's identity across sessions: 16 lower-case hex digits, random per new Tap, kept by the
    session; Switch stores the one it plays (PLAN.md, The two plugins). All zeros means none. */
inline bool isValidId (const juce::String& id)
{
    return id.length() == 16 && id.containsOnly ("0123456789abcdef") && id != "0000000000000000";
}

inline juce::String makeId()
{
    std::random_device device;
    juce::uint64 value = 0;
    while (value == 0)
        value = (static_cast<juce::uint64> (device()) << 32) ^ static_cast<juce::uint64> (device());
    return juce::String::toHexString (static_cast<juce::int64> (value)).paddedLeft ('0', 16);
}

} // namespace calcite::link
