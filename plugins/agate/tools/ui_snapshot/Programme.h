#pragma once

#include "dsp/engine/Instrument.h"
#include "plugin/PluginProcessor.h"

/**
    The snapshot tool's sound: the test instrument from the committed corpus excerpts (three groups, as the demo test
    builds it: tests/DemoTests.cpp) and a deterministic phrase on it. Every scene starts from the same state.
*/
namespace agate::snapshot
{

/** Three groups (Ensemble, Trumpet, Upright) with looped and one-shot zones, a key-switch-free layout, handles assigned. */
engine::Instrument testInstrument();

/** Loads the test instrument into the processor (into RAM, no streaming) and waits until it plays; false on a timeout. */
bool loadTestInstrument (AgateProcessor&);

/** Chords on channel 1, a line on channel 2, arpeggios on channel 3: 12 s, then it repeats. */
juce::MidiBuffer phrase (double rate);

inline constexpr double phraseSeconds = 12.6;

/** A second of a decaying tone whose header says 400 Hz, written to the temporary folder: a rate Flex does not work at. */
juce::File slowFile();

} // namespace agate::snapshot
