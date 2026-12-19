#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// Quick's recorder on the audio thread (NOTES.md, Record): the Record input captured into a buffer
// allocated when the recorder is armed, starting at once or when the input crosses a threshold (with
// 10 ms of what came before), stopping on request, when full, or when the rate changes. The audio
// thread never allocates, locks or waits; the message thread takes the finished take.

namespace agate::build
{

class RecordBuffer
{
public:
    enum class State { idle, waiting, recording, finished };

    enum class End
    {
        none,
        stopped,            // stop()
        full,               // the length limit
        rateChanged,        // prepare() at another rate: the take keeps what was recorded at the old one
        cancelled
    };

    struct Take
    {
        std::vector<float> left, right;     // the recorded frames, sized to the take
        double rate = 0.0;
        End end = End::none;
    };

    static constexpr float minSeconds = 1.0f, maxSeconds = 300.0f;
    static constexpr double preRollSeconds = 0.010;

    RecordBuffer() = default;
    ~RecordBuffer();

    /** Not the audio thread, with no process() running (prepareToPlay): a take in progress ends (rateChanged) if the rate differs. */
    void prepare (double sampleRate);

    /**
        Message thread: allocates seconds × rate frames per channel (seconds clamped to 1…300) and
        arms; false while a take is waiting, recording or not yet taken, or before prepare().
    */
    bool arm (float seconds, bool onThreshold, float thresholdDb);

    /** Message thread: ends a take (stopped); a waiting one is cancelled. */
    void stop();

    /** Message thread: drops whatever is armed or recorded. */
    void cancel();

    /** Message thread: the finished take, once; the recorder is idle again. nullopt before it finishes or when nothing was recorded. */
    std::optional<Take> takeFinished();

    /** Audio thread. `channels` may be null (no Record input): silence is recorded. */
    void process (const float* const* channels, int numChannels, int numFrames) noexcept;

    State state() const noexcept;
    End end() const noexcept { return finishedEnd.load (std::memory_order_acquire); }
    std::int64_t framesRecorded() const noexcept { return written.load (std::memory_order_acquire); }
    std::int64_t capacity() const noexcept { return capacityFrames; }
    double rate() const noexcept { return armedRate; }

    /** The input's peak (linear) since the last call: the meter beside Record. Any thread. */
    float takePeak() noexcept { return peak.exchange (0.0f, std::memory_order_relaxed); }

private:
    // The audio thread holds busy while it writes; the message thread only takes the buffers when it can move the state on itself.
    static constexpr int busyBit = 8;

    bool tryMove (State from, State to) noexcept;
    void finishFromAudio (End) noexcept;
    void release();

    std::atomic<int> word { (int) State::idle };
    std::atomic<bool> stopRequested { false };
    std::atomic<End> finishedEnd { End::none };
    std::atomic<std::int64_t> written { 0 };
    std::atomic<float> peak { 0.0f };

    double preparedRate = 0.0, armedRate = 0.0;
    std::int64_t capacityFrames = 0;
    bool waitForThreshold = false;
    float threshold = 0.0f;                 // linear

    std::vector<float> left, right;
    std::vector<float> preLeft, preRight;   // ring of the last preRollSeconds while waiting
    std::int64_t preWritten = 0;
};

} // namespace agate::build
