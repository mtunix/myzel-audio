#pragma once

#include "dsp/analysis/Analysis.h"
#include "dsp/edit/Plan.h"
#include "dsp/match/Matcher.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace spinel::learn
{

/** What one Learn found out about one stretch of the song. Times inside are seconds from its start. */
struct Region
{
    double sampleRate = 0.0;                        // the rate its start and lags are counted in
    std::int64_t start = 0;                         // song position, samples
    std::vector<analysis::SpliceFrame> frames;      // the double, every 5 ms
    std::vector<std::uint8_t> leadLevels;           // the lead, dBFS + 100, every 5 ms
    std::vector<match::Point> points;
    std::vector<match::Room> room;                  // every 5 ms

    double startSeconds() const noexcept { return static_cast<double> (start) / sampleRate; }
    double seconds() const noexcept { return static_cast<double> (frames.size()) / analysis::framesPerSecond; }
    double endSeconds() const noexcept { return startSeconds() + seconds(); }
};

/** A learned match gives way to the user's this near it, on either side, in seconds. */
inline constexpr double replacesWithin = 0.080;

/** What the user changed by hand, in seconds of the song, whatever was learned there. */
struct Edits
{
    std::vector<match::Point> points;               // moved or added
    std::vector<edit::Protected> leftAlone;
    std::vector<match::Point> kept, removed;        // learned matches found right, or wrong
    bool empty() const noexcept { return points.empty() && leftAlone.empty() && kept.empty() && removed.empty(); }
    /** Whether a list has this match, or the one another Learn found in its place. */
    static bool holds (const std::vector<match::Point>&, const match::Point&) noexcept;
    bool leavesAlone (double dbl) const noexcept;
};

/** Everything a double knows. Regions are in order and never overlap. */
struct Learned
{
    std::vector<Region> regions;
    Edits edits;
    std::uint32_t session = 0;      // counts the sessions loaded, so that an edit made to one never lands in the next; not saved
};

/** Puts a new region in; older ones give way where it lies. */
void insertRegion (std::vector<Region>& regions, Region region);

/** A region's points with the user's in place of what they replace, seconds from the region's start. */
std::vector<match::Point> pointsWithEdits (const Region& region, const Edits& edits);

bool sameEdits (const Edits&, const Edits&) noexcept;
/** Matches the matcher was unsure of and the user has neither settled nor left alone. */
int numToCheck (const Learned& known);

/** A region's room, with none around the user's points, which are meant exactly, nor where he took one out. */
std::vector<match::Room> roomWithEdits (const Region& region, const Edits& edits);

/** The region at another sample rate: the same moments, lags in the new samples. */
Region atSampleRate (const Region& region, double sampleRate);

/** The session's form of a region: little-endian, columns of like bytes, so it compresses well. */
std::vector<std::uint8_t> toBytes (const Region& region);
/** Empty if the bytes are damaged or from a later version. */
std::optional<Region> fromBytes (const std::uint8_t* data, std::size_t size);

} // namespace spinel::learn
