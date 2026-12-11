// Learn's measurement (PLAN.md, Controls; src/dsp/feed/NOTES.md, Learn): the raw input's sample
// peak, the louder channel, since the last reset, read lock-free from any thread.

#include "support/ChainHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <atomic>
#include <limits>
#include <thread>

using namespace galena;
using namespace galena::testing;
using Catch::Matchers::WithinAbs;

TEST_CASE ("Processor: Learn's peak is the raw input's, the louder channel, since the last reset", "[processor][learn]")
{
    // PLAN.md, Controls (Learn): before Input, a running maximum; a reset waits for the next block.
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& main : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
    {
        INFO (main.getDescription());
        GalenaProcessor p;
        REQUIRE (p.setBusesLayout (layout (main, main)));
        setParam (p, params::input, -12.0f);
        setParam (p, params::ceiling, -6.0f);
        p.prepareToPlay (48000.0, 512);
        const auto channels = main.size();
        CHECK (juce::exactlyEqual (p.learnPeak(), 0.0f));

        const auto quiet = scaled (noise (channels, 512, 3u), 0.1f);
        run (p, quiet, { 512 });
        CHECK (juce::exactlyEqual (p.learnPeak(), peakOf (quiet)));

        // A burst in the last channel, louder than the first's.
        auto burst = quiet;
        burst.setSample (0, 100, -0.5f);
        burst.setSample (channels - 1, 300, 0.7f);
        run (p, burst, { 512 });
        CHECK (juce::exactlyEqual (p.learnPeak(), 0.7f));
        run (p, quiet, { 128 });
        CHECK (juce::exactlyEqual (p.learnPeak(), 0.7f));
        REQUIRE (params::inputForPeak (p.learnPeak()).has_value());
        CHECK_THAT (*params::inputForPeak (p.learnPeak()), WithinAbs (3.0, 1.0e-5));     // −3.098 dBFS, rounded down

        // A reset reads 0 until the audio thread has carried it out, then only what came since.
        p.resetLearnPeak();
        CHECK (juce::exactlyEqual (p.learnPeak(), 0.0f));
        juce::AudioBuffer<float> silence (channels, 512);
        silence.clear();
        run (p, silence, { 512 });
        CHECK (juce::exactlyEqual (p.learnPeak(), 0.0f));
        CHECK_FALSE (params::inputForPeak (p.learnPeak()).has_value());
        run (p, quiet, { 100 });
        CHECK (juce::exactlyEqual (p.learnPeak(), peakOf (quiet)));

        // NaN counts for nothing; infinity as the chain's largest input.
        auto broken = silence;
        broken.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
        run (p, broken, { 512 });
        CHECK (juce::exactlyEqual (p.learnPeak(), peakOf (quiet)));
        broken.setSample (0, 20, -std::numeric_limits<float>::infinity());
        run (p, broken, { 512 });
        CHECK (juce::exactlyEqual (p.learnPeak(), dsp::GalenaChain::maxInput));

        // Bypass and Input change nothing: Learn reads the raw input.
        p.resetLearnPeak();
        setParam (p, params::bypass, 1.0f);
        setParam (p, params::input, 20.0f);
        run (p, quiet, { 512 });
        CHECK (juce::exactlyEqual (p.learnPeak(), peakOf (quiet)));
    }
}

TEST_CASE ("Learn: a reset asked on one thread never reads a peak from before it", "[learn]")
{
    // The audio thread runs loud blocks, then quiet ones; a reset asked once only quiet blocks start
    // must read 0 or the quiet peak, never the loud one, however the two threads interleave.
    dsp::LearnPeak learn;
    std::array<float, 64> loudBlock {}, quietBlock {};
    loudBlock.fill (0.9f);
    quietBlock.fill (0.1f);
    std::atomic<bool> loud { true }, stop { false };
    std::atomic<std::uint32_t> blocks { 0 };

    std::thread audio ([&]
    {
        while (! stop.load())
        {
            const float* channels[1] { loud.load() ? loudBlock.data() : quietBlock.data() };
            learn.measure (channels, 1, (int) loudBlock.size());
            blocks.fetch_add (1);
        }
    });

    const auto waitBlocks = [&] (std::uint32_t count)
    {
        // The block that ends count blocks after this read started after it.
        const auto from = blocks.load();
        while (blocks.load() - from < count)
            std::this_thread::yield();
    };

    auto stale = 0, served = 0;
    for (int round = 0; round < 2000; ++round)
    {
        loud.store (true);
        waitBlocks (2);
        loud.store (false);
        waitBlocks (2);
        learn.requestReset();
        for (int i = 0; i < 200; ++i)
        {
            const auto peak = learn.peak();
            stale += peak > 0.1f ? 1 : 0;
            served += peak > 0.0f ? 1 : 0;
        }
    }
    stop.store (true);
    audio.join();

    INFO (served << " reads after the reset was served");
    CHECK (stale == 0);
    CHECK (served > 0);
}
