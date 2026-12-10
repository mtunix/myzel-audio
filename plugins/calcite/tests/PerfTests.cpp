// The cost on the audio thread (PLAN.md, Performance budget). Hidden: run with "[.perf]" on a quiet machine.

#include "support/Rig.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>

using namespace calcite;
using namespace calcite::testing;

TEST_CASE ("Perf: Tap and Switch at 48 kHz, stereo, 512-sample blocks", "[.perf]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo(), 48000.0, 512);
    setParam (pair.sw.getState(), params::listen, 0.0f);

    constexpr int blocks = 48000 * 60 / 512;
    auto ref = noise (2, 512, 1u), mix = noise (2, 512, 2u);
    double tapSeconds = 0, switchSeconds = 0;

    for (const auto listen : { 0.0f, 1.0f })
    {
        setParam (pair.sw.getState(), params::listen, listen);
        tapSeconds = switchSeconds = 0;
        for (int b = 0; b < blocks; ++b)
        {
            const auto pos = (std::int64_t) b * 512;
            auto r = ref, m = mix;
            const auto t0 = std::chrono::steady_clock::now();
            processAt (pair.tap, pair.tapHead, r, pos);
            const auto t1 = std::chrono::steady_clock::now();
            processAt (pair.sw, pair.switchHead, m, pos);
            const auto t2 = std::chrono::steady_clock::now();
            tapSeconds += std::chrono::duration<double> (t1 - t0).count();
            switchSeconds += std::chrono::duration<double> (t2 - t1).count();
        }
        WARN ("Listen " << (listen > 0.5f ? "Reference" : "Mix") << ": Tap " << 100.0 * tapSeconds / 60.0 << " % of a core, Switch "
                        << 100.0 * switchSeconds / 60.0 << " %");
    }
}
