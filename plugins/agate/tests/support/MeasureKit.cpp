#include "support/MeasureKit.h"

#include <juce_core/juce_core.h>

#include <chrono>

#if defined(__linux__)
 #include <linux/perf_event.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

#if defined(__unix__) || defined(__APPLE__)
 #include <cstdlib>
 #include <ctime>
#endif

namespace agate::measure::kit
{

Row notBuilt (const std::string& gate, const std::string& group, const std::string& item, const std::string& note)
{
    return myzel::testing::gates::notGated (gate, group, item, "not built: " + note);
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

} // namespace agate::measure::kit
