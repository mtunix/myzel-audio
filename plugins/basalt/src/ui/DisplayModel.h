#pragma once

#include "dsp/feed/DisplayFeed.h"
#include "ui/DisplayScales.h"

#include <array>
#include <cstdint>
#include <vector>

namespace basalt::ui
{

/** In or Out: a falling peak, the RMS over 300 ms, the highest peak since a reset, per channel in dBFS. */
struct LevelMeter
{
    std::array<float, 2> peak { floorDb, floorDb }, rms { floorDb, floorDb }, hold { floorDb, floorDb };
    std::array<double, 2> power {};

    float holdMax() const noexcept { return std::max (hold[0], hold[1]); }
    void resetHold() noexcept { hold = { floorDb, floorDb }; }
};

/**
    The editor's one reader of the display feed (src/dsp/feed/NOTES.md), updated first in each
    frame: the newest columns mirrored with the channels combined, the level histogram of the last
    30 s, the meters' ballistics and the curve's dot. Allocated when the editor opens; nothing per
    frame.
*/
class DisplayModel
{
public:
    /** One feed column, the louder channel. */
    struct Record
    {
        float inPeak = 0.0f, inPower = 0.0f, outPeak = 0.0f, keyPeak = 0.0f, keyPower = 0.0f;
        float reductionDb = 0.0f, liftDb = 0.0f;
        float levelDb = floorDb;            // the key's level over 10 ms, a sine reading its peak: the histogram's
        bool bypassed = false;              // read while Bypass was on
    };

    /** Where the level is on the curve: the key's level and what the model makes of it now. */
    struct Dot
    {
        float inDb = floorDb, outDb = floorDb;
    };

    explicit DisplayModel (const dsp::DisplayFeed&);

    void update (double dt, bool bypassed);

    // The timeline
    std::int64_t newest() const noexcept { return shownWritten - 1; }       // −1 before the first record
    std::int64_t oldest() const noexcept { return frozen ? held.oldest : oldestLive(); }
    const Record& record (std::int64_t number) const noexcept { return (frozen ? held.records : records)[slot (number)]; }
    double recordsPerSecond() const noexcept { return perSecond; }

    /** The newest record with anything to draw; older than oldest() if none. */
    std::int64_t lastAudible() const noexcept { return frozen ? held.audible : audible; }

    /** Bumped when the history restarts (a new rate, or a gap the feed no longer holds). */
    std::uint32_t generation() const noexcept { return restarts; }

    /** Holds the timeline where it is, for as long as it is on; the meters and the histogram run on. Not stored. */
    void setFrozen (bool);
    bool isFrozen() const noexcept { return frozen; }

    // The histogram: 1 dB bins, bin b holding levels from −60 + b, the key's on the detector scale
    static constexpr int numBins = 60;
    static constexpr double histogramSeconds = 30.0;
    const std::array<int, numBins>& histogram() const noexcept { return bins; }

    /** One step of the level's smoothing over `seconds` of mean square: 10 ms, so a bass reads as a level, not as its cycle. */
    static void follow (double& smoothed, double meanSquare, double seconds) noexcept;
    static float levelOf (double meanSquare) noexcept;

    /** The bin a level falls in, −1 under −60 dB. */
    static int binOf (float levelDb) noexcept;

    // Meters
    LevelMeter& in() noexcept { return input; }
    LevelMeter& out() noexcept { return output; }
    int channels() const noexcept { return channelCount; }
    float reductionDb() const noexcept { return reduction; }        // now, falling at 60 dB/s
    float liftDb() const noexcept { return lift; }
    float reductionHoldDb() const noexcept { return reductionHold; }
    float liftHoldDb() const noexcept { return liftHold; }
    void resetReductionHold() noexcept { reductionHold = liftHold = 0.0f; }

    /** The dot now and where it was, oldest first; levels under −60 are off the plot. */
    static constexpr int trailLength = 24;
    const std::array<Dot, trailLength>& trail() const noexcept { return dots; }
    const Dot& dot() const noexcept { return dots.back(); }

    static constexpr int capacity = 1 << 16;                        // ≥ 41 s at every rate
    static constexpr float peakFallDbPerSecond = 20.0f / 1.5f, reductionFallDbPerSecond = 60.0f, rmsSeconds = 0.3f;

private:
    static size_t slot (std::int64_t number) noexcept { return (size_t) (number & (capacity - 1)); }
    std::int64_t oldestLive() const noexcept { return std::max<std::int64_t> (firstHeld, written - capacity); }
    void restart();
    void forgetHistogram();
    void moveMeter (LevelMeter&, const std::array<float, 2>& peak, const std::array<double, 2>& power, int columns, double dt);

    // The history as it was at Freeze: the live one runs on and would overwrite it.
    struct Held
    {
        std::vector<Record> records;
        std::int64_t oldest = 0, audible = -1;
    };

    const dsp::DisplayFeed& feed;
    std::vector<Record> records;
    Held held;
    std::vector<dsp::DisplayColumn> buffer;
    std::int64_t cursor = 0, written = 0, shownWritten = 0, firstHeld = 0, audible = -1, counted = 0;
    std::uint32_t epoch = 0, restarts = 0;
    double perSecond = 1500.0;
    int channelCount = 2;
    bool started = false, frozen = false;

    std::array<int, numBins> bins {};
    double level = 0.0;
    LevelMeter input, output;
    float reduction = 0.0f, lift = 0.0f, reductionHold = 0.0f, liftHold = 0.0f;
    std::array<Dot, trailLength> dots {};
    double sinceColumns = 1.0, sinceDot = 0.0;
};

} // namespace basalt::ui
