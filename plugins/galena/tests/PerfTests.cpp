// CPU per factor, filter, mode and Delta (PLAN.md, Performance budget): hidden, run by hand with
// GalenaTests "[.perf]"; note the load average beside the figures.

#include "support/ChainHelpers.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdio>
#include <fstream>

using namespace galena;
using namespace galena::testing;

namespace
{
    std::string loadAverage()
    {
        std::ifstream file ("/proc/loadavg");
        std::string one, five, fifteen;
        file >> one >> five >> fifteen;
        return one + " " + five + " " + fifteen;
    }

    /** % of one core: 10 s of stereo noise peaking 6 dB over a −6 dBFS Ceiling, 512-sample blocks, the best of three runs. */
    double percentOfCore (int factor, OversamplingFilter filter, int mode, bool delta)
    {
        constexpr double rate = 48000.0;
        constexpr int block = 512, seconds = 10;
        GalenaProcessor p;
        setParam (p, params::mode, (float) mode);
        setParam (p, params::ceiling, -6.0f);
        setParam (p, params::delta, delta ? 1.0f : 0.0f);
        p.getOversampling().setLive (factor);
        p.getOversampling().setFilter (filter);
        p.prepareToPlay (rate, block);

        const auto source = noise (2, block * 64, 77u);
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;
        const auto blocks = (int) (rate * seconds / block);

        const auto pass = [&] (int count)
        {
            const auto start = std::chrono::steady_clock::now();
            for (int b = 0; b < count; ++b)
            {
                for (int ch = 0; ch < 2; ++ch)
                    buffer.copyFrom (ch, 0, source, ch, (b % 64) * block, block);
                p.processBlock (buffer, midi);
            }
            return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        };

        pass (200);
        auto best = 1.0e9;
        for (int run = 0; run < 3; ++run)
            best = std::min (best, pass (blocks));
        return 100.0 * best / seconds;
    }
}

TEST_CASE ("Perf: % of one core at 48 kHz stereo, 512-sample blocks", "[.perf]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    std::printf ("load average before: %s\n", loadAverage().c_str());
    std::printf ("%-8s %-6s %-6s %8s %8s %8s %8s %8s %8s\n", "filter", "mode", "delta", "Off", "2x", "4x", "8x", "16x", "32x");

    for (const auto filter : { OversamplingFilter::linear, OversamplingFilter::minimum })
        for (const auto mode : { 0, 3 })
            for (const auto delta : { false, true })
            {
                std::printf ("%-8s %-6s %-6s", filterName (filter), modeName (mode), delta ? "on" : "off");
                for (int factor = 0; factor < numOversamplingFactors; ++factor)
                {
                    const auto figure = percentOfCore (factor, filter, mode, delta);
                    std::printf (" %7.2f%%", figure);
                    std::fflush (stdout);

                    // The budget with the Ceiling still (PLAN.md, Settled 40, 68): Linear, Warm, Delta off: Live 4× ≤ 1.3 %, 16× ≤ 3.7 %.
                    if (filter == OversamplingFilter::linear && mode == 3 && ! delta && factor == 2)
                        CHECK (figure <= 1.3);
                    if (filter == OversamplingFilter::linear && mode == 3 && ! delta && factor == 4)
                        CHECK (figure <= 3.7);
                }
                std::printf ("\n");
            }

    std::printf ("load average after: %s\n", loadAverage().c_str());
}
