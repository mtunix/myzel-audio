#pragma once

#include "dsp/engine/EngineSnapshot.h"
#include "dsp/engine/voice/Voice.h"
#include "dsp/flex/Flex.h"
#include "dsp/stream/Stream.h"

#include <cstdint>
#include <memory>
#include <span>

namespace agate::engine
{

/**
    A Flex zone's own tempo for Follow tempo (../flex/NOTES.md, Speed, Follow tempo): the recorded one,
    or with the loopLength source `beats` over `frames` (the loop's length, else the zone's) at `fileRate`.
*/
double flexZoneTempo (const FlexSettings&, std::int64_t frames, double fileRate) noexcept;

/**
    Flattens an instrument into the audio thread's form (NOTES.md, Snapshots): zones resolved against
    their files, offsets summed, the per-key candidate table, the handle maps, the chains, the
    velocity table, the compiled matrix, when a sample streams a ring pool, and when a zone plays
    Flex the stretcher slots (`previousFlex` handed back when it serves the same). Message thread.
*/
std::unique_ptr<EngineSnapshot> buildEngineSnapshot (const Instrument&, std::span<const ResolvedSample>,
                                                     const voice::VoiceFactory&, stream::StreamPort*,
                                                     flex::Factory* = nullptr, std::shared_ptr<flex::Pool> previousFlex = {});

} // namespace agate::engine
