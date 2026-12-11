// The audio thread allocates nothing: every operator new on the calling thread is counted while
// processBlock runs (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "support/ProcessorHelpers.h"

#include <catch2/catch_test_macros.hpp>

#include <random>

using namespace galena;
using namespace galena::testing;

TEST_CASE ("Allocation: processBlock allocates nothing while every parameter is automated", "[processor][realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& main : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
    {
        GalenaProcessor p;
        REQUIRE (p.setBusesLayout (layout (main, main)));
        p.prepareToPlay (48000.0, 4096);

        auto buffer = noise (main.size(), 4096, 5u);
        juce::MidiBuffer midi;
        std::mt19937 rng (17u);
        std::uniform_real_distribution<float> unit (0.0f, 1.0f);
        std::uniform_int_distribution<int> length (1, 4096);
        const auto& parameters = p.getParameters();

        long counted = 0;
        for (int block = 0; block < 400; ++block)
        {
            // Parameter and state changes come from the host's and the message thread, outside the count.
            for (int k = 0; k < 3; ++k)
                parameters[(int) (unit (rng) * (float) parameters.size()) % parameters.size()]->setValueNotifyingHost (unit (rng));
            if (block % 13 == 0)
                p.resetLearnPeak();
            if (block % 37 == 0)
            {
                p.getOversampling().setLive (block % 6);
                p.getOversampling().setFilter (block % 74 == 0 ? OversamplingFilter::minimum : OversamplingFilter::linear);
                p.setNonRealtime (block % 111 == 0);
            }

            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), 0, length (rng));

            myzel::testing::CountAllocations counter;
            p.processBlock (view, midi);
            counter.stop();
            counted += counter.count();

            // Keep the signal bounded while Output wanders.
            buffer = noise (main.size(), 4096, (unsigned) block);
        }

        INFO (main.getDescription());
        CHECK (counted == 0);
    }
}

TEST_CASE ("Allocation: every engine, Filter, mode, Delta and Bypass switch runs without allocating", "[processor][realtime]")
{
    // Each step waits long enough for warm-ups and crossfades to finish, so every engine and Delta
    // decimator is built, started, crossed into and left on the audio thread.
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto rate : { 44100.0, 192000.0 })
        for (const auto& main : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
        {
            GalenaProcessor p;
            REQUIRE (p.setBusesLayout (layout (main, main)));
            p.prepareToPlay (rate, 1024);
            setParam (p, params::ceiling, -6.0f);

            auto buffer = noise (main.size(), 1024, 5u);
            juce::MidiBuffer midi;
            long counted = 0;
            const auto play = [&] (int blocks)
            {
                for (int b = 0; b < blocks; ++b)
                {
                    buffer = noise (main.size(), 1024, (unsigned) b);
                    buffer.applyGain (2.0f);
                    myzel::testing::CountAllocations counter;
                    p.processBlock (buffer, midi);
                    counter.stop();
                    counted += counter.count();
                }
            };

            for (const auto filter : { OversamplingFilter::linear, OversamplingFilter::minimum })
            {
                p.getOversampling().setFilter (filter);
                play (8);
                for (int factor = 0; factor < numOversamplingFactors; ++factor)
                {
                    p.getOversampling().setLive (factor);
                    setParam (p, params::mode, (float) (factor % numModes));
                    setParam (p, params::delta, factor % 2 == 0 ? 1.0f : 0.0f);
                    play (4);
                    p.setNonRealtime (true);
                    p.getOversampling().setRender (numOversamplingFactors - 1 - factor);
                    play (4);
                    p.setNonRealtime (false);
                    setParam (p, params::bypass, 1.0f);
                    play (2);
                    setParam (p, params::bypass, 0.0f);
                    setParam (p, params::autoGain, factor % 3 == 0 ? 0.0f : 1.0f);
                    play (2);
                }
            }

            INFO (rate << " Hz, " << main.getDescription());
            CHECK (counted == 0);
        }
}
