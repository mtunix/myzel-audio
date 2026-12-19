#pragma once

// The gates of PLAN.md (Gates 1–7 and 12) as measurements through the real engine (and the
// processor where a gate says so), with the rows the area NOTES give them (src/dsp/player,
// stream, engine NOTES.md, Gates). Each gate returns rows with a verdict; tools/measure prints
// them, tests/GateTests.cpp checks them. Catch-free, so AgateMeasure links it too.

#include "common/testing/Gates.h"
#include "common/testing/Signals.h"

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace agate::measure
{

using myzel::testing::gates::Verdict;
using myzel::testing::gates::Row;
using myzel::testing::gates::verdictName;
using myzel::testing::gates::passed;
using myzel::testing::gates::boundsText;
using myzel::testing::gates::describe;

struct Options
{
    bool quick = false;             // the reduced grids CI runs
    int jobs = 2;                   // worker threads for the engine-only gates (processor gates run one at a time)
    std::vector<double> hostRates;  // empty: each gate's own list
    std::string corpusDir;          // empty: plugins/agate/tests/corpus
    std::string goldenDir;          // empty: plugins/agate/tests/golden
    std::string dumpDir;            // clicks writes its renders here when set
    bool updateGolden = false;      // determinism: re-record the goldens instead of comparing

    // Seams (Gate 5): which rows to render; the modulated ones are measured, not gated, in ctest.
    enum class SeamSet { all, unmodulated, modulated };
    SeamSet seamSet = SeamSet::all;

    // Streaming (Gate 6) and perf (Gate 12): the nominal row's size; 0 is the gate's own.
    int voices = 0;
    std::int64_t head = 0;
    int workers = 0;
    double seconds = 0.0;
    double stallMs = 0.0;
    int cpu = -1;                   // perf: the core the measuring thread is pinned to; -1 unpinned

    // Analysis, pitch side (Gate 9): the labelled corpus's half and where the local corpus lives.
    std::string split = "tune";     // tune or holdout; the holdout is measured once, at the end (analysis NOTES)
    std::string localCorpus;        // empty: $AGATE_CORPUS
    std::string exclusionsOut;      // rootkey: the exclusion list as TSV
    std::string listeningDir;       // rootkey: the excluded files' audio, each beside a reference tone
    bool holdoutAgain = false;      // run a holdout gate the corpus's log says was measured already; its figure is not used
};

std::vector<Row> identity (const Options&);
std::vector<Row> aliasing (const Options&);
std::vector<Row> passband (const Options&);
std::vector<Row> clicks (const Options&);
std::vector<Row> seams (const Options&);
std::vector<Row> streaming (const Options&);
std::vector<Row> determinism (const Options&);
std::vector<Row> perf (const Options&);

/** Gate 9's root-key, file-name and fine-tune rows (src/dsp/analysis/NOTES.md, Gates). */
std::vector<Row> rootKey (const Options&);
/** Gate 9's layer-order rows. */
std::vector<Row> layers (const Options&);
/** Gate 9's normalise rows: the meter on known signals and against libebur128 when present. */
std::vector<Row> loudness (const Options&);
/** Gate 9's crop rows: the step metric at both new ends. */
std::vector<Row> crop (const Options&);

/** Gate 9's slicing rows: SuperFlux on E-GMD after the lag audit. */
std::vector<Row> onsets (const Options&);
/** Gate 9's auto-loop rows: VSCO's sustained notes gated, NSynth's loop role reported. */
std::vector<Row> autoLoop (const Options&);
/** Gate 9's zone-per-note rows: sequences of 8 labelled notes. */
std::vector<Row> zonePerNote (const Options&);

/** Gate 8 (a)–(d) and Gate 4's Speed jump: Flex voices through the engine (src/dsp/flex/NOTES.md, Gates). */
std::vector<Row> flexGate (const Options&);
/** Gate 8 (e): a Flex voice's cycles, sixteen voices' note-on and worst block, the pool's memory; void above a load average of 2. */
std::vector<Row> flexCost (const Options&);

/** Every measurement on a known answer (the reference fades, an exact identity, a known spur, a known seam). */
std::vector<Row> selfTest (const Options&);

/** The goldens alone (Gate 7): each tier's window of the event script against tests/golden, or re-recorded. */
std::vector<Row> goldens (const Options&);

//==============================================================================
// The measurement primitives, shared with the self-test.

// The click measure (src/dsp/engine/NOTES.md, Click-free events), always against the steady state's RMS.
using myzel::testing::gates::clickCrestDb;

/**
    The worst spur of Gate 2 (src/dsp/player/NOTES.md, Gates): y under a Kaiser window (β 24), the
    largest bin at or below the band edge outside ±16 bins of fOut (when fOut is below Nyquist), in
    dB re `amplitude`. y's length is a power of two.
*/
double worstSpurDb (const std::vector<float>& y, double hostRate, double fOut, double amplitude = 0.5);

/** As worstSpurDb, outside [fLo, fHi] widened by 16 bins each side: a frame of a sweep, whose fundamental moves inside it. */
double worstSpurOutsideDb (const std::vector<float>& y, double hostRate, double fLo, double fHi, double amplitude = 0.5);

/** The gain of the component at fOut in y, least squares at its exact frequency, dB re `amplitude` (Gate 3). */
double fundamentalGainDb (const std::vector<float>& y, double hostRate, double fOut, double amplitude = 0.5);

/** min (20 kHz, 0.4535 · hostRate), the top of the audio band (src/dsp/player/NOTES.md, Conventions). */
double bandEdge (double hostRate);

/**
    The analysis seam metrics (src/dsp/analysis/NOTES.md, Auto-loop; the prototype's seam_metrics)
    on a looping render: m the mono output, `first` and `second` the first samples after two
    consecutive wraps, with a pass on either side. step: the worse 1 ms second-difference energy
    centred on either seam against the 99th percentile inside the pass between them (5 ms from each
    seam); jump: the worse log-spectral distance across the seams (≈ 23 ms Hann frames, −80 dB
    floor) against the 95th percentile at quarter-frame steps inside that pass. jumpValid is false
    when the pass holds fewer than four body frames (the prototype then divides by the seam itself).
*/
struct SeamMetrics
{
    double step = std::numeric_limits<double>::quiet_NaN();
    double jump = std::numeric_limits<double>::quiet_NaN();
    bool jumpValid = false;
};

SeamMetrics seamMetrics (const std::vector<double>& m, std::int64_t first, std::int64_t second, double rate);

} // namespace agate::measure
