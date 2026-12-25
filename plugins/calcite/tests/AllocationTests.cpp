// The audio threads allocate nothing: every operator new on the calling thread is counted while
// processBlock runs (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "support/Rig.h"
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

TEST_CASE ("Allocation: a linked Tap and Switch allocate nothing while playing, stopped, listening, changing Taps and Placement", "[realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo(), 48000.0, 4096);
    TestPlayHead secondHead;
    TapProcessor second;
    second.setPlayHead (&secondHead);
    second.prepareToPlay (48000.0, 4096);

    std::mt19937 rng (11u);
    std::uniform_real_distribution<float> unit (0.0f, 1.0f);
    std::uniform_int_distribution<int> length (1, 4096);
    const auto& parameters = pair.sw.getParameters();
    auto tapBlock = noise (2, 4096, 1u), otherBlock = noise (2, 4096, 2u), mixBlock = noise (2, 4096, 3u);
    juce::MidiBuffer midi;

    long counted = 0;
    std::int64_t pos = 0;
    for (int block = 0; block < 600; ++block)
    {
        for (int k = 0; k < 2; ++k)
            parameters[(int) (unit (rng) * (float) parameters.size()) % parameters.size()]->setValueNotifyingHost (unit (rng));
        if (block % 50 == 0)
        {
            pair.sw.setReferenceId (0, block % 100 == 0 ? second.getLinkId() : pair.tap.getLinkId());
            pair.sw.refreshLink();
        }
        if (block % 60 == 30)
            pair.sw.setAnyTrack (block % 120 == 30);

        const auto n = length (rng);
        const auto playing = block % 97 > 20;
        for (auto* head : { &pair.tapHead, &secondHead, &pair.switchHead })
        {
            head->playing = playing;
            head->position = playing ? std::optional<std::int64_t> (pos) : std::nullopt;
        }

        juce::AudioBuffer<float> a (tapBlock.getArrayOfWritePointers(), 2, 0, n), b (otherBlock.getArrayOfWritePointers(), 2, 0, n),
            m (mixBlock.getArrayOfWritePointers(), 2, 0, n);

        myzel::testing::CountAllocations counter;
        pair.tap.processBlock (a, midi);
        second.processBlock (b, midi);
        pair.sw.processBlock (m, midi);
        counter.stop();
        counted += counter.count();

        pos = block % 7 == 6 ? pos - 100 * (block % 60) : pos + n;   // jumps, which Any track reads around in several runs
        tapBlock = noise (2, 4096, (unsigned) block);
        otherBlock = noise (2, 4096, (unsigned) block + 1000u);
        mixBlock = noise (2, 4096, (unsigned) block + 2000u);
    }

    CHECK (counted == 0);
}
