#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <optional>
#include <vector>

// Root key and fine tune (NOTES.md, Root key and fine tune): the probabilistic-threshold YIN with its
// Viterbi path, the stable part, the spectral octave check, the fine tune over period multiples, and
// MPM as the fallback. A port of the M0 prototype (prototypes/analysis/agan.py), in double.

namespace agate::analysis
{

inline constexpr double pitchFMin = 25.0, pitchFMax = 4400.0;

/** The label audit (NOTES.md, Gates): a diagnostic, never a gate subset. */
struct LabelAudit
{
    bool measured = false;
    double oddDb = -200.0;                              // strongest counting odd partial (1, 3, 5) of the label re its first six
    double subDb = -200.0;                              // strongest counting odd partial of half the label
    bool passes() const noexcept { return measured && oddDb >= -25.0 && subDb < -25.0; }
};

struct PitchOptions
{
    bool alwaysRunMpm = false;                          // the gates' MPM row; the job runs MPM only as the fallback
    double labelHz = 0.0;                               // > 0: audit this label on the stable part's spectrum
    double maxSeconds = 20.0;                           // the part of the signal the tracker reads
};

/** Every figure of one analysis: the job keeps PitchResult, the gates and the tests read the rest. */
struct PitchDetail
{
    PitchResult result;
    bool trackerStable = false;                         // the tracker's stable part had ≥ 10 frames
    int stableFrames = 0;                               // the stable part's frame count (tracker or MPM)
    double trackerF0 = 0.0;                             // Hz, plain f0 (the stable part's median), 0 if none
    double mpmF0 = 0.0;                                 // Hz, MPM's plain f0 when it ran, 0 if none
    double octaveFactor = 1.0;
    double rate = 0.0;                                  // the analysis rate after decimation
    LabelAudit audit;                                   // when PitchOptions::labelHz is set
};

/** The analysis of a mono signal at `rate` (decimated to ≤ 48 kHz first). */
PitchDetail analysePitch (const std::vector<float>& mono, double rate, const PitchOptions& = {}, const CancelToken& = {});

/** MIDI key and cents of a frequency (NOTES.md, Conventions): k = round (69 + 12 log2 (f / 440)), cents in [−50, +50). */
struct KeyAndCents
{
    int key = 60;
    double cents = 0.0;
};
KeyAndCents keyOf (double f) noexcept;

/**
    The dominant periodicity of the labelled pitch by a time-domain measure, independent of the
    tracker's partial measure (NOTES.md, Exclusion list): the normalised autocorrelation of the
    steady part at the label's period P, at 2P and at P/2.
*/
struct Periodicity
{
    bool measured = false;
    double atPeriod = 0.0, atDouble = 0.0, atHalf = 0.0;
    bool halfMeasured = false;                          // P/2 is ≥ 4 samples
    enum class Verdict { label, octaveBelow, octaveAbove, unmeasured };
    Verdict verdict = Verdict::unmeasured;
};
Periodicity periodicityOfLabel (const std::vector<float>& mono, double rate, double labelHz);

/** The pitch stage for the job service. */
void runPitchStage (StageContext&);

/** Decimate by 2 or 4 to at most 48 kHz with a linear-phase half-band chain (NOTES.md, Conventions). */
std::vector<float> decimateForPitch (const std::vector<float>& mono, double rate, double& outRate);

} // namespace agate::analysis
