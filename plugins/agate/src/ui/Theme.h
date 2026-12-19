#pragma once

#include "common/ui/workbench/Theme.h"

namespace agate::ui
{

using namespace myzel::workbench;

/** Agate draws with the lane palette alone (src/ui/DESIGN.md, Tokens): the kit's tokens, and these choices among them. */
namespace theme
{
    using namespace myzel::workbench::theme;

    /** The on-screen keys: white keys in the chosen segment's fill, black keys a step under the canvas (Dark) or the signal's core (Light). */
    inline juce::Colour whiteKey (const Tokens& t) { return t.trackActive; }
    inline juce::Colour blackKey (const Tokens& t) { return &t == &tokens (ThemeName::light) ? t.signalCore : t.canvas; }

    /** A held key: the accent's ink on the white keys (Light's fill is too pale on white), its fill on the black keys. */
    inline juce::Colour heldKey (const Tokens& t, bool black) { return black ? t.accentFill : t.accentText; }

    /** A group's colour, its zones' too: the categorical set "Stepped" at the group's `tint` (its place when it was made), a
        seventh cycling to the first (Settled 33). Always drawn with the group's name or number beside it. */
    inline const Category& groupTint (const Tokens& t, int tint) { return t.category (tint); }
}

} // namespace agate::ui
