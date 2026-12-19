#pragma once

#include "dsp/engine/EngineSnapshot.h"
#include "dsp/engine/Events.h"
#include "dsp/engine/Instrument.h"
#include "dsp/engine/Telemetry.h"
#include "dsp/engine/voice/Voice.h"
#include "dsp/flex/Flex.h"
#include "dsp/player/Player.h"
#include "dsp/stream/Stream.h"

#include <cstdint>
#include <memory>
#include <span>

// The engine's API (NOTES.md): the processor's one way into the sampler. Engine control implements
// it in src/dsp/engine/; it reaches the player, the voice DSP and the streams only through the
// interfaces in EngineParts, so its tests can run it on test doubles (INTERFACES.md).

namespace agate::engine
{

/** Where the engine's voices, kernels and streams come from. */
struct EngineParts
{
    std::unique_ptr<player::PlayerFactory> players;
    std::unique_ptr<voice::VoiceFactory> voices;
    std::unique_ptr<stream::StreamPort> stream;
    std::unique_ptr<flex::Factory> flex;            // null: Flex zones play as plain ones
};

/** The real areas wired together; defined at integration in src/dsp/EngineParts.cpp (INTERFACES.md). */
EngineParts makeEngineParts();

/** One decision the engine took about a pool voice, at its absolute sample (NOTES.md, Implementation: the observer). */
struct VoiceEvent
{
    enum class Kind : std::uint8_t
    {
        start,
        release,            // the gate closed
        kill,               // a raised-cosine fade to silence began
        legato,             // the voice moved to another note without a re-attack
        end                 // the slot is free again
    };

    enum class Reason : std::uint8_t
    {
        none,
        steal,              // the polyphony cap
        voiceLimit,
        notePolyphony,
        choke,
        monoRetrigger,
        legatoHandOver,
        noteChoke,          // CLAP NOTE_CHOKE
        allSoundOff,        // CC 120
        edit,               // its zone or sample changed, or its group went silent
        modeChange,
        underrun,
        forcedCut,          // a fading voice cut because the whole pool was busy
        sampleEnd,
        flexLimit           // the Flex cap (../flex/NOTES.md, Budget and cap)
    };

    Kind kind = Kind::start;
    Reason reason = Reason::none;
    int slot = 0;
    std::int64_t time = 0;
    Handle zone = noHandle;
    int group = 0;                          // index in the snapshot the event happened under
    int key = 0;
    int channel = 0;
    std::int32_t noteId = -1;
    float velocity = 0.0f;
    int fadeSamples = 0;                    // kill
};

/** Sees every VoiceEvent, on the audio thread, as it happens; for tests and AgateMeasure, never the plugin. */
class EngineObserver
{
public:
    virtual ~EngineObserver() = default;
    virtual void voiceEvent (const VoiceEvent&) noexcept = 0;
};

/**
    The sampler engine. Threads as marked: the message thread builds and publishes snapshots and
    collects the old ones; the audio thread processes. process() allocates nothing, takes no lock
    and makes no system call, except that while the host renders offline a voice may wait for its
    stream (../stream/NOTES.md, Underrun).
*/
class Engine
{
public:
    explicit Engine (EngineParts parts);
    ~Engine();

    /** Message thread (prepareToPlay): allocates the pool of maxPoolVoices voices and players, the kernels and scratch. */
    void prepare (double sampleRate, int maximumBlockSize);

    /** Message thread: the snapshot of an instrument, its samples resolved by the store. */
    std::unique_ptr<EngineSnapshot> buildSnapshot (const Instrument&, std::span<const ResolvedSample> samples) const;

    /** Message thread: the audio thread takes it at its next block start; an older pending one is deleted here. */
    void publish (std::unique_ptr<EngineSnapshot>);

    /** Message thread, on a 50 ms timer and after the audio stopped: deletes retired snapshots (their rings free). */
    void collectGarbage();

    /** Any thread. */
    const EngineTelemetry& telemetry() const noexcept;

    /** Audio thread (or before playback): silence, the clock to 0, counters and generators reseeded. */
    void reset() noexcept;

    /**
        Audio thread: renders numFrames into every bus given, applying events at their samples on the
        absolute 16-sample grid (NOTES.md, Event timing). Takes a pending snapshot first.
    */
    void process (EventList events, const BlockContext&, const OutputBuses&, int numFrames) noexcept;

    /** Audio thread, after process(): the notes whose last voice ended in that block, by time. */
    std::span<const NoteEnd> noteEnds() const noexcept;

    /** Samples since the last reset(). */
    std::int64_t time() const noexcept;

    /** Message thread, while process() is not running: null stops observing. Pool slot i is the i-th voice the factories made. */
    void setObserver (EngineObserver*) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace agate::engine
