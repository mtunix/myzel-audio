#pragma once

#include "common/ui/workbench/Theme.h"

#include <vector>

namespace halite::ui
{

using namespace myzel::workbench;

/**
    Halite's colours: the workbench's tokens, with the Ess band as the accent (accentFill, accentText), and Harsh,
    the same accent deeper (src/ui/DESIGN.md, Tokens).
*/
struct Tokens : myzel::workbench::Tokens
{
    juce::Colour harshFill, harshText;
};

namespace theme
{
    using namespace myzel::workbench::theme;

    const Tokens& tokens (ThemeName) noexcept;

    /** The theme every Halite editor in this process draws with now (message thread). */
    const Tokens& current() noexcept;

    /** Every text and value read-out pairing the editor draws, with the ratio it must meet. */
    std::vector<ContrastPair> contrastPairs (const Tokens&);

    /** The Harsh threshold chip's fill strength while Harsh is off. */
    inline constexpr float dimmedChipAlpha = 0.6f;
}

} // namespace halite::ui
