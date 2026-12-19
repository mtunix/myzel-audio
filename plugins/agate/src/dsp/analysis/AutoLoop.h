#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <cstdint>
#include <vector>

// Auto-loop (NOTES.md, Auto-loop): normalised cross-correlation near the end of the stable part,
// candidates ranked by seam error with longer loops preferred, each with the crossfade the corr rule
// gives it and the correlation its correlated shape is matched to. A port of the M0 prototype
// (prototypes/analysis/aloop.py), in double.

namespace agate::analysis
{

/** What the search reads: the mono mix and the pitch job's stable part, in the buffer's frames. */
struct LoopSearch
{
    const std::vector<float>* mono = nullptr;
    double rate = 0.0;
    std::int64_t stableStart = 0, stableEnd = 0;        // the prototype's a and b: the first and last stable frame's start
    double f0 = 0.0;                                    // the tracker's plain f0, Hz; 0 when unpitched (P = 10 ms)
};

inline constexpr int keptLoopCandidates = 8;

/**
    The ranked candidates, at most `count`, refined and with their crossfade (frames relative to the
    buffer). Empty when the stable part is too short for a loop of the minimum length.
*/
std::vector<LoopCandidate> findLoops (const LoopSearch&, int count = keptLoopCandidates, const CancelToken& = {});

/** The corr rule's crossfade: min (L/4, s − a, max (10 ms, 4P)·(1 + 50·(1 − NCC))), truncated. */
std::int64_t corrCrossfade (std::int64_t s, std::int64_t e, std::int64_t stableStart, double ncc, double rate, double f0) noexcept;

/** Fink, Holters & Zölzer's eq. 18 between the X frames before e and the X before s, means removed (1 when X is 0). */
double crossfadeCorrelation (const std::vector<float>& mono, std::int64_t s, std::int64_t e, std::int64_t x) noexcept;

/** Eq. 17: the fade-in gain at α (the fade-out is the same at 1 − α); r clamped to [−0.5, 1]. */
double correlatedGain (double alpha, double r) noexcept;

/** The candidate's loop body with its crossfade baked in, as the player plays it (a pre-loop crossfade). */
std::vector<double> bakedLoopBody (const std::vector<float>& mono, const LoopCandidate&);

/** The loop stage for the job service: needs the pitch stage's stable part; file frames in the result. */
void runLoopStage (StageContext&);

} // namespace agate::analysis
