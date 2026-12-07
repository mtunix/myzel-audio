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
