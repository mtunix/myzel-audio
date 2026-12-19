#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <vector>

// BS.1770 loudness, the attack-weighted sort key, the spectral centroid fallback and normalise
// (NOTES.md, Velocity layers, Normalise). Channels are summed with weight 1 each, as BS.1770 does for
// two channels; files with more channels sum every channel with weight 1 (no surround weights).

namespace agate::analysis
{

/** Integrated loudness, LUFS: blocks of 400 ms every 100 ms, gates −70 LUFS and −10 LU. −inf for silence. */
double integratedLoudness (const std::vector<std::vector<float>>& channels, double rate);

/** The attack-weighted loudness, LUFS: 50 ms steps from the first block within 20 dB of the loudest, weights exp (−t / τ). */
double attackLoudness (const std::vector<std::vector<float>>& channels, double rate, double tau = 0.5);

/** Sample peak over all channels, dBFS. */
double peakDb (const std::vector<std::vector<float>>& channels);

/** The spectral centroid of the first 0.5 s after the onset (the energy envelope's first rise above −40 dB of its peak), Hz. */
double onsetCentroid (const std::vector<float>& mono, double rate);

/** Every loudness figure of one file or region. */
LoudnessResult measureLoudness (const Audio&);

/** The loudness stage for the job service. */
void runLoudnessStage (StageContext&);

/** Normalise (NOTES.md, Normalise): the level that brings `integrated` to `target`, clamped to −96 … +24 dB. 0 for silence. */
float normaliseGainDb (double integrated, double target) noexcept;

/**
    The same, solved on the result's block powers: a gain moves blocks across the −70 LUFS gate, so
    one step of `target − integrated` can miss by more than 1 LU on a decaying note (NOTES.md, Normalise).
*/
float normaliseGainDb (const LoudnessResult&, double target);

/** Integrated loudness of the blocks with every power scaled by `gain` (power ratio). */
double integratedLoudness (const std::vector<float>& blockPowers, double gain);

} // namespace agate::analysis
