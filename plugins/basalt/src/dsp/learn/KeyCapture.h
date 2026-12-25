#pragma once

#include "dsp/Modes.h"
#include "dsp/dynamics/KeyPath.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace basalt::dsp
{

/** One millisecond of key, per detector channel. */
struct KeyFrame
{
    std::array<float, 2> peak {};           // the largest magnitude
    std::array<float, 2> meanSquare {};
};

/** The settings that make the key what it is: frames of two keys must not mix. */
struct KeySettings
{
    StereoMode stereo = StereoMode::linked;
    KeySource source = KeySource::internal;     // as heard: External is the input while the side chain is off
    dynamics::KeyEqSettings eq;

    /** Whether the detectors hear the same: a filter that is off has no frequency. */
    bool sameKey (const KeySettings&) const noexcept;
};

/** What a capture heard besides its frames. */
struct CaptureInfo
{
    int frames = 0;
    int detectorChannels = 2;
    KeySettings key;
};

/**
    Learn's capture (PLAN.md, Learn; NOTES.md here): on request, the next 8 s of what the detectors
    hear, the key after its EQ and the stereo matrix, as the peak and the mean square of every
    millisecond. The audio thread writes into a buffer that exists from the start; a finished
    capture stays as it is until the next request, so the message thread reads it without a lock.
    A capture whose key changes (the stereo mode, the bus, the source, the key EQ) starts over.
*/
class KeyCapture
{
public:
    static constexpr double seconds = 8.0;
    static constexpr int framesPerSecond = 1000;
    static constexpr int numFrames = (int) (seconds * framesPerSecond);

    enum class Phase
    {
        idle = 0,
        capturing,
        captured
    };

    KeyCapture() : frames ((size_t) numFrames) {}

    /** Not real-time safe. At a new rate a capture in flight starts over: its frames were cut at the old one. */
    void prepare (double sampleRate) noexcept;

    /** Any thread: capture from the next block on, again if one is running. Returns the request's id. */
    std::uint32_t request() noexcept { return requests.fetch_add (1, std::memory_order_acq_rel) + 1; }

    /** Any thread: stop at the frames there are (tests, and shorter material than 8 s). */
    void finishEarly() noexcept { stopRequested.store (true, std::memory_order_release); }

    /** Audio thread: the detectors' key for n samples. */
    void process (const double* const* key, int detectorChannels, const KeySettings&, int n) noexcept;

    /** The request the frames answer. Read it before phase(): once it is a request's, the phase is its capture's. */
    std::uint32_t captureId() const noexcept { return served.load (std::memory_order_acquire); }
    Phase phase() const noexcept { return static_cast<Phase> (state.load (std::memory_order_acquire)); }

    /** 0 … 1 of the capture done. */
    float progress() const noexcept { return (float) done.load (std::memory_order_relaxed) / (float) numFrames; }

    /** The finished capture; only while phase() is captured and nothing was requested since. */
    const std::vector<KeyFrame>& captured() const noexcept { return frames; }
    CaptureInfo info() const noexcept { return { written, channels, settings }; }

private:
    void begin (int detectorChannels, const KeySettings&) noexcept;
    void closeFrame() noexcept;

    std::vector<KeyFrame> frames;
    double samplesPerFrame = 48.0;

    int written = 0;
    std::int64_t position = 0, frameEnd = 48;
    int inFrame = 0;
    std::array<double, 2> peak {}, sum {};
    int channels = 2;
    KeySettings settings;

    std::atomic<std::uint32_t> requests { 0 }, served { 0 };
    std::atomic<int> state { static_cast<int> (Phase::idle) };
    std::atomic<int> done { 0 };
    std::atomic<bool> stopRequested { false };
};

} // namespace basalt::dsp
