#pragma once

// What the gate files share: rows, the job runner, small statistics, the cycle counter. Internal to support/.

#include "support/Measure.h"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace agate::measure::kit
{

using Job = std::function<std::vector<Row>()>;

/** Runs the jobs on `threads` threads and returns their rows in job order; a job that throws gives a failing row. */
std::vector<Row> runJobs (const std::vector<Job>&, int threads);

std::string format (const char* text, ...)
#if defined(__GNUC__)
    __attribute__ ((format (printf, 1, 2)))
#endif
    ;

Row gated (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, double low, double high,
           const std::string& unit, const std::string& note = {});
Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, const std::string& unit,
              const std::string& note = {});
Row notBuilt (const std::string& gate, const std::string& group, const std::string& item, const std::string& note);

/** The p-th percentile (0 … 100) of a copy of v, linear between ranks (numpy's default); NaN if empty. */
double percentile (std::vector<double> v, double p);

inline double toDb (double amplitude) { return 20.0 * std::log10 (std::abs (amplitude) + 1.0e-300); }

/** The host rates a gate runs: the options' when given, else the gate's own. */
std::vector<double> ratesOr (const Options&, std::vector<double> own);

std::string corpusDir (const Options&);
std::string goldenDir (const Options&);

/** "44.1k", "48k", "96k". */
std::string rateName (double rate);

/** The 1-minute load average, NaN where unknown. */
double loadAverage();

/**
    User-space core cycles of the calling thread (perf_event_open where Linux grants it), else
    nanoseconds; `cycles()` says which.
*/
class CycleCounter
{
public:
    CycleCounter();
    ~CycleCounter();
    CycleCounter (const CycleCounter&) = delete;
    CycleCounter& operator= (const CycleCounter&) = delete;

    bool cycles() const noexcept { return fd >= 0; }
    long long read() const noexcept;

private:
    int fd = -1;
};

/** CPU seconds the calling thread and the whole process have used. */
double threadCpuSeconds();
double processCpuSeconds();

} // namespace agate::measure::kit
