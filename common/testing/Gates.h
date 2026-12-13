#pragma once

// The gate-row kit of the measurement tools (common/DESIGN.md, Tests and tools): a plugin's gates
// return rows with a verdict, its <Name>Measure prints them through runMeasureTool and its
// GateTests check them through GateChecks.h. JUCE-free and Catch-free, so a tool links it too
// (MyzelGates, compiled into each executable that links it).

#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace myzel::testing::gates
{

enum class Verdict
{
    pass,
    fail,
    reported,   // measured and shown, not gated
    notGated    // a gated row set aside: its subject is not built yet, nothing specifies it, or the machine was loaded; the note says which
};

const char* verdictName (Verdict);

struct Row
{
    std::string gate;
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

/** A gated row: it passes when low <= measured <= high. NaN fails; an infinity compares as a number, so it passes against an open side. */
Row gated (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, double low, double high,
           const std::string& unit, const std::string& note = {});

/** A gated row that holds when `measured` is at most `limit`. */
Row atMost (const std::string& gate, const std::string& group, const std::string& item, double measured, double limit, const std::string& unit,
            const std::string& note = {});

/** A row measured and shown, not gated; with or without a target beside it. */
Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, const std::string& unit,
              const std::string& note = {});
Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, const std::string& unit,
              const std::string& note = {});

/** A row set aside, nothing measured; `note` says why ("not built: M2", "not specified: …"). */
Row notGated (const std::string& gate, const std::string& group, const std::string& item, const std::string& note);

/** True when no gated row failed. */
bool passed (const std::vector<Row>&);

/** The bounds of a gated row as text: "[-0.05, 0.05]", "<= -60", ">= -3", "= 0"; empty for any other row. */
std::string boundsText (const Row&);

/** One line: gate, group, item, measured against target and bounds, verdict, note. */
std::string describe (const Row&);

/**
    The gated row closest to its bounds, or furthest past them if one fails; null if none is gated.
    Two-sided bounds count in half-widths, a dB limit in dB, any other limit as a fraction of itself;
    an exact check that holds (a count of 0, an equality) is never the closest.
*/
const Row* worstRow (const std::vector<Row>&);

std::string format (const char* text, ...)
#if defined(__GNUC__)
    __attribute__ ((format (printf, 1, 2)))
#endif
    ;

using Job = std::function<std::vector<Row>()>;

/** Runs the jobs on `threads` threads and returns their rows in job order; a job that throws gives a failing row. */
std::vector<Row> runJobs (const std::vector<Job>&, int threads);

/** The p-th percentile (0 … 100) of a copy of v, linear between ranks (numpy's default); NaN if empty. */
double percentile (std::vector<double> v, double p);

/** The 1-minute load average; NaN where the platform has none. */
double loadAverage();

//==============================================================================
/**
    What a plugin's <Name>Measure brings to runMeasureTool: its gates and the options of its own.
    The tool takes GATE... [options]; it handles the gate names, `all`, --tsv FILE, --all-rows and
    --help itself, and hands every other argument to `option`.
*/
struct MeasureTool
{
    std::string name;                           // "GalenaMeasure": the report's title
    std::string usage;                          // printed by --help and after a usage error
    std::vector<std::string> gates;             // the names a GATE argument may take
    std::vector<std::string> all;               // what `all` runs

    /** The rows of one gate, with the options parsed so far. */
    std::function<std::vector<Row> (const std::string& gate)> run;

    /**
        Takes an option: returns false if it does not know it. `value()` reads the option's value
        (it fails the tool with "missing value" when there is none); throw UsageError for a bad one.
    */
    std::function<bool (const std::string& option, const std::function<std::string()>& value)> option;

    /** The line under the report's title, once the options are parsed. */
    std::function<std::string()> header;

    /** Columns the TSV adds after `gate` (name, value), once the options are parsed. */
    std::function<std::vector<std::pair<std::string, std::string>>()> tsvColumns;
};

struct UsageError
{
    std::string message;
};

/** The tool's main: parses, runs each gate, prints the tables and the summary. 0 when every gated row passes, 1 when one fails, 2 on a usage error or a gate that throws. */
int runMeasureTool (const MeasureTool&, int argc, char** argv);

} // namespace myzel::testing::gates
