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
    /** How late the double is, in seconds; negative when early. */
    double late() const noexcept { return dbl - lead; }
};

/** The matcher's constants, found on M0's tuning half (NOTES.md, Matching). */
struct MatchTuning
{
    double levelWeight = 0.09;      // per dB of level difference, both relative to their take's peak
    double slopeWeight = 1.0;      // the shape's movement counts beside the shape itself
    double onsetWeight = 0.3;       // a start against a start
    double stepPenalty = 0.48;      // for each frame the shift moves
    double restPenalty = 0.0015;     // for each frame of shift, so silence drifts back to none
    double higherWeight = 0.25;      // the last coefficient's weight against the first's
    double snapFrames = 3.0;        // how far a start may settle from the path
    double snapPenalty = 0.03;     // per frame of it
    double onsetThreshold = 0.02;
    double bend = 0.0045;            // seconds the path may leave the line between two points before it gets one of its own
};

struct MatchOptions
{
    double range = 0.25;    // seconds: the largest shift considered
    MatchTuning tuning {};
};

/** For every frame of the lead, how many frames later (or earlier) the double sings it. Both takes start
    at the same moment of the song. */
std::vector<int> matchFrames (const analysis::Features& lead, const analysis::Features& dbl, const MatchOptions& options, double* costOut = nullptr);

/** Which of the double's analyses (analysis::voices) fits the lead best, judged on up to a minute of singing. */
std::size_t closestVoice (const analysis::Features& lead, const std::vector<analysis::Features>& dbl, const MatchOptions& options);

/** Both of the above for two finished analyses that start at the same moment. */
std::vector<Point> matchTakes (const analysis::TakeAnalysis& lead, const analysis::TakeAnalysis& dbl, const MatchOptions& options);

/** The syllable starts and phrase ends of the double with their partners in the lead (NOTES.md, Points),
    in order, seconds from the takes' start. */
std::vector<Point> matchPoints (const analysis::Features& lead, const analysis::Features& dbl, const MatchOptions& options);

} // namespace spinel::match
