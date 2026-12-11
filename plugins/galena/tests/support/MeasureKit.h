#pragma once

// What the gate files share: rows, the job runner, the grids, small statistics. Internal to support/.

#include "support/Measure.h"
#include "support/Signals.h"

#include <functional>
#include <string>
#include <vector>

namespace galena::measure::kit
{

using Job = std::function<std::vector<Row>()>;

/** Runs the jobs on `threads` threads and returns their rows in job order; a job that throws gives a failing row. */
std::vector<Row> runJobs (const std::vector<Job>&, int threads);

std::string format (const char* text, ...)
#if defined(__GNUC__)
    __attribute__ ((format (printf, 1, 2)))
#endif
    ;

Row gated (const std::string& gate, const std::string& group, const std::string& item, double measured, double target,
           double low, double high, const std::string& unit, const std::string& note = {});
Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, double target,
              const std::string& unit, const std::string& note = {});

/** A gated row that holds when `measured` is at most `limit`. */
Row atMost (const std::string& gate, const std::string& group, const std::string& item, double measured, double limit,
            const std::string& unit, const std::string& note = {});

/** The 1-minute load average; NaN where the platform has none. */
double loadAverage();

/** The rates a gate runs: o.rates, else 48 kHz quick and `full` otherwise. */
std::vector<double> ratesFor (const Options&, const std::vector<double>& full = { 44100.0, 48000.0, 96000.0 }, const std::vector<double>& quick = { 48000.0 });
std::vector<OversamplingFilter> filtersFor (const Options&);
std::vector<Mode> modesFor (const Options&);

/** Every factor index the rate allows (the cap, Settled 27), or o.factors among them, else `quick` among them when o.quick. */
std::vector<int> factorsFor (const Options&, double rate, const std::vector<int>& quick = { 0, 1, 2, 4 });

std::string rateName (double rate);

/** A 32-bit float WAV file of `audio` at `rate`; throws if it cannot be written. */
void writeWav (const std::string& path, const Channels& audio, double rate);

/** dB of an amplitude ratio, −400 for 0. */
double db (double ratio);

} // namespace galena::measure::kit
