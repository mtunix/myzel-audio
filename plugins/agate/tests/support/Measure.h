#pragma once

// The gates of PLAN.md (Gates 1–7 and 12) as measurements through the real engine (and the
// processor where a gate says so), with the rows the area NOTES give them (src/dsp/player,
// stream, engine NOTES.md, Gates). Each gate returns rows with a verdict; tools/measure prints
// them, tests/GateTests.cpp checks them. Catch-free, so AgateMeasure links it too.

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace agate::measure
{

enum class Verdict
{
    pass,
    fail,
    reported,       // measured and shown, not gated
    notBuilt        // the row's subject is not in this build yet (a later milestone)
};

const char* verdictName (Verdict);

struct Row
{
    std::string gate;   // identity, aliasing, passband, clicks, seams, stream, determinism, perf, selftest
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

/** The bounds as text: "[-0.05, 0.05]", "<= -60", ">= -3", "= 0". */
std::string boundsText (const Row&);

/** One line: gate, group, item, measured against target and bounds, verdict, note. */
std::string describe (const Row&);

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
};

std::vector<Row> identity (const Options&);
std::vector<Row> aliasing (const Options&);
std::vector<Row> passband (const Options&);
std::vector<Row> clicks (const Options&);
std::vector<Row> seams (const Options&);
std::vector<Row> streaming (const Options&);
std::vector<Row> determinism (const Options&);
std::vector<Row> perf (const Options&);

/** Every measurement on a known answer (the reference fades, an exact identity, a known spur, a known seam). */
std::vector<Row> selfTest (const Options&);

/** The goldens alone (Gate 7): each tier's window of the event script against tests/golden, or re-recorded. */
std::vector<Row> goldens (const Options&);

//==============================================================================
// The measurement primitives, shared with the self-test.

/**
    The family's click measure (src/dsp/engine/NOTES.md, Click-free events): the largest third
    difference of x over [from, to) against `rms`, in dB.
*/
double clickCrestDb (const std::vector<float>& x, std::int64_t from, std::int64_t to, double rms);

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
