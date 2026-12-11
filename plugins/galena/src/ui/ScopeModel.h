#pragma once

#include "dsp/Modes.h"
#include "dsp/feed/ScopeFeed.h"

#include <array>
#include <cstdint>
#include <vector>

namespace galena::ui
{

/**
    The editor's one reader of the scope feed (src/dsp/feed/NOTES.md), shared by the scope and the meters, updated
    first in each frame. It mirrors the newest columns as records numbered as the feed numbers them, the channels
    combined (the louder: the larger positive and the lower negative extreme), and keeps the meters' ballistics.
    Allocated once, when the editor opens; nothing per frame.
*/
class ScopeModel
{
public:
    /** One feed column, both channels as one: signed linear extremes, the kept signal's RMS, the delayed Ceiling. */
    struct Record
    {
        float inTop = 0.0f, inBottom = 0.0f;        // the latency-aligned input's largest and lowest sample
        float keptTop = 0.0f, keptBottom = 0.0f;    // after the safety clip, before Auto Gain and Output
        float keptRms = 0.0f;                       // the louder channel's
        float ceiling = 1.0f;                       // c the safety clip used
        bool cutTop = false, cutBottom = false;     // the input passed the knee of the mode it was read under
        bool bypassed = false;                      // read while Bypass was on
    };

    explicit ScopeModel (const dsp::ScopeFeed&);

    /** Reads what the feed wrote since the last frame and runs the meters. The mode and Bypass now go with each record
        read (the knee the clip reading needs, the scope's dimming), so a change does not redraw the past. */
    void update (double dt, Mode mode, bool bypassed);

    // History (the scope)
    std::int64_t newest() const noexcept { return written - 1; }       // −1 before the first record
    std::int64_t oldest() const noexcept { return std::max<std::int64_t> (firstHeld, written - capacity); }
    const Record& record (std::int64_t number) const noexcept { return records[(size_t) (number & (capacity - 1))]; }
    double recordsPerSecond() const noexcept { return perSecond; }

    /** The newest record with anything the scope can draw (an extreme over silentBelow); older than oldest() if none. */
    std::int64_t lastAudible() const noexcept { return audible; }

    /** Bumped when the history restarts (a new rate, or a gap the feed no longer holds): the scope redraws whole. */
    std::uint32_t generation() const noexcept { return restarts; }

    // Meters, in dB
    float clipDb() const noexcept { return clipShown; }                // the reduction now, released at 30 dB/s
    float clipHoldDb() const noexcept { return clipHold; }             // the most since a reset
    float outPeakDb (int ch) const noexcept { return outPeak[(size_t) ch]; }
    float outRmsDb (int ch) const noexcept { return outRms[(size_t) ch]; }
    float outHoldDb (int ch) const noexcept { return outHold[(size_t) ch]; }
    float outHoldMaxDb() const noexcept { return std::max (outHold[0], outHold[1]); }
    int channels() const noexcept { return channelCount; }
    void resetClipHold() noexcept { clipHold = 0.0f; }
    void resetOutHold() noexcept { outHold = { floorDb, floorDb }; }

    /** A column's reduction as the Clip meter reads it: the feed's, but none while the input stays under the knee
        (a resampler's reshaping of the peaks is not a cut: src/ui/DESIGN.md, Meters). */
    static float clipDbOf (const dsp::ScopeColumn&, Mode);

    /** Whether a side's input reached the knee, so the curve could have removed something there. */
    static bool overKnee (float inputExtreme, float ceiling, double kneeStart) noexcept;

    static constexpr int capacity = 1 << 14;     // ≥ 10 s and the envelope's margin at every rate (0.64 ms columns at least)
    static constexpr float floorDb = -100.0f;
    static constexpr float silentBelow = 3.0e-5f;     // −90 dBFS: under a tenth of a physical pixel on the tallest scope at 200 %
    static constexpr float clipReleaseDbPerSecond = 30.0f, peakFallDbPerSecond = 20.0f / 1.5f, rmsSeconds = 0.3f;

private:
    void restart();

    const dsp::ScopeFeed& feed;
    std::vector<Record> records;
    std::vector<dsp::ScopeColumn> buffer;
    std::int64_t cursor = 0, written = 0, firstHeld = 0, audible = -1;
    std::uint32_t epoch = 0, restarts = 0;
    double perSecond = 1500.0;
    int channelCount = 2;
    bool started = false;

    float clipShown = 0.0f, clipHold = 0.0f;
    std::array<float, 2> outPeak { floorDb, floorDb }, outRms { floorDb, floorDb }, outHold { floorDb, floorDb };
    std::array<double, 2> outPower {};
    double sinceColumns = 1.0;
};

} // namespace galena::ui
