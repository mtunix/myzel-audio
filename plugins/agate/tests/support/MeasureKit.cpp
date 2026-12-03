#include "support/MeasureKit.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <stdexcept>
#include <thread>

#if defined(__linux__)
 #include <linux/perf_event.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

#if defined(__unix__) || defined(__APPLE__)
 #include <cstdlib>
 #include <ctime>
#endif

namespace agate::measure
{

const char* verdictName (Verdict v)
{
    switch (v)
    {
        case Verdict::pass: return "pass";
        case Verdict::fail: return "FAIL";
        case Verdict::reported: return "reported";
        case Verdict::notBuilt: return "not built";
    }
    return "?";
}

bool passed (const std::vector<Row>& rows)
{
    return std::none_of (rows.begin(), rows.end(), [] (const Row& r) { return r.verdict == Verdict::fail; });
}

std::string boundsText (const Row& r)
{
    const auto lowSet = std::isfinite (r.low), highSet = std::isfinite (r.high);
    if (r.verdict == Verdict::reported || r.verdict == Verdict::notBuilt || (! lowSet && ! highSet))
        return "";
    if (lowSet && highSet)
        return juce::exactlyEqual (r.low, r.high) ? kit::format ("= %.6g", r.low) : kit::format ("[%.6g, %.6g]", r.low, r.high);
    return lowSet ? kit::format (">= %.6g", r.low) : kit::format ("<= %.6g", r.high);
}

std::string describe (const Row& r)
{
    auto text = kit::format ("%s | %s | %s: %.6g %s", r.gate.c_str(), r.group.c_str(), r.item.c_str(), r.measured, r.unit.c_str());
    if (std::isfinite (r.target))
        text += kit::format (" (target %.6g)", r.target);
    if (const auto b = boundsText (r); ! b.empty())
        text += " " + b;
    text += std::string (" ") + verdictName (r.verdict);
    if (! r.note.empty())
        text += "; " + r.note;
    return text;
}

namespace kit
{

std::vector<Row> runJobs (const std::vector<Job>& jobs, int threads)
{
    std::vector<std::vector<Row>> results (jobs.size());
    std::atomic<size_t> next { 0 };
    const auto work = [&]
    {
        for (auto i = next++; i < jobs.size(); i = next++)
        {
            try
            {
                results[i] = jobs[i]();
            }
            catch (const std::exception& e)
            {
                results[i] = { gated ("error", "error", e.what(), std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0, 0.0, "") };
            }
        }
    };

    std::vector<std::thread> pool;
    for (int t = 1; t < std::min<int> (threads, (int) jobs.size()); ++t)
        pool.emplace_back (work);
    work();
    for (auto& t : pool)
        t.join();

    std::vector<Row> rows;
    for (auto& r : results)
        rows.insert (rows.end(), std::make_move_iterator (r.begin()), std::make_move_iterator (r.end()));
    return rows;
}

std::string format (const char* text, ...)
{
    char buffer[1024];
    va_list args;
    va_start (args, text);
    std::vsnprintf (buffer, sizeof (buffer), text, args);
    va_end (args);
    return buffer;
}

Row gated (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, double low, double high,
           const std::string& unit, const std::string& note)
{
    Row r { gate, group, item, measured, target, low, high, unit, Verdict::fail, note };
    if (! std::isnan (measured) && measured >= low && measured <= high)
        r.verdict = Verdict::pass;
    return r;
}

Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, const std::string& unit,
              const std::string& note)
{
    Row r;
    r.gate = gate;
    r.group = group;
    r.item = item;
    r.measured = measured;
    r.unit = unit;
    r.note = note;
    return r;
}

Row notBuilt (const std::string& gate, const std::string& group, const std::string& item, const std::string& note)
{
    auto r = reported (gate, group, item, std::numeric_limits<double>::quiet_NaN(), "", note);
    r.verdict = Verdict::notBuilt;
    return r;
}

double percentile (std::vector<double> v, double p)
{
    if (v.empty())
        return std::numeric_limits<double>::quiet_NaN();
    std::sort (v.begin(), v.end());
    const auto rank = std::clamp (p, 0.0, 100.0) / 100.0 * (double) (v.size() - 1);
    const auto lo = (size_t) std::floor (rank);
    const auto hi = std::min (lo + 1, v.size() - 1);
    return v[lo] + (rank - (double) lo) * (v[hi] - v[lo]);
}

std::vector<double> ratesOr (const Options& o, std::vector<double> own)
{
    return o.hostRates.empty() ? own : o.hostRates;
}

std::string corpusDir (const Options& o)
{
    if (! o.corpusDir.empty())
        return o.corpusDir;
    return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getFullPathName().toStdString();
}

std::string goldenDir (const Options& o)
{
    if (! o.goldenDir.empty())
        return o.goldenDir;
    return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("golden").getFullPathName().toStdString();
}

std::string rateName (double rate)
{
    return format ("%gk", rate / 1000.0);
}

double loadAverage()
{
#if defined(__unix__) || defined(__APPLE__)
    double load[1] {};
    if (getloadavg (load, 1) == 1)
        return load[0];
#endif
    return std::numeric_limits<double>::quiet_NaN();
}

CycleCounter::CycleCounter()
{
#if defined(__linux__)
    perf_event_attr a {};
    a.type = PERF_TYPE_HARDWARE;
    a.size = sizeof (a);
    a.config = PERF_COUNT_HW_CPU_CYCLES;
    a.exclude_kernel = 1;
    a.exclude_hv = 1;
    fd = (int) syscall (SYS_perf_event_open, &a, 0, -1, -1, 0);
#endif
}

CycleCounter::~CycleCounter()
{
#if defined(__linux__)
    if (fd >= 0)
        close (fd);
#endif
}

long long CycleCounter::read() const noexcept
{
#if defined(__linux__)
    long long v = 0;
    if (fd >= 0 && ::read (fd, &v, sizeof (v)) == (ssize_t) sizeof (v))
        return v;
#endif
    return std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

double threadCpuSeconds()
{
#if defined(__unix__) || defined(__APPLE__)
    timespec t {};
    if (clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t) == 0)
        return (double) t.tv_sec + 1.0e-9 * (double) t.tv_nsec;
#endif
    return std::numeric_limits<double>::quiet_NaN();
}

double processCpuSeconds()
{
#if defined(__unix__) || defined(__APPLE__)
    timespec t {};
    if (clock_gettime (CLOCK_PROCESS_CPUTIME_ID, &t) == 0)
        return (double) t.tv_sec + 1.0e-9 * (double) t.tv_nsec;
#endif
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace kit
} // namespace agate::measure
