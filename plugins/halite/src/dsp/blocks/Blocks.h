#pragma once

#include "dsp/Modes.h"
#include "dsp/detector/Reduction.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace halite::dsp::blocks
{

/** The finest and coarsest numbers every part of Blocks shares (NOTES.md). */
inline constexpr double columnSeconds = 0.005;      // the overview's columns, on multiples of it from song position 0
inline constexpr double fadeSeconds = 0.010;        // a block's raised-cosine fades, centred on its edges
inline constexpr double minBlockSeconds = 0.015;    // longer than a fade, so a block always reaches its gain
inline constexpr float deepestCutDb = 24.0f;        // what Split's fits hold (essDeepestCutDb)
inline constexpr float trimLimitDb = 24.0f;

/** One ess: a stretch of the song that gets one steady gain. Times in seconds of song position. */
struct Block
{
    std::uint32_t id = 0;       // unique in its scan, never reused; 0: none
    double start = 0.0, end = 0.0;
    double foundStart = 0.0, foundEnd = 0.0;    // the edges the scan gave it; drawn by hand: as drawn
    float levelDb = -96.0f;     // the S it reaches for 20 ms in all (levelOf, BlockFinder.h), in the scan's unit (Voice: over the voice; Allround: dBFS)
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

    bool empty() const noexcept { return stretches.empty() && blocks.empty(); }
    bool operator== (const Song&) const = default;
};

} // namespace halite::dsp::blocks
