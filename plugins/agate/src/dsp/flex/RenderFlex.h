#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

// Render Flex (NOTES.md, Render Flex): the zone's [start, end) through the same stretcher a live
// voice runs, offline, at a fixed Speed and p = 1, written as a sample the zone then plays as plain
// audio. Worker thread; never the audio thread.

namespace agate::flex
{

struct RenderSettings
{
    engine::FlexType type = engine::FlexType::rhythmic;
    double speed = 1.0;                     // s: the zone's Speed (and Follow tempo's factor, when fixed)
    std::int64_t start = 0, end = -1;       // file frames; end −1: the file's end
};

/**
    The stretched audio at the file's rate: FIFO frame 0 is `start`, and it runs until the stretcher's
    tail after `end` has rung out, as long as a live voice plays. Empty for an empty range or a rate Flex does not work at.
    `stretchedLength` gets the frame where the render reached `end`: the zone's own length, which the
    tail follows (the length a rendered zone scales its loop and fades by).
*/
juce::AudioBuffer<float> renderFlex (const juce::AudioBuffer<float>& audio, double fileRate, const RenderSettings&,
                                     std::int64_t* stretchedLength = nullptr);

/** Reads `source`, renders it and writes a 32-bit float WAV at `destination`. False, with the reason, on a read or write error or a rate Flex does not work at. */
bool renderFlexFile (const juce::File& source, const juce::File& destination, const RenderSettings&, juce::String* error = nullptr,
                     std::int64_t* stretchedLength = nullptr);

/** Where Render Flex writes a zone's file: beside the instrument, `<instrument name> Flex/<zone id>.wav`. */
juce::File renderedFileFor (const juce::File& instrument, const juce::String& zoneId);

} // namespace agate::flex
