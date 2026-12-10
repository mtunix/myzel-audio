#pragma once

// The gates of PLAN.md (Measurement and quality gates) as measurements through the processor, with
// the methods and limits of src/dsp/clip/NOTES.md (Gates: what M1's GalenaMeasure should run).
// Each gate returns rows with a verdict; tools/measure prints them, tests/GateTests.cpp and
// tests/GoldenTests.cpp check them. Catch-free, so GalenaMeasure links it too.

#include "dsp/Modes.h"

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace galena::measure
{

enum class Verdict
{
    pass,
    fail,
    reported,   // measured and shown, not gated
    voided      // a gated row that failed while the machine was loaded (perf): not counted
};

const char* verdictName (Verdict);

struct Row
{
    std::string gate;   // ceiling, residue, aliasing, passband, autogain, delta, clicks, latency, determinism, perf, selftest
    std::string group;  // rows of a group collapse into one line of the readable table while they all pass
    std::string item;
    double measured = std::numeric_limits<double>::quiet_NaN();
    double target = std::numeric_limits<double>::quiet_NaN();
    double low = -std::numeric_limits<double>::infinity();     // a gated row passes if low <= measured <= high
    double high = std::numeric_limits<double>::infinity();
    std::string unit;
    Verdict verdict = Verdict::reported;
    std::string note;
};

/** True when no gated row failed. */
bool passed (const std::vector<Row>&);

/** The bounds as text: "[-0.01, 0.01]", "<= -60", ">= 0", "= 0". */
std::string boundsText (const Row&);

/** One line: gate, group, item, measured against target and bounds, verdict, note. */
std::string describe (const Row&);

/** The gated row closest to its bounds (or furthest past them, if one fails); null if none is gated. */
const Row* worstRow (const std::vector<Row>&);

struct Options
{
    bool quick = false;                     // the reduced grids CI runs
    int jobs = 2;                           // worker threads
    std::vector<double> rates;              // empty: the gate's own (44.1, 48 and 96 kHz in full)
    std::vector<OversamplingFilter> filters;    // empty: both
    std::vector<int> factors;               // factor indices; empty: every one the rate allows
    std::vector<Mode> modes;                // empty: all four
    std::string corpusDir;                  // empty: plugins/galena/tests/corpus
    std::string goldenDir;                  // empty: plugins/galena/tests/golden
    std::string outDir;                     // listen: where the kit is written
    bool updateGolden = false;              // determinism: re-record the goldens instead of comparing
    int cpu = -1;                           // perf: the core the measuring thread is pinned to; -1 unpinned
};

std::vector<Row> ceiling (const Options&);
std::vector<Row> residue (const Options&);
std::vector<Row> aliasing (const Options&);
std::vector<Row> passband (const Options&);
std::vector<Row> autoGain (const Options&);
std::vector<Row> delta (const Options&);
std::vector<Row> clicks (const Options&);
std::vector<Row> latency (const Options&);
std::vector<Row> determinism (const Options&);
std::vector<Row> perf (const Options&);

/** Every measurement on a known answer: synthetic spectra, delays, clicks, bounds and golden comparisons. */
std::vector<Row> selfTest (const Options&);

/** The listening kit: the excerpts through every mode at a few Ceilings, and Delta, as WAV files in o.outDir with a README. */
std::vector<Row> listen (const Options&);

/**
    NOTES.md, Aliasing: the last N samples of a run periodic in N, a sine on bin k, unwindowed.
    Non-harmonic energy is the sum of |X[b]|² over the bins from ⌈20·N/fs⌉ to ⌊20000·N/fs⌋ that are
    not a harmonic h·k ≤ N/2, in dB re |X[k]|²; the worst such bin beside it.
*/
struct Spectrum
{
    double nonHarmonicDb = std::numeric_limits<double>::quiet_NaN();
    double worstBinDb = std::numeric_limits<double>::quiet_NaN();
    double worstBinHz = std::numeric_limits<double>::quiet_NaN();
};

Spectrum aliasingOf (const float* x, int n, int bin, double rate);

/** The odd bin nearest f·N/fs: the run is periodic in N and every alias lands on a bin of its own. */
int aliasingBin (double hz, int n, double rate);

/**
    A frequency response from an impulse response (y for an impulse of `amplitude` at sample 0),
    N a power of two: the largest |20·log10|H|| over 20 Hz … 20 kHz (0.45·fs below 44.1 kHz), the largest
    phase deviation from a pure delay of `delay` samples over the same band (degrees), and the group
    delay (samples) at 100 Hz, 10 kHz and 20 kHz.
*/
struct Response
{
    double magnitudeDb = 0.0, phaseDegrees = 0.0;
    double delay100 = 0.0, delay10k = 0.0, delay20k = 0.0;
};

Response responseOf (const std::vector<double>& impulse, double rate, double delay);

/** Group delay of an impulse response at a frequency, samples. */
double groupDelayOf (const std::vector<double>& impulse, double hz, double rate);

/**
    The click measure for a switch (Basalt's and Halite's third difference, adapted to a clipper,
    whose steady output has corners): over [from, to), the largest amount by which |Δ³y| exceeds
    twice the largest |Δ³a| or |Δ³b| within two samples, in dB re y's RMS over the window. A corner
    (a kink of slope change s) reads between s/2 and s depending on where it falls between samples,
    so the same corner moved by a smooth change (the safety clip's, as a crossfade or a DC blocker's
    transient shifts the level it clips) stays within twice and two samples of the steady one; a
    step anywhere, or a new corner off the steady ones', does not.
*/
double clickExcessDb (const std::vector<float>& y, const std::vector<float>& a, const std::vector<float>& b, std::int64_t from, std::int64_t to);

/** Basalt's click measure: the largest third difference of x over [from, to) against x's RMS there, in dB. */
double clickCrestDb (const std::vector<float>& x, std::int64_t from, std::int64_t to);

/** 20·log10 (Σ|h| − 1): the most a filter of impulse response h (normalised to unity DC gain) lifts a signal bounded by 1 past 1, dB. */
double overshootBoundDb (const std::vector<double>& h);

/** Golden comparison: the error's energy against what the render changes (out vs its reference), dB. */
double goldenErrorDb (const std::vector<float>& out, const std::vector<float>& golden, const std::vector<float>& reference);

/** NOTES.md, Aliasing, Gate limits: dBc before the safety clip, per mode and factor index. */
double aliasingLimitDb (Mode, int factorIndex);

/** PLAN.md, Latency: the table (Linear 94 / 93 / 91, Minimum 7). */
int tabledLatency (OversamplingFilter, double rate);

/** NOTES.md, Latency: the engine delay D(M) without pads at 48 kHz (Minimum: the group delay at 100 Hz). */
double tabledEngineDelay (OversamplingFilter, int factorIndex);

const char* modeName (Mode);
const char* filterName (OversamplingFilter);
const char* factorName (int factorIndex);

} // namespace galena::measure
