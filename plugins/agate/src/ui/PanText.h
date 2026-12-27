#pragma once

#include "common/plugin/TypedNumber.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <optional>

namespace agate::ui
{

/** A zone's or group's pan, -1 … 1: "C", "25 L", "100 R". */
inline juce::String panText (float pan)
{
    const auto p = juce::roundToInt (pan * 100.0f);
    return p == 0 ? juce::String ("C") : juce::String (std::abs (p)) + (p < 0 ? " L" : " R");
}

/** Reads what panText prints, the side in front too ("L 25"), a signed number, or none. */
inline std::optional<float> panFromText (const juce::String& typed)
{
    const auto s = myzel::plugin::plainNumber (typed).trim().toUpperCase();
    if (s == "C" || s == "CENTRE" || s == "CENTER")
        return 0.0f;
    const auto n = myzel::plugin::numberAnywhereIn (s);
    if (! n.has_value())
        return std::nullopt;
    const auto left = s.startsWithChar ('L') || s.endsWithChar ('L') || s.endsWith ("LEFT");
    const auto right = s.startsWithChar ('R') || s.endsWithChar ('R') || s.endsWith ("RIGHT");
    return juce::jlimit (-1.0f, 1.0f, (left ? -std::abs (*n) : right ? std::abs (*n) : *n) / 100.0f);
}

} // namespace agate::ui
