#include "support/MeasureKit.h"

#include <juce_core/juce_core.h>

#include <chrono>
#include <utility>

#if defined(__linux__)
 #include <dirent.h>
 #include <fstream>
 #include <linux/perf_event.h>
 #include <sstream>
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

#if defined(__linux__)
namespace
{
    // A hardware event counts on the core type it was opened for: on a hybrid CPU one per type
    // (the PMU's type in the config's upper half), else one plain.
    std::vector<unsigned long long> corePmus()
    {
        std::vector<unsigned long long> pmus;
        for (const auto* name : { "cpu_core", "cpu_atom" })
        {
            std::ifstream in (std::string ("/sys/bus/event_source/devices/") + name + "/type");
            unsigned long long type = 0;
            if (in >> type)
                pmus.push_back (type);
        }
        if (pmus.empty())
            pmus.push_back (0);
        return pmus;
    }

    std::vector<int> openUserCounters (int tid, unsigned long long event)
    {
        std::vector<int> fds;
        for (const auto pmu : corePmus())
        {
            perf_event_attr a {};
            a.type = PERF_TYPE_HARDWARE;
            a.size = sizeof (a);
            a.config = (pmu << 32) | event;
            a.exclude_kernel = 1;
            a.exclude_hv = 1;
            const auto fd = (int) syscall (SYS_perf_event_open, &a, tid, -1, -1, 0);
            if (fd < 0)
            {
                for (const auto open : fds)
                    close (open);
                return {};
            }
            fds.push_back (fd);
        }
        return fds;
    }

    std::string taskFile (int tid, const char* name)
    {
        std::ifstream in ("/proc/self/task/" + std::to_string (tid) + "/" + name);
        std::stringstream s;
        s << in.rdbuf();
        return s.str();
    }

    // utime is the 14th field of stat, the 12th after the ")" that closes the name.
    double userSeconds (int tid)
    {
        const auto stat = taskFile (tid, "stat");
        const auto nameEnd = stat.rfind (')');
        if (nameEnd == std::string::npos)
            return 0.0;
        std::istringstream fields (stat.substr (nameEnd + 2));
        std::string field;
        for (int i = 0; i < 12 && fields >> field; ++i)
        {
        }
        return std::strtod (field.c_str(), nullptr) / (double) sysconf (_SC_CLK_TCK);
    }

    double readCounter (int fd)
    {
        long long v = 0;
        return ::read (fd, &v, sizeof (v)) == (ssize_t) sizeof (v) ? (double) v : 0.0;
    }

    double readCounters (const std::vector<int>& fds)
    {
        double sum = 0.0;
        for (const auto fd : fds)
            sum += readCounter (fd);
        return sum;
    }
} // namespace
#endif

OtherThreadCounters::OtherThreadCounters()
{
#if defined(__linux__)
    const auto self = (int) syscall (SYS_gettid);
    if (auto* dir = opendir ("/proc/self/task"))
    {
        while (auto* e = readdir (dir))
        {
            const auto tid = std::atoi (e->d_name);
            if (tid <= 0 || tid == self)
                continue;
            Counted c { tid, openUserCounters (tid, PERF_COUNT_HW_INSTRUCTIONS), openUserCounters (tid, PERF_COUNT_HW_CPU_CYCLES), userSeconds (tid) };
            if (c.instructions.empty() || c.cycles.empty())
            {
                for (const auto fd : c.instructions)
                    close (fd);
                for (const auto fd : c.cycles)
                    close (fd);
                continue;
            }
            threads.push_back (std::move (c));
        }
        closedir (dir);
    }
#endif
}

OtherThreadCounters::~OtherThreadCounters()
{
#if defined(__linux__)
    for (const auto& c : threads)
    {
        for (const auto fd : c.instructions)
            close (fd);
        for (const auto fd : c.cycles)
            close (fd);
    }
#endif
}

OtherThreadCounters::Totals OtherThreadCounters::read() const
{
    Totals t;
#if defined(__linux__)
    for (const auto& c : threads)
    {
        t.instructions += readCounters (c.instructions);
        t.cycles += readCounters (c.cycles);
        if (c.cycles.size() > 1)
            t.efficiencyCycles += readCounter (c.cycles[1]);
        t.userSeconds += userSeconds (c.tid) - c.user0;
    }
    t.threads = (int) threads.size();
#endif
    return t;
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
