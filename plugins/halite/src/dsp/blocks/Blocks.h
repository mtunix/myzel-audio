#pragma once

#include "dsp/Modes.h"
#include "dsp/detector/Reduction.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

namespace halite::dsp::blocks
{

/** The finest and coarsest numbers every part of Blocks shares (NOTES.md). */
inline constexpr double columnSeconds = 0.005;      // the overview's columns, on multiples of it from song position 0
inline constexpr double fadeSeconds = 0.010;        // from the live detector to the blocks, plan to plan, and a block's fades by default
inline constexpr double minBlockSeconds = 0.015;
inline constexpr float deepestCutDb = 24.0f;        // what Split's fits hold (essDeepestCutDb)
inline constexpr float trimLimitDb = 24.0f;

enum class FadeCurve
{
    smooth = 0,     // a raised cosine
    linear
};
inline constexpr int numFadeCurves = 2;

/** How every block of a song is cut: the user's, kept with the song (NOTES.md, Options). */
struct Options
{
    int fadeMs = 10;                        // each fade's length, centred on its edge
    FadeCurve curve = FadeCurve::smooth;    // linear in gain either way: both sides of a cut are the same audio
    int guardMs = 20;                       // Burst Guard: what S holds for this long in all is a block's level (levelOf); 0: its peak

    static constexpr int minFadeMs = 5, maxFadeMs = 50, maxGuardMs = 40, guardStepMs = 5;

    /** Within the limits, the guard on its steps. */
    Options valid() const noexcept
    {
        return { std::clamp (fadeMs, minFadeMs, maxFadeMs), curve == FadeCurve::linear ? curve : FadeCurve::smooth,
                 (std::clamp (guardMs, 0, maxGuardMs) + guardStepMs / 2) / guardStepMs * guardStepMs };
    }
    bool operator== (const Options&) const = default;
};

/** One ess: a stretch of the song that gets one steady gain. Times in seconds of song position. */
struct Block
{
    std::uint32_t id = 0;       // unique in its scan, never reused; 0: none
    double start = 0.0, end = 0.0;
    double foundStart = 0.0, foundEnd = 0.0;    // the edges the scan gave it; drawn by hand: as drawn
    float levelDb = -96.0f;     // the S it holds for Options::guardMs in all (levelOf, BlockFinder.h), in the scan's unit (Voice: over the voice; Allround: dBFS)
    float trimDb = 0.0f;        // the user's: negative cuts more, positive less
    bool off = false;           // the user's: the ess stays as sung
    bool byHand = false;        // drawn by the user, not found by the scan
    bool edgesByHand = false;

    bool touched() const noexcept { return off || byHand || edgesByHand || trimDb < 0.0f || trimDb > 0.0f; }
    bool operator== (const Block&) const = default;
};

/** What Threshold and Range make of a level: the live detector's law at that S. */
inline float automaticCutDb (float levelDb, float thresholdDb, float rangeDb) noexcept
{
    return reductionDb (levelDb - thresholdDb, rangeDb);
}

/** The cut a block plays, dB ≥ 0: the one rule for the audio thread, the display and the tests. */
inline float cutDb (const Block& b, float thresholdDb, float rangeDb) noexcept
{
    return b.off ? 0.0f : std::clamp (automaticCutDb (b.levelDb, thresholdDb, rangeDb) - b.trimDb, 0.0f, deepestCutDb);
}

/** How much of a fade `length` long is done `seconds` after its middle. */
inline double faded (double seconds, double length, FadeCurve curve) noexcept
{
    const auto half = 0.5 * length;
    if (seconds <= -half)
        return 0.0;
    if (seconds >= half)
        return 1.0;
    return 0.5 + (curve == FadeCurve::linear ? seconds / length : 0.5 * std::sin (std::numbers::pi * seconds / length));
}

/** The lengths of a block's two fades, seconds. */
struct Fades
{
    double in = fadeSeconds, out = fadeSeconds;
};

/**
    What of Options::fadeMs a block has room for: two thirds of its length, so that it always reaches its gain, and where
    a neighbour's fade would run into its own, the shorter of the two for both, so that their depths never add up.
*/
inline Fades fadesOf (std::span<const Block> blocks, std::size_t index, int fadeMs) noexcept
{
    const auto wanted = fadeMs / 1000.0;
    const auto room = [&] (std::size_t i) { return std::min (wanted, (blocks[i].end - blocks[i].start) * 2.0 / 3.0); };
    const auto own = room (index);
    const auto beside = [&] (std::size_t other, double gap)
    {
        const auto theirs = room (other);
        return gap < 0.5 * (own + theirs) ? std::min (own, theirs) : own;
    };
    return { index > 0 ? beside (index - 1, blocks[index].start - blocks[index - 1].end) : own,
             index + 1 < blocks.size() ? beside (index + 1, blocks[index + 1].start - blocks[index].end) : own };
}

/** How much of a block's cut stands at `seconds`. */
inline double shareOf (const Block& b, const Fades& f, FadeCurve curve, double seconds) noexcept
{
    return faded (seconds - b.start, f.in, curve) * faded (b.end - seconds, f.out, curve);
}

/** One column of the scanned song: what the display draws and what the played audio is recognised by. */
struct Column
{
    std::uint8_t peak = 0;          // input sample peak: dBFS + 96 in half dB, 0: silence or nothing scanned
    std::uint8_t sibilance = 0;     // largest S: dB + 96 in half dB, 0: the floor
    bool operator== (const Column&) const = default;
};

inline std::uint8_t toByte (float db) noexcept { return (std::uint8_t) std::clamp ((int) ((db + 96.0f) * 2.0f + 0.5f), 0, 255); }
inline float toDb (std::uint8_t b) noexcept { return (float) b * 0.5f - 96.0f; }

/** A stretch of the song that was scanned without a break; stretches never touch or overlap. */
struct Stretch
{
    std::int64_t firstColumn = 0;       // song position firstColumn · columnSeconds
    std::vector<Column> columns;

    std::int64_t endColumn() const noexcept { return firstColumn + (std::int64_t) columns.size(); }
    double start() const noexcept { return (double) firstColumn * columnSeconds; }
    double end() const noexcept { return (double) endColumn() * columnSeconds; }
    bool operator== (const Stretch&) const = default;
};

/** The detector's settings a scan's levels depend on; others ask for a new scan. */
struct ScanConditions
{
    Detection detection = Detection::voice;
    float detectLowHz = 0.0f, detectHighHz = 0.0f, focus = 0.0f, keyHpfHz = 0.0f;
    StereoMode stereo = StereoMode::linked;
    KeySource key = KeySource::internal;
    bool operator== (const ScanConditions&) const = default;
};

/** Columns whose S comes from an earlier scan with other settings than Song::conditions (NOTES.md, Scan, edits, session). */
struct Outdated
{
    std::int64_t firstColumn = 0, endColumn = 0;
    bool otherUnit = false;     // of the other Detection: levels unknown there, the live detector works until it is scanned
    bool operator== (const Outdated&) const = default;
};

/** Everything Blocks knows about a song: what the session keeps. Blocks sorted by start, never overlapping. */
struct Song
{
    ScanConditions conditions;
    std::vector<Stretch> stretches;
    std::vector<Block> blocks;
    std::vector<Outdated> outdated;     // sorted, never overlapping; empty: all of it was scanned with `conditions`
    std::uint32_t nextId = 1;
    Options options;

    /** Nothing scanned and nothing drawn, whatever the options. */
    bool empty() const noexcept { return stretches.empty() && blocks.empty(); }
    bool operator== (const Song&) const = default;
};

} // namespace halite::dsp::blocks
