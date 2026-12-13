#pragma once

#include "dsp/engine/Instrument.h"
#include "dsp/stream/SampleData.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// The stream area's entry points (NOTES.md): the message-thread store that loads SampleData
// versions, the plan of what stays resident, and StreamPort, the engine's handle on rings and the
// loader. Declarations only; the stream area defines them (INTERFACES.md).

namespace agate::stream
{

/** The rings of one engine snapshot (polyphony + 32 + spareRings of them, or none when nothing streams). The stream area's type. */
class RingPool;

/**
    Rings beyond one per voice: a stopped ring whose loader job is still in flight cannot be taken
    back at once, and at most this many jobs are in flight, so a starting voice always finds a ring
    (NOTES.md, Rings, Reclaim).
*/
inline constexpr int spareRings = 4;

/**
    One engine instance's link to the process-wide loader pool. Threads as marked; the audio-thread
    calls never block, allocate or make a system call (NOTES.md, The audio thread never waits).
*/
class StreamPort
{
public:
    virtual ~StreamPort() = default;

    /**
        Message thread (or an offline render settling its instrument, ../../plugin/NOTES.md; one
        caller at a time): rings for a snapshot, sized for the highest file rate among its streaming
        samples. The pool the port made last is handed out again while a snapshot holds it and its
        size and ring length still fit, so an edit allocates no rings (NOTES.md, Rings).
    */
    virtual std::shared_ptr<RingPool> makeRingPool (int numRings, double highestFileRate) = 0;

    /** Any thread but the audio thread: the bytes a pool holds (both planes, the guard included), for the memory read-out. */
    virtual std::int64_t memoryBytes (const RingPool&) const = 0;

    /** Any thread but the audio thread: true once every ring of the pool is free (the tests' and measurements' question). */
    virtual bool allRingsFree (const RingPool&) const = 0;

    /**
        Off the audio thread, as makeRingPool: returns once the loader's dispatch round in progress, if any, has ended. A
        later round sees every ring stopped before the call as stopping or free and reads none of
        the SampleData it named, so the engine may then free a retired snapshot whose voices have
        all stopped their rings, while its pool plays on in the next snapshot (NOTES.md, Rings,
        Lifetime). A port without loader threads has nothing to wait for.
    */
    virtual void syncWithLoader() {}

    /**
        Audio thread, at a note-on whose sample streams: takes a free ring of the pool, or one it
        stopped that the loader has not freed yet, writes the stream (it starts padFrames inside the
        end of the resident head, NOTES.md, Rings) and posts the start. playFrom is the voice's first
        frame; direction +1 or −1. Nullptr when no ring can be taken (a pool smaller than its voices
        plus spareRings): the voice plays its resident frames and fades at their end as an underrun.
    */
    virtual StreamRing* startStream (RingPool&, const SampleData&, std::int64_t playFrom, int direction) noexcept = 0;

    /** Audio thread: the same ring from another frame (a play-to-end release restarts at le + H − P). */
    virtual void restartStream (StreamRing&, std::int64_t playFrom, int direction) noexcept = 0;

    /** Audio thread, at the voice's end: the ring goes to stopping; the loader frees it. */
    virtual void stopStream (StreamRing&) noexcept = 0;

    /**
        Audio thread, only while the host renders offline: waits (timed waits of 1 ms, no limit) until
        `count` frames from `frame` in `direction`, and the kernel's padFrames beyond them, are
        available, or the stream has delivered all it will. False when the stream failed or the
        voice has no ring.
    */
    virtual bool waitForData (const SampleView&, std::int64_t frame, int direction, std::int64_t count) noexcept = 0;
};

/** Registers a port with the process-wide loader pool (starting it with the first port); message thread. */
std::unique_ptr<StreamPort> makeStreamPort();

//==============================================================================
struct FrameRange
{
    std::int64_t first = 0, end = 0;
};

/** What of one sample stays resident (NOTES.md, Resident regions), before padding and clamping to the file. */
struct SamplePlan
{
    juce::String sampleId;
    std::vector<FrameRange> resident;
    bool wholeFile = false;
    std::int64_t wholeFileUpTo = 0;         // a file of at most this many frames loads whole: H + C
};

/** The user's settings (UserSettings, never the session or the document). */
struct StreamSettings
{
    std::int64_t preloadFrames = 32768;     // H
    bool loadIntoRam = true;
    std::int64_t ramLimitBytes = std::int64_t (1) << 30;   // per instrument, both planes
};

/** The resident plan of every sample of an instrument, from its zones and matrix; message thread. */
std::vector<SamplePlan> planResidency (const engine::Instrument&, const StreamSettings&);

/** A file the store can open: a resolved path and what the document says it is. */
struct SampleSource
{
    juce::File file;
    engine::SampleContainer container;
    engine::Fingerprint fingerprint;
};

/**
    The process-wide sample store, shared by every instance (NOTES.md, The sample store). Any
    thread but the audio thread.
*/
class SampleStore
{
public:
    virtual ~SampleStore() = default;

    /**
        The version of this file that holds the plan: the newest live one that already does, else a
        new one that loads in the background (ready false until then; a zone on it plays nothing).
        onReady is called on the thread that delivers the store's completions (the message thread, or
        an offline render settling its instrument) once that version is ready or has failed; not when
        the version returned is ready already. A failed version is never returned again: the next
        request loads the file anew.
    */
    virtual std::shared_ptr<const SampleData> request (const SampleSource&, const SamplePlan&, std::function<void()> onReady) = 0;
};

} // namespace agate::stream
