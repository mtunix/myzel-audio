#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <optional>

// Drag MIDI (NOTES.md, Drag MIDI; PLAN.md, Two depths): the slice pattern as a Standard MIDI File the
// UI drags out to the host. Message thread.

namespace agate::build
{

inline constexpr int sliceMidiTicksPerQuarter = 960;
inline constexpr int sliceMidiVelocity = 100;

/**
    One note per slice, on its key, at its position in the sound, each held to the next slice's start:
    slices that follow the tempo (Flex, Follow tempo) are placed by their beats at the set's tempo, the
    rest by their seconds at the host tempo, so the file played at the host tempo replays the sound.
    One track, the host tempo and 4/4; empty when the instrument has no slice set.
*/
juce::MidiFile sliceMidi (const engine::Instrument&, double hostTempo);

/** Writes sliceMidi to a file in `folder` named after the sound; the file, or none when there is nothing to write. */
juce::File writeSliceMidi (const engine::Instrument&, double hostTempo, const juce::File& folder);

} // namespace agate::build
