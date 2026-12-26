#pragma once

#include "dsp/analysis/Analysis.h"
#include "dsp/match/Matcher.h"

#include <cstdint>
#include <vector>

namespace spinel::edit
{

/** One join: from `at` on (samples of song time, the middle of the fade) the double plays from `after`
    samples ahead of the song instead of `before`; behind it when negative. */
struct Splice
{
    std::int64_t at = 0;
    int before = 0, after = 0;
    int fade = 0;                // samples, centred on `at`
    bool equalPower = false;     // the two sides are unrelated (silence, breath, consonant noise)
};

/** The whole edit for a learned stretch: between splices the double plays untouched, only shifted. */
using Plan = std::vector<Splice>;

/** A stretch of song time (seconds) the user marked to be left alone. */
struct Protected
{
    double from = 0.0, to = 0.0;
};

/** How much lateness may stay at a Tightness of 0 … 1, in seconds: none at 1, all of it at 0. */
double allowedLooseness (double tightness) noexcept;

/** What a point is corrected by, in seconds: the part of its lateness beyond the looseness. */
double correction (double late, double tightness) noexcept;

/** What the search trades, in units of one clean join (NOTES.md, Planning). */
struct PlanTuning
{
    double join = 1.0;          // each one
    double mismatch = 20.0;     // times how badly its two sides match
    double change = 4.0;        // times how much the level changes there
    double gapJoin = 0.3;       // one in the quiet
    double stray = 100.0;       // per second, 10 ms outside the looseness; grows with the square
    double offCentre = 0.02;    // per second and ms inside it, so the middle wins a tie
};

struct PlanOptions
{
    double tightness = 0.8;
    double range = 0.25;            // seconds, no shift exceeds it
    bool proportional = false;      // M0's other candidate: Tightness as a share of the lateness
    PlanTuning tuning {};
};

/** Points and splice frames in seconds and frames from the learned stretch's start; the plan in samples
    from there. `room` is how far each frame may stray for nothing, as far as it goes: none where it ends. */
Plan makePlan (const std::vector<match::Point>& points, const std::vector<match::Room>& room, const std::vector<analysis::SpliceFrame>& frames,
               const std::vector<Protected>& leftAlone, double sampleRate, const PlanOptions& options);

} // namespace spinel::edit
