// Gate 12, the player's rows (NOTES.md, Performance budget): cycles per output sample per voice,
// stereo, the whole player (control grid, loop with a 2000-frame crossfade, kernel). Reports only:
// the gate runs on the reference machine. Pin it for stable numbers:
// taskset -c 9 AgateTests_player "[.perf]"

#include "PlayerHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>

#if defined (__linux__)
 #include <linux/perf_event.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

using namespace agate;
using namespace agate::testing;

namespace
{
    /** User-space core cycles of this thread where perf_event_open allows it, else nanoseconds. */
    class Counter
    {
    public:
        Counter()
        {
           #if defined (__linux__)
            perf_event_attr a {};
            a.type = PERF_TYPE_HARDWARE;
            a.size = sizeof (a);
            a.config = PERF_COUNT_HW_CPU_CYCLES;
            a.exclude_kernel = 1;
            a.exclude_hv = 1;
            fd = (int) syscall (SYS_perf_event_open, &a, 0, -1, -1, 0);
           #endif
        }

        ~Counter()
        {
           #if defined (__linux__)
            if (fd >= 0)
                close (fd);
           #endif
        }

        bool cycles() const noexcept { return fd >= 0; }

        long long read() const noexcept
        {
           #if defined (__linux__)
            long long v = 0;
            if (fd >= 0 && ::read (fd, &v, sizeof (v)) == (ssize_t) sizeof (v))
                return v;
           #endif
            return std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
        }

    private:
        int fd = -1;
    };

    const TestSample& benchFile()
    {
        static const TestSample file = []
        {
            const std::int64_t n = 1 << 20;
            std::vector<float> l ((size_t) n), r ((size_t) n);
            for (std::int64_t i = 0; i < n; ++i)
            {
                l[(size_t) i] = (float) std::sin (0.37 * (double) i) * 0.3f;
                r[(size_t) i] = (float) std::sin (0.41 * (double) i) * 0.3f;
            }
            return TestSample ({ l, r }, 48000.0);
        }();
        return file;
    }

    double costPerSample (const Counter& counter, const player::KernelSet& k, Tier tier, double ratio, bool whole)
    {
        const auto& file = benchFile();
        auto region = wholeRegion (file);
        region.loop.mode = player::LoopMode::forward;
        region.loop.start = 1000;
        region.loop.end = 101000;
        region.loop.crossfade = 2000;

        constexpr int block = 256, total = 1 << 17;
        std::array<float, block> left {}, right {};
        std::array<float*, 2> out { left.data(), right.data() };
        volatile float sink = 0.0f;
        auto best = 1.0e30;
        for (int rep = 0; rep < 21; ++rep)
        {
            Voice v (k, file, region, tier, ratio, 0, whole ? 0 : player::toPos (0.3));
            const auto c0 = counter.read();
            for (int done = 0; done < total; done += block)
            {
                for (int t = 0; t < block; t += player::tickSamples)
                {
                    v.player.beginTick (ratio);
                    v.player.render (out.data(), player::tickSamples);
                    for (auto& p : out)
                        p += player::tickSamples;
                }
                out = { left.data(), right.data() };
                sink = left[3] + right[5];
            }
            best = std::min (best, (double) (counter.read() - c0) / total);
        }
        (void) sink;
        return best;
    }
}

TEST_CASE ("Perf: the player per tier and ratio, stereo", "[.perf]")
{
    const juce::ScopedNoDenormals noDenormals;
    const Counter counter;
    const auto unit = counter.cycles() ? "cycles" : "ns";
    std::printf ("\nPlayer cost, %s per output sample, stereo, whole player, a loop with a 2000-frame crossfade (min of 21 x 131072 samples):\n", unit);
    printLoadAverage();

    struct Budget
    {
        double copy, low, two, four;
    };
    const std::array<Budget, 4> budget { { { 30, 40, 40, 40 }, { 30, 60, 160, 280 }, { 30, 60, 400, 750 }, { -1, -1, -1, -1 } } };

    for (const auto host : { 48000.0, 44100.0, 96000.0 })
    {
        const auto& k = kernelsFor (host);
        std::printf ("host %.1f kHz (file 48 kHz)        copy     r 0.5   r 1 frac     r 2      r 4\n", host / 1000.0);
        for (const auto tier : allTiers)
        {
            const auto copy = costPerSample (counter, k, tier, 1.0, true);
            const auto half = costPerSample (counter, k, tier, 0.5, false);
            const auto one = costPerSample (counter, k, tier, 1.0, false);
            const auto two = costPerSample (counter, k, tier, 2.0, false);
            const auto four = costPerSample (counter, k, tier, 4.0, false);
            std::printf ("  %-8s                       %7.1f  %7.1f  %7.1f  %7.1f  %7.1f\n", tierName (tier), copy, half, one, two, four);
            if (juce::exactlyEqual (host, 48000.0) && budget[(size_t) tier].copy > 0.0)
                std::printf ("    budget (reference machine)    %7.0f  %7.0f  %7.0f  %7.0f  %7.0f\n", budget[(size_t) tier].copy,
                             budget[(size_t) tier].low, budget[(size_t) tier].low, budget[(size_t) tier].two, budget[(size_t) tier].four);
        }
    }

    std::printf ("Just above rx, Standard (budget: 44.1 kHz host <= 140, 48 kHz host r 1.09 <= 90):\n");
    for (const auto host : { 44100.0, 48000.0 })
        for (const double r : { 1.02, 1.09 })
            std::printf ("  host %.1f kHz r %.2f: %7.1f %s (path: %s)\n", host / 1000.0, r, costPerSample (counter, kernelsFor (host), Tier::standard, r, false), unit,
                         r > kernelsFor (host).switchRatio() ? "scaled" : "2x");
    SUCCEED();
}
