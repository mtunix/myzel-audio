#pragma once

#include "dsp/analysis/Analysis.h"

#include <array>
#include <vector>

namespace spinel::match
{

/** One moment of the double and the moment of the lead it belongs to, in seconds of song time. */
struct Point
{
    double lead = 0.0;
    double dbl = 0.0;
    double doubt = 0.0;     // the evidence's cost around it; none for a point moved by hand
    /** How late the double is, in seconds; negative when early. */
    double late() const noexcept { return dbl - lead; }
    /** Worth a listen, not wrong: most marked matches are right (NOTES.md, Doubt). */
    bool unsure() const noexcept { return doubt >= 4.0; }
};

/** How far a frame's shift could move, earlier and later, and still be as likely: in a held vowel a lot, on a
    consonant hardly at all. The planner puts its joins where there is room (NOTES.md, Room). */
struct Room
{
    std::uint8_t earlier = 0, later = 0;        // milliseconds
};

/** The matcher's constants (NOTES.md, Tuning). Costs are the evidence's: about -log likelihood. */
struct MatchTuning
{
    double onsetWeight = 0.1;       // a start against a start
    double stepPenalty = 0.8;       // for each frame the shift moves
    double restPenalty = 0.0015;    // for each frame of shift, so silence drifts back to none
    double snapFrames = 3.0;        // how far a start may settle from the path
    double snapPenalty = 0.03;      // per frame of it
    double onsetThreshold = 0.02;
    double bend = 0.0045;           // seconds the path may leave the line between two points before it gets one of its own
    double pointCost = 8.0;         // what a point has to explain to stay
    double roomCost = 0.5;          // how much less likely a shift may be and still count as room
    double mostRoom = 0.060;        // seconds
};

struct MatchOptions
{
    double range = 0.25;            // seconds: the largest shift considered
    MatchTuning tuning {};
};

struct Match
{
    std::vector<Point> points;      // in order, seconds from the takes' start
    std::vector<Room> room;         // for every frame of the lead
};

/** Two finished analyses that start at the same moment of the song. Allocates, and takes a second or so for a
    minute of singing. */
Match matchTakes (const analysis::TakeAnalysis& lead, const analysis::TakeAnalysis& dbl, const MatchOptions& options);

} // namespace spinel::match
