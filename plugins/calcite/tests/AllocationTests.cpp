// The audio threads allocate nothing: every operator new on the calling thread is counted while
// processBlock runs (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "support/Helpers.h"
#include "switch/SwitchProcessor.h"
#include "tap/TapProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <random>

using namespace calcite;
using namespace calcite::testing;

namespace
{
    long countedOver (juce::AudioProcessor& p, int channels)
    {
        auto buffer = noise (channels, 4096, 5u);
        juce::MidiBuffer midi;
        std::mt19937 rng (17u);
        std::uniform_real_distribution<float> unit (0.0f, 1.0f);
        std::uniform_int_distribution<int> length (1, 4096);
        const auto& parameters = p.getParameters();

        long counted = 0;
        for (int block = 0; block < 400; ++block)
        {
            // Parameter changes come from the host's and the message thread, outside the count.
            if (! parameters.isEmpty())
                for (int k = 0; k < 3; ++k)
                    parameters[(int) (unit (rng) * (float) parameters.size()) % parameters.size()]->setValueNotifyingHost (unit (rng));
            if (block % 37 == 0)
                p.setNonRealtime (block % 74 == 0);

            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), 0, length (rng));

            myzel::testing::CountAllocations counter;
            if (block % 5 == 0)
                p.processBlockBypassed (view, midi);
            else
                p.processBlock (view, midi);
            counter.stop();
            counted += counter.count();

            buffer = noise (channels, 4096, (unsigned) block);
        }
        return counted;
    }
}

TEST_CASE ("Allocation: Tap and Switch allocate nothing in processBlock while every parameter moves", "[realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& main : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
    {
        INFO (main.getDescription());

        TapProcessor tap;
        REQUIRE (tap.setBusesLayout (layout (main, main)));
        tap.prepareToPlay (48000.0, 4096);
        CHECK (countedOver (tap, main.size()) == 0);

        SwitchProcessor sw;
        REQUIRE (sw.setBusesLayout (layout (main, main)));
        sw.prepareToPlay (48000.0, 4096);
        CHECK (countedOver (sw, main.size()) == 0);
    }
}
