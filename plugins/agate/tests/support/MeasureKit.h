#pragma once

// What the gate files share: rows, the job runner, small statistics, the cycle counter. Internal to support/.

#include "support/Measure.h"

#include <cmath>
#include <string>
#include <vector>

namespace agate::measure::kit
{

using myzel::testing::gates::Job;
using myzel::testing::gates::runJobs;
using myzel::testing::gates::format;
using myzel::testing::gates::gated;
using myzel::testing::gates::reported;
using myzel::testing::gates::percentile;
using myzel::testing::gates::loadAverage;

/** A row whose subject is not in this build yet (a later milestone). */
Row notBuilt (const std::string& gate, const std::string& group, const std::string& item, const std::string& note);

inline double toDb (double amplitude) { return 20.0 * std::log10 (std::abs (amplitude) + 1.0e-300); }

/** The host rates a gate runs: the options' when given, else the gate's own. */
std::vector<double> ratesOr (const Options&, std::vector<double> own);

std::string corpusDir (const Options&);
std::string goldenDir (const Options&);

/** "44.1k", "48k", "96k". */
std::string rateName (double rate);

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
