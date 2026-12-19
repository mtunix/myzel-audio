#pragma once

#include "dsp/flex/Flex.h"
#include "dsp/player/Player.h"
#include "dsp/stream/Stream.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>

// One voice's sample source: its player and, when the sample streams, its ring (NOTES.md, Rings,
// Underrun); for a Flex voice also its stretcher slot, whose output the player reads instead of the
// file (NOTES.md, Flex voices; ../flex/NOTES.md). Header-only, so every area target that drives a
// voice compiles it (INTERFACES.md).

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

    /**
        Note-on of a Flex voice: as open(), and from start() on the player reads `slot`'s output; the
        slot goes back to `pool` at stop().
    */
    bool openFlex (const SampleData& d, RingPool* rings, std::int64_t playFrom, int direction, flex::Pool& pool, flex::Voice& slot) noexcept
    {
        const auto streams = open (d, rings, playFrom, direction);
        flexPool = &pool;
        flex = &slot;
        flexSupply = flex::Supply::enough;
        lastPlayerRatio = 0.0;
        return streams;
    }

    /**
        A Flex voice's controls for its next start and ticks: Speed (a factor on the file's own speed),
        the host's rate and offline state, and the longest fade the stretcher's output must cover.
    */
    void setFlexControl (double speed, double hostRate, bool offline, int fadeSamples) noexcept
    {
        flexSpeed = speed;
        flexHostRate = hostRate;
        flexOffline = offline;
        flexFade = fadeSamples;
    }

    bool isFlex() const noexcept { return flex != nullptr; }

    /** Starts the player on this source's view; again at the start sample for a CLAP expression there. */
    void start (player::StartParams params) noexcept
    {
        params.view = view;
        region = params.region;
        loop = params.region.loop;

        if (flex != nullptr)
            startFlex (params);
        else
            player->start (params);
    }

    void beginTick (double ratio) noexcept
    {
        if (flex == nullptr)
        {
            player->beginTick (ratio);
            return;
        }

        double playerRatio = ratio, pitch = 1.0;
        splitRatio (ratio, playerRatio, pitch);
        player->beginTick (playerRatio);

        // The player has moved the FIFO's trailing edge; the grains for this tick and a fade follow it.
        // At ratio 1 on both ends of the tick and a whole position the player copies plane E alone.
        const auto covered = std::max (lastPlayerRatio, playerRatio);
        const auto planeO = ! (player::toPos (lastPlayerRatio) == player::posOne && player::toPos (playerRatio) == player::posOne
                               && (player->position() & (player::posOne - 1)) == 0);
        lastPlayerRatio = playerRatio;
        const auto readFrame = player::intOf (player->position());
        const auto supply = settle (flex->refill (readFrame, covered, stretchSpeed (playerRatio), pitch, flexFade, planeO),
                                    [&] { return flex->refill (readFrame, covered, stretchSpeed (playerRatio), pitch, flexFade, planeO); });
        if (supply != flex::Supply::enough)
            flexSupply = supply;

        if (ring != nullptr)
            ring->rate.store ((float) (std::abs (flexSpeed) * data->fileRate), std::memory_order_relaxed);
    }

    void setLoop (const player::LoopSpec& l) noexcept
    {
        loop = l;
        if (flex != nullptr)
            flex->setLoop (l);
        else
            player->setLoop (l);
    }

    /** The note's release: the player's, and for play to end on a looped streaming zone the ring restarts for the run-out. */
    void release() noexcept
    {
        // Flex unrolls the loop before the stretcher, so the stretcher takes the release; the ring's run-out is the same.
        if (flex != nullptr)
            flex->release();
        else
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
        if (flex != nullptr && ! faded && flexSupply != flex::Supply::enough)
        {
            faded = true;
            return Ahead::fade;
        }

        if (faded || data == nullptr || data->wholeFile || flex != nullptr)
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

    /** The voice's end: its ring goes to stopping, and the loader frees it; a Flex slot goes back to its pool. */
    void stop() noexcept
    {
        if (flex != nullptr)
        {
            flex->stop();
            flexPool->release (flex);
            flex = nullptr;
            flexPool = nullptr;
        }

        if (ring != nullptr && streamPort != nullptr)
            streamPort->stopStream (*ring);
        ring = nullptr;
        view = {};
        data = nullptr;
    }

    bool finished() const noexcept
    {
        return player->finished() || (flex != nullptr && flex->finished (player::intOf (player->position())));
    }

    /** The file position playing now; for a Flex voice, where its stretcher's output came from. */
    player::Pos position() const noexcept { return flex != nullptr ? flex->filePosition (player->position()) : player->position(); }
    bool streaming() const noexcept { return ring != nullptr; }

    /** The player's cap for a Flex voice: beyond it the stretcher takes the rest of the pitch (../flex/NOTES.md, Structure). */
    static constexpr double flexRatioCap = 4.0;

private:
    static void splitRatio (double ratio, double& playerRatio, double& pitch) noexcept
    {
        pitch = 1.0;
        playerRatio = ratio;
        if (ratio > flexRatioCap)
        {
            pitch = std::min (ratio / flexRatioCap, 4.0);
            playerRatio = ratio / pitch;
        }
    }

    /** The stretcher's input frames per output frame: Speed at the file's rate, whatever the pitch. */
    double stretchSpeed (double playerRatio) const noexcept
    {
        return flexSpeed * data->fileRate / (playerRatio * flexHostRate);
    }

    /** Offline, a refill that waits on the source's stream waits for it (NOTES.md, Underrun), as a plain voice's read does. */
    template <typename Retry>
    flex::Supply settle (flex::Supply supply, Retry&& retry) noexcept
    {
        for (int i = 0; i < 8 && supply == flex::Supply::needData && flexOffline && streamPort != nullptr; ++i)
        {
            const auto w = flex->wanted();
            if (! streamPort->waitForData (view, w.frame, w.direction, w.count))
                break;
            supply = retry();
        }
        return supply;
    }

    void startFlex (const player::StartParams& params) noexcept
    {
        double playerRatio = params.ratio, pitch = 1.0;
        splitRatio (params.ratio, playerRatio, pitch);
        lastPlayerRatio = playerRatio;
        flexSupply = flex::Supply::enough;

        flex::Start s;
        s.source = view;
        s.region = params.region;
        s.offset = params.offset;
        s.speed = stretchSpeed (playerRatio);
        s.pitch = pitch;
        s.ratio = playerRatio;
        s.fadeSamples = flexFade;
        const auto supply = settle (flex->start (s), [&] { return flex->refill (0, playerRatio, s.speed, pitch, flexFade); });
        if (supply != flex::Supply::enough)
            flexSupply = supply;

        // The player reads the FIFO as a stream from the zone's start that never ends; the stretcher has the zone's loop and fades.
        player::StartParams p = params;
        p.view = flex->output();
        p.region = {};
        p.region.end = p.view.sample()->frames;
        p.offset = 0;
        p.ratio = playerRatio;
        player->start (p);

        if (ring != nullptr)
            ring->rate.store ((float) (std::abs (flexSpeed) * data->fileRate), std::memory_order_relaxed);
    }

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

    flex::Pool* flexPool = nullptr;
    flex::Voice* flex = nullptr;
    flex::Supply flexSupply = flex::Supply::enough;
    double flexSpeed = 1.0, flexHostRate = 48000.0, lastPlayerRatio = 0.0;
    bool flexOffline = false;
    int flexFade = 0;
};

} // namespace agate::stream
