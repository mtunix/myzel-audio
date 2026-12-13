#pragma once

#include "dsp/player/Player.h"
#include "dsp/stream/Stream.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>

// One voice's sample source: its player and, when the sample streams, its ring (NOTES.md, Rings,
// Underrun). Header-only, so every area target that drives a voice compiles it (INTERFACES.md).

namespace agate::stream
{

/**
    Frames a voice must have ahead of its kernel at a tick (NOTES.md, Underrun): the next tick and a
    whole fade at `ratio` file frames per output sample, with a 25 % margin for the pitch rising
    within them, but never more than the `remaining` frames to the zone's end.
*/
inline std::int64_t framesNeeded (double ratio, int fadeSamples, std::int64_t remaining = std::numeric_limits<std::int64_t>::max()) noexcept
{
    const auto need = (std::int64_t) std::ceil (1.25 * ratio * (double) (player::tickSamples + fadeSamples));
    return std::min (need, std::max<std::int64_t> (0, remaining));
}

/**
    One voice's sample source. The engine opens it at a note-on, starts the player, ticks and
    renders it, releases it with the note and stops it at the voice's end; once per tick it asks
    whether there is enough ahead. Audio thread for every call but the constructor; nothing
    allocates, locks or waits (but `ahead` while the host renders offline).
*/
class VoiceSource
{
public:
    VoiceSource() = default;

    /** Message thread: the source of one pool voice; `port` may be null (nothing ever streams). */
    VoiceSource (std::unique_ptr<player::SamplePlayer> p, StreamPort* port)
        : player (std::move (p)), streamPort (port)
    {
    }

    /**
        Note-on: takes a ring from `rings` when the sample streams. Without a pool or a free ring the
        voice plays its resident frames and fades at their end as an underrun. True when it streams.
    */
    bool open (const SampleData& d, RingPool* rings, std::int64_t playFrom, int direction) noexcept
    {
        stop();
        data = &d;
        ring = (! d.wholeFile && rings != nullptr && streamPort != nullptr) ? streamPort->startStream (*rings, d, playFrom, direction) : nullptr;
        view = SampleView (data, ring);
        faded = starvedSeen = false;
        return ring != nullptr;
    }

    /** Starts the player on this source's view; again at the start sample for a CLAP expression there. */
    void start (player::StartParams params) noexcept
    {
        params.view = view;
        region = params.region;
        loop = params.region.loop;
        player->start (params);
    }

    void beginTick (double ratio) noexcept { player->beginTick (ratio); }

    void setLoop (const player::LoopSpec& l) noexcept
    {
        loop = l;
        player->setLoop (l);
    }

    /** The note's release: the player's, and for play to end on a looped streaming zone the ring restarts for the run-out. */
    void release() noexcept
    {
        player->release();
        if (ring != nullptr && region.playToEnd && region.loop.mode != player::LoopMode::off)
            restartForRunOut();
    }

    void render (float* const* out, int numSamples) noexcept { player->render (out, numSamples); }

    enum class Ahead
    {
        enough,
        waited,     // the host renders offline: the source waited until the frames were there
        fade        // the voice must fade now, on frames it still has; said once
    };

    /**
        After beginTick: whether the frames ahead cover framesNeeded (ratio, fadeSamples), `ratio` the
        larger of the last tick's and this one's. A whole file or a voice that already faded always
        has enough.
    */
    Ahead ahead (double ratio, int fadeSamples, bool offline) noexcept
    {
        if (faded || data == nullptr || data->wholeFile)
            return Ahead::enough;

        const auto position = player::intOf (player->position());
        const auto direction = region.reverse ? -1 : 1;
        const auto remaining = loop.mode == player::LoopMode::off ? (direction > 0 ? region.end - position : position - region.start + 1)
                                                                  : std::numeric_limits<std::int64_t>::max();
        const auto need = framesNeeded (ratio, fadeSamples, remaining);

        if (player->framesAhead() >= need)
            return Ahead::enough;

        if (offline && streamPort != nullptr && streamPort->waitForData (view, position, direction, need))
            return Ahead::waited;

        faded = true;
        return Ahead::fade;
    }

    /** True the first time a read found no data (a hard underrun). */
    bool newlyStarved() noexcept
    {
        if (starvedSeen || ! player->starved())
            return false;
        starvedSeen = true;
        return true;
    }

    /** The voice's end: its ring goes to stopping, and the loader frees it. */
    void stop() noexcept
    {
        if (ring != nullptr && streamPort != nullptr)
            streamPort->stopStream (*ring);
        ring = nullptr;
        view = {};
        data = nullptr;
    }

    bool finished() const noexcept { return player->finished(); }
    player::Pos position() const noexcept { return player->position(); }
    bool streaming() const noexcept { return ring != nullptr; }

private:
    /** Play to end: the run-out after the loop streams from the end of the loop's resident region (NOTES.md, Rings). */
    void restartForRunOut() noexcept
    {
        const auto reverse = region.reverse;
        const auto edge = reverse ? region.loop.start : region.loop.end - 1;

        for (int i = 0; i < data->numRegions; ++i)
        {
            const auto& r = data->regions[(size_t) i];
            if (edge < r.first || edge >= r.first + r.count)
                continue;

            if (reverse ? r.first > region.start : r.first + r.count < region.end)
                streamPort->restartStream (*ring, reverse ? r.first + padFrames : r.first + r.count - padFrames, reverse ? -1 : 1);
            return;
        }
    }

    std::unique_ptr<player::SamplePlayer> player;
    StreamPort* streamPort = nullptr;
    const SampleData* data = nullptr;
    StreamRing* ring = nullptr;
    SampleView view;
    player::PlayRegion region;
    player::LoopSpec loop;
    bool faded = false, starvedSeen = false;
};

} // namespace agate::stream
