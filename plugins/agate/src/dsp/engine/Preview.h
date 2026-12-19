#pragma once

#include "dsp/flex/Flex.h"
#include "dsp/player/Player.h"
#include "dsp/stream/VoiceSource.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

// The browser's preview voice (../../formats/NOTES.md, Browser back end; PLAN.md, Browser): one
// voice outside the engine's pool, with its own player, ring pool and (for a tempo-following
// preview) Flex slot, so it never takes or changes an instrument voice. The message thread posts
// starts and stops through an SPSC queue the audio thread drains at the block start; the voice adds
// into Main after the engine, at its own level. Everything a start points to stays alive on the
// message thread until oldestInUse() has passed its serial.

namespace agate::engine
{

/** One preview as the message thread prepared it. */
struct PreviewStart
{
    std::uint64_t serial = 0;                   // increasing, never 0
    const stream::SampleData* data = nullptr;   // ready
    stream::RingPool* rings = nullptr;          // the preview's ring pool, when the file streams
    player::PlayRegion region;                  // resolved against the file
    double ratio = 1.0;                         // file frames per host sample at the pitch asked for
    float gain = 1.0f;                          // the zone's own level (linear); the preview level applies on top
    flex::Pool* flexPool = nullptr;             // set: through Flex, at flexSpeed
    flex::Config flexConfig;
    double flexSpeed = 1.0;
    double loopSeconds = 0.0;                   // > 0: a looping zone releases after this long
};

class PreviewVoice
{
public:
    /** The fade a new click, a stop or a host stop ends a preview with (../engine/NOTES.md, the 2 ms underrun fade). */
    static constexpr double stopFadeSeconds = 0.002;
    /** A looping zone's preview ends with this fade after loopSeconds. */
    static constexpr double loopEndFadeSeconds = 0.1;

    PreviewVoice();
    ~PreviewVoice();

    /**
        Message thread (prepareToPlay), while the audio thread is not running: the voice's player from
        `players`, its scratch for maxBlock samples. A preview sounding or queued stops; its serial is
        released.
    */
    void prepare (player::PlayerFactory& players, stream::StreamPort* port, double hostRate, int maxBlock);

    /** Message thread: plays at the next block start, after the one sounding fades. False when the queue is full. */
    bool post (const PreviewStart&) noexcept;

    /** Message thread: ends the preview with the 2 ms fade. */
    bool postStop() noexcept;

    /** Message thread: every start with a smaller serial is no longer read by the audio thread. */
    std::uint64_t oldestInUse() const noexcept { return inUse.load (std::memory_order_acquire); }

    /** Any thread: the serial sounding now, 0 when silent. */
    std::uint64_t sounding() const noexcept { return soundingSerial.load (std::memory_order_relaxed); }

    /** Any thread: the preview level, linear (default −12 dB); ramps over the next block. */
    void setLevel (float linear) noexcept { level.store (linear, std::memory_order_relaxed); }
    float getLevel() const noexcept { return level.load (std::memory_order_relaxed); }

    /**
        Audio thread: adds the preview into Main's two channels (right may equal left for mono).
        `hostStopped`: the host's transport stopped at this block; `offline`: the host renders
        offline, where previews do not play.
    */
    void process (float* left, float* right, int numSamples, bool hostStopped, bool offline) noexcept;

private:
    struct Command
    {
        bool stop = false;
        PreviewStart start;
    };

    void begin (const PreviewStart&) noexcept;
    void beginFade (int samples) noexcept;
    void end() noexcept;
    void publish() noexcept;

    static constexpr int queueSize = 16;
    std::array<Command, queueSize> commands {};
    std::atomic<int> readIndex { 0 }, writeIndex { 0 };

    std::unique_ptr<stream::VoiceSource> source;
    std::array<std::vector<float>, 2> scratch;
    double hostRate = 48000.0;
    int stopFade = 96, loopFade = 4800;

    // Audio thread.
    PreviewStart current, next;
    bool active = false, hasNext = false;
    std::uint64_t taken = 0;
    int untilTick = 0;
    int fadeLength = 0, fadeDone = 0;
    bool fading = false;
    float fadeStart = 1.0f;
    std::int64_t elapsed = 0, loopLimit = 0;
    float appliedLevel = 0.0f;

    std::atomic<std::uint64_t> inUse { 1 };
    std::atomic<std::uint64_t> soundingSerial { 0 };
    std::atomic<float> level { 0.25118864f };
};

} // namespace agate::engine
