// Tap and Switch on two threads at once, as a host runs them (dsp/NOTES.md, The ring).

#include "support/Rig.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <sstream>
#include <thread>

using namespace calcite;
using namespace calcite::testing;
using Set = juce::AudioChannelSet;

TEST_CASE ("Handover: a frame rewritten while Switch reads it is the old one, the new one or silence, never a mix", "[handover][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    // Both sides loop over the same few positions, so Tap rewrites each frame while Switch reads it.
    constexpr int loop = 64;
    Pair pair (Set::stereo(), Set::stereo(), 48000.0, loop);
    pair.listenUnmatched();

    // Each pass writes other values; right is minus left, so a frame of two passes shows.
    const auto valueAt = [] (std::int64_t pass, int position) { return (float) ((pass % 65536) * loop + position + 1); };
    const auto tapPass = [&] (std::int64_t pass)
    {
        juce::AudioBuffer<float> b (2, loop);
        for (int i = 0; i < loop; ++i)
        {
            b.setSample (0, i, valueAt (pass, i));
            b.setSample (1, i, -valueAt (pass, i));
        }
        processAt (pair.tap, pair.tapHead, b, 0);
    };

    // Settle the crossfade and the gains, so Switch's output is the frame as read.
    for (int pass = 0; pass < 48000 / loop; ++pass)
    {
        tapPass (pass);
        juce::AudioBuffer<float> b (2, loop);
        b.clear();
        processAt (pair.sw, pair.switchHead, b, 0);
    }

    std::atomic<bool> stop { false };
    std::thread tap ([&]
    {
        for (std::int64_t pass = 48000 / loop; ! stop.load (std::memory_order_relaxed); ++pass)
            tapPass (pass);
    });

    // Torn: left and right from different passes. Misplaced: one whole frame from another position.
    std::int64_t frames = 0, silent = 0, torn = 0, misplaced = 0;
    std::ostringstream firstWrong;
    const auto passOf = [] (float v) { return ((std::int64_t) std::abs (v) - 1) / loop; };
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (1500);
    while (std::chrono::steady_clock::now() < end)
    {
        juce::AudioBuffer<float> b (2, loop);
        b.clear();
        processAt (pair.sw, pair.switchHead, b, 0);
        for (int i = 0; i < loop; ++i, ++frames)
        {
            const auto l = b.getSample (0, i), r = b.getSample (1, i);
            if (juce::exactlyEqual (l, 0.0f) && juce::exactlyEqual (r, 0.0f))
            {
                ++silent;
                continue;
            }

            const auto isTorn = ! juce::exactlyEqual (r, -l);
            if (! isTorn && ((std::int64_t) l - 1) % loop == i)
                continue;

            ++(isTorn ? torn : misplaced);
            if (torn + misplaced <= 5)
                firstWrong << "\n  frame " << i << ": left " << l << " (pass " << passOf (l) << "), right " << r
                           << " (pass " << passOf (r) << ")";
        }
    }
    stop = true;
    tap.join();

    INFO (frames << " frames read, " << silent << " silent, " << torn << " torn, " << misplaced << " misplaced" << firstWrong.str());
    CHECK (torn == 0);
    CHECK (misplaced == 0);
    CHECK (frames - silent > frames / 2);
}
