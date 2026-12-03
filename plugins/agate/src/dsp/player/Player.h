#pragma once

#include "dsp/player/PlayRegion.h"
#include "dsp/stream/SampleData.h"

#include <cstdint>
#include <memory>

// The player as the engine drives it (NOTES.md, The player): one SamplePlayer per voice, made by the
// PlayerFactory that holds the kernels of the host rate. Interfaces only; the player area implements
// them (INTERFACES.md).

namespace agate::player
{

/** The control grid: the engine hands every voice its ratio once per tick (../engine/NOTES.md, Event timing). */
inline constexpr int tickSamples = 16;

/** How a voice starts. */
struct StartParams
{
    stream::SampleView view;                // the SampleData and, when it streams, the voice's ring
    PlayRegion region;
    Tier tier = Tier::standard;
    double ratio = 1.0;                     // 2^(pitch/12) · fileRate/hostRate, held until the first beginTick()
    std::int64_t offset = 0;                // whole frames into the zone from start (reversed: back from end − 1)
};

/**
    One voice's sample player. Audio thread for every call; nothing allocates, locks or waits.

    The engine calls beginTick() at the start of every tick of the absolute 16-sample grid, before
    rendering any sample of it, and renders in segments that never cross a tick start: the player
    ramps its increment from the last ratio to this one over the tick and lands on it exactly at the
    tick's end (NOTES.md, Ratio and control). A voice started off the grid holds its start ratio
    until its first tick. A streaming player keeps its ring's trailing edge behind its kernel
    (SampleView::keep) and publishes the ring's consumption rate at each beginTick().
*/
class SamplePlayer
{
public:
    virtual ~SamplePlayer() = default;

    virtual void start (const StartParams&) noexcept = 0;
    virtual void beginTick (double ratio) noexcept = 0;

    /** A loop edit or loop modulation: latched at the next pass of the seam, clamped to the frames the view holds resident. */
    virtual void setLoop (const LoopSpec&) noexcept = 0;

    /** The note's release: with playToEnd, the voice leaves the loop at its next pass (NOTES.md, Release to end). */
    virtual void release() noexcept = 0;

    /**
        Renders numSamples into out[0 … channels() − 1], replacing what is there. After the zone's
        end it writes exact zeros. Frames the view no longer holds read as zeros and set starved().
    */
    virtual void render (float* const* out, int numSamples) noexcept = 0;

    virtual bool finished() const noexcept = 0;
    virtual int channels() const noexcept = 0;
    virtual Pos position() const noexcept = 0;

    /**
        File frames the position can still advance, in its direction, before the kernel would read
        outside what the view holds now (loops inside resident memory count as unlimited). The
        engine's underrun check and offline wait use it (../stream/NOTES.md, Underrun).
    */
    virtual std::int64_t framesAhead() const noexcept = 0;

    /** True once a read found no data (a hard underrun). */
    virtual bool starved() const noexcept = 0;
};

/** The kernels of one host rate, shared by every player it makes. */
class PlayerFactory
{
public:
    virtual ~PlayerFactory() = default;

    /** Message thread (prepareToPlay): builds the tables for this host rate. Not real-time. */
    virtual void prepare (double hostRate) = 0;

    /** Message thread: a player that reads the factory's tables; valid while the factory lives. */
    virtual std::unique_ptr<SamplePlayer> create() = 0;

    /** rx: up to this ratio every tier but Draft reads the 2× source (NOTES.md, Tiers). */
    virtual double switchRatio() const noexcept = 0;
};

std::unique_ptr<PlayerFactory> makePlayerFactory();

} // namespace agate::player
