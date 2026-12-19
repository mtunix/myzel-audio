#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <cstdint>
#include <vector>

// Onset detection (NOTES.md, Slicing): SuperFlux (Böck & Widmer 2013) at 200 frames a second, its
// peak picking with a sensitivity, and the slice start each onset gives. A port of the M0 prototype
// (prototypes/analysis/agan.py, superflux_odf and peak_pick), in double.

namespace agate::analysis
{

inline constexpr double onsetFramesPerSecond = 200.0;

/** The onset detection function, one value per frame i at i·fs/200 (frames centred there); `lag` gets μ. */
std::vector<double> superFlux (const std::vector<float>& mono, double rate, int* lag = nullptr, const CancelToken& = {});

/**
    Every frame that is the maximum over ±30 ms, with its height above the mean over −100 … +70 ms
    (what the cache keeps: NOTES.md, The cache). A sensitivity selects from these.
*/
struct OdfPeak
{
    std::int64_t frame = 0;                             // ODF frame
    double height = 0.0;
};
std::vector<OdfPeak> odfPeaks (const std::vector<double>& odf);

/** δ of the sensitivity in percent: 0.4 · 2^((50 − s)/12.5), so 50 % is the tuned 0.4. */
double deltaOf (double sensitivityPercent) noexcept;

/** The peaks at least δ high and more than 30 ms after the previous one taken: the prototype's peak_pick. */
std::vector<std::int64_t> pickOnsets (const std::vector<OdfPeak>&, double delta);

/** Onset times in seconds of picked ODF frames. */
std::vector<double> onsetSeconds (const std::vector<std::int64_t>& frames);

/**
    The slice start of an onset at ODF frame i (NOTES.md, Slice start): to the latest frame within 1 dB
    of the least 1 ms energy from 20 ms before i·fs/200 to 10 ms after, then to the nearest zero crossing
    at or before it within 1 ms. Frames of `mono`.
*/
std::int64_t sliceStart (const std::vector<float>& mono, double rate, std::int64_t odfFrame) noexcept;

/** The onset stage for the job service: every peak, its slice start in file frames, its height. */
void runOnsetStage (StageContext&);

/** The time side's stages: onsets and the loop search. */
void addTimeStages (Stages&);

//==============================================================================
/** F-measure of detections against references (seconds), each reference matched to the nearest unused detection within ±window. */
struct OnsetScore
{
    double f = 0.0, precision = 0.0, recall = 0.0;
    int truePositives = 0, falsePositives = 0, falseNegatives = 0;
};
OnsetScore scoreOnsets (std::vector<double> detected, std::vector<double> reference, double window);

/** References within `width` seconds combined into the first (the paper's evaluation, 30 ms). */
std::vector<double> combineOnsets (std::vector<double> times, double width = 0.03);

} // namespace agate::analysis
