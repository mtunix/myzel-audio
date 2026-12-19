#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_graphics/juce_graphics.h>

#include <vector>

/**
    The Map's edits on instrument data (src/ui/DESIGN.md, Map, Editing): pure functions on a copy of the instrument,
    which the view runs inside one EditorModel::edit or one gesture. Zones are named by ID; the first ID is the focus.
*/
namespace agate::ui::mapedit
{

enum class Edge
{
    none,
    left,       // keyLo
    right,      // keyHi
    top,        // velHi
    bottom      // velLo
};

/** The 8-step velocity grid of Snap: a lower edge at 1, 9, 17 … 121, an upper edge at 8, 16 … 120, 127. */
int snapLower (int velocity) noexcept;
int snapUpper (int velocity) noexcept;

/** Moves one edge of each zone by `delta` keys or velocities, each clamped to its own range. */
void resizeEdge (engine::Instrument&, const std::vector<juce::String>& ids, Edge, int delta);

/** The largest move inside 0 … 127 keys and 1 … 127 velocities for all the zones together, as near the asked one as fits. */
juce::Point<int> clampMove (const engine::Instrument&, const std::vector<juce::String>& ids, juce::Point<int> keysAndVelocities);

/** Moves the zones by keys (their root keys with them) and velocities; the delta is clamped first. */
void move (engine::Instrument&, const std::vector<juce::String>& ids, juce::Point<int> keysAndVelocities);

/** A copy of a zone made by an Alt-drag: its new ID and handle, drawn once when the drag starts. */
struct Copy
{
    juce::String from, id;
    engine::Handle handle = engine::noHandle;
};

std::vector<Copy> planCopies (const engine::Instrument&, const std::vector<juce::String>& ids, juce::Random&);

/** Adds the copies, each in its original's group, moved by the (clamped) delta; the originals stay. */
void copy (engine::Instrument&, const std::vector<Copy>&, juce::Point<int> keysAndVelocities);

/** Stack: every zone on the focus zone's keys, velocity 1 … 127 divided into equal layers, the lowest-lying zone softest. */
void stack (engine::Instrument&, const std::vector<juce::String>& ids);

/**
    Spread: the zones side by side at full velocity. With distinct root keys, each over the keys nearest its root (to
    the midpoints between roots, within the zones' extent); otherwise one key each from the lowest, each root moving
    with its zone.
*/
void spread (engine::Instrument&, const std::vector<juce::String>& ids);

} // namespace agate::ui::mapedit
