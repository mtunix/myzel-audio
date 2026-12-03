#pragma once

#include "dsp/engine/EngineSnapshot.h"
#include "dsp/engine/voice/Voice.h"
#include "dsp/stream/Stream.h"

#include <cstdint>
#include <memory>
#include <span>

namespace agate::engine
{

/**
    Flattens an instrument into the audio thread's form (NOTES.md, Snapshots): zones resolved against
    their files, offsets summed, the per-key candidate table, the handle maps, the chains, the
    velocity table, the compiled matrix and, when a sample streams, a ring pool. Message thread.
*/
std::unique_ptr<EngineSnapshot> buildEngineSnapshot (const Instrument&, std::span<const ResolvedSample>,
                                                     const voice::VoiceFactory&, stream::StreamPort*);

/** The memory of a ring pool (../stream/NOTES.md, Rings, Memory): stereo, both planes, F + G floats each. */
std::int64_t ringPoolBytes (int numRings, double highestFileRate) noexcept;

} // namespace agate::engine
