#pragma once

#include "dsp/engine/Instrument.h"
#include "dsp/player/PlayRegion.h"
#include "dsp/stream/SampleData.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <span>

// Flex as the engine and the voice's source drive it (NOTES.md, The Flex voice): a pool of stretcher
// slots made on the message thread with a snapshot, and per slot the stretcher, its source reader
// and the output FIFO the voice's player reads like a streamed file. Interfaces only; the flex area
// implements them (../engine/INTERFACES.md).

namespace agate::flex
{

/** What a stretcher is built for: its grain size and the file's channels and rate. */
struct Config
{
    engine::FlexType type = engine::FlexType::rhythmic;
    int channels = 2;
    double fileRate = 48000.0;

    bool operator== (const Config&) const = default;
};

/**
    The file rates the stretcher works at, in whole Hz as it takes them: [lowestFileRate, fileRateLimit)
    (NOTES.md, File rates). FlexVoice::make holds every maker of a voice to it; whoever plans Flex for a
    zone asks first, and plays the zone without it.
*/
inline constexpr double lowestFileRate = 1024.0, fileRateLimit = 1048576.0;

/** False for NaN too. */
inline bool acceptsFileRate (double fileRate) noexcept
{
    return fileRate >= lowestFileRate - 0.5 && fileRate < fileRateLimit - 0.5;
}

/** Why a file at a rate outside the range plays without Flex, for the user. */
inline juce::String fileRateRefusal (double fileRate)
{
    return "Flex works from " + juce::String ((int) lowestFileRate) + " Hz to " + juce::String ((int) fileRateLimit / 1000)
         + " kHz; this file's sample rate is " + juce::String ((juce::int64) std::llround (fileRate)) + " Hz";
}

/** A Flex voice's start: the zone as the plain player would play it, and the first grain's controls. */
struct Start
{
    stream::SampleView source;              // the zone's file: its resident regions and the voice's ring
    player::PlayRegion region;              // resolved against the file, its loop latched at the note-on
    std::int64_t offset = 0;                // whole frames into the zone (Sample start)
    double speed = 1.0;                     // input frames per output frame (σ)
    double pitch = 1.0;                     // the stretcher's own pitch: the part of the pitch above the player's cap
    double ratio = 1.0;                     // the player's ratio, FIFO frames per host sample
    int fadeSamples = 0;                    // the longest fade the FIFO must cover beyond a tick
};

/** How a refill went. */
enum class Supply
{
    enough,
    needData,       // the next grain's frames are not readable yet: wanted() says which
    starved         // a grain could not be computed in time; the voice fades
};

/** The frames a grain waits for, for an offline wait on the source's stream. */
struct Want
{
    std::int64_t frame = 0;
    int direction = 1;
    std::int64_t count = 0;
};

/**
    One stretcher slot. Audio thread for every call; nothing allocates, locks or waits. The voice's
    source starts it at the note-on, refills it at every tick after the player's beginTick, and
    stops it at the voice's end; the player reads output() as a stream that never ends.
*/
class Voice
{
public:
    virtual ~Voice() = default;

    /** The FIFO: a view on a ring of both planes at the file's rate, frame 0 the zone's start. */
    virtual stream::SampleView output() const noexcept = 0;

    /** Pre-roll at the note-on: grains until the FIFO covers the first tick from frame 0. */
    virtual Supply start (const Start&) noexcept = 0;

    /**
        Grains until the FIFO holds what the player needs past `readFrame` for a tick and a fade of
        `fadeSamples` at `ratio`, beyond its stagger lead. The speed and pitch apply from the next grain.
        Without `planeO` the tick reads plane E alone (the player's copy path): plane O waits until a
        tick wants it, and is then made from the player's trailing edge on (NOTES.md, As built in M5).
    */
    virtual Supply refill (std::int64_t readFrame, double ratio, double speed, double pitch, int fadeSamples, bool planeO = true) noexcept = 0;

    virtual Want wanted() const noexcept = 0;

    /** A loop edit or modulation: taken from the first pass no grain has read. */
    virtual void setLoop (const player::LoopSpec&) noexcept = 0;

    /** The note's release: with play to end, the timeline leaves the loop at the first pass no grain has read. */
    virtual void release() noexcept = 0;

    /** True once the player at `readFrame` has passed the zone's end and the grains' tails. */
    virtual bool finished (std::int64_t readFrame) const noexcept = 0;

    /** The file position the output at `readPosition` came from (telemetry's playhead). */
    virtual player::Pos filePosition (player::Pos readPosition) const noexcept = 0;

    virtual void stop() noexcept = 0;

    /** This slot's index in its pool: the grain schedule's stagger. */
    virtual int index() const noexcept = 0;
};

/** Every slot of one snapshot's Flex zones. */
class Pool
{
public:
    virtual ~Pool() = default;

    /** Audio thread: a free slot built for `config`, or null. */
    virtual Voice* acquire (const Config&) noexcept = 0;

    /** Audio thread: the slot is free again (after its voice stopped it). */
    virtual void release (Voice*) noexcept = 0;

    /** Slots per config. */
    virtual int slotsPerConfig() const noexcept = 0;

    virtual std::int64_t memoryBytes() const noexcept = 0;
};

class Factory
{
public:
    virtual ~Factory() = default;

    /**
        Message thread: `slots` stretchers of each config, null for none. `previous` (the last
        snapshot's pool) is handed back when it was built for the same configs and slots, so an edit
        allocates nothing (as the ring pool, ../stream/NOTES.md, Rings).
    */
    virtual std::shared_ptr<Pool> makePool (std::span<const Config>, int slots, std::shared_ptr<Pool> previous) = 0;
};

std::unique_ptr<Factory> makeFactory();

/** Slots beyond the Flex cap: voices fading out after a steal keep theirs until the fade ends. */
inline constexpr int overflowSlots = 4;

} // namespace agate::flex
