#pragma once

#include "dsp/engine/Instrument.h"
#include "ui/KeyboardStrip.h"

namespace agate::ui
{

/**
    Where keys and velocities sit on the Map (src/ui/DESIGN.md, Map): the keys across in the keyboard strip's geometry,
    so a key's column lies over its key, velocity up. A key's column is what the keyboard shows of it at the black
    keys' height: a black key's span, a white key's span less the black keys beside it. Pure, for the self-test.
*/
struct MapGeometry
{
    juce::Rectangle<float> plot;            // the zones' area in the view, from the velocity axis to the right edge
    int lo = 24, hi = 107;                  // whole octaves, as the strip widens them
    float velTop = 127.0f;                  // the velocity whose row is at the plot's top
    float velSpan = 127.0f;                 // rows shown: 127 / the velocity zoom

    /** The key range as the strip widens it: C to B, at least an octave (KeyboardStrip::setKeys). */
    static juce::Range<int> wholeOctaves (juce::Range<int> keys) noexcept;

    KeyboardStrip::Geometry keys() const noexcept { return { lo, hi, plot.getWidth() }; }

    /** The key's column in view x; a key outside lo … hi lies off the plot, where it would be. */
    juce::Range<float> column (int key) const noexcept;

    /** The key whose column holds x, clamped to lo … hi. */
    int keyAt (float x) const noexcept;

    float rowHeight() const noexcept { return plot.getHeight() / std::max (1.0f, velSpan); }

    /** The top of velocity v's row. */
    float rowTop (float velocity) const noexcept { return plot.getY() + (velTop - velocity) * rowHeight(); }

    /** The velocity whose row holds y, clamped to 1 … 127. */
    int velocityAt (float y) const noexcept;

    /** The zone's keys and velocities as a rectangle in the view (unclipped). */
    juce::Rectangle<float> zoneRect (const engine::Zone&) const noexcept;
};

} // namespace agate::ui
