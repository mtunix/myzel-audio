// The audio thread allocates nothing: every operator new on the calling thread is counted while
// processBlock runs (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "support/ProcessorHelpers.h"

#include <catch2/catch_test_macros.hpp>


using namespace basalt;
using namespace basalt::testing;

TEST_CASE ("Allocation: processBlock allocates nothing while every parameter is automated", "[processor][realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& main : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
        for (const auto& key : { juce::AudioChannelSet::disabled(), juce::AudioChannelSet::stereo() })
        {
            BasaltProcessor p;
            REQUIRE (p.setBusesLayout (layout (main, main, key)));
            p.prepareToPlay (48000.0, 4096);

            const auto channels = main.size() + key.size();
            auto buffer = noise (channels, 4096, 5u);
            juce::MidiBuffer midi;
            std::mt19937 rng (17u);
            std::uniform_real_distribution<float> unit (0.0f, 1.0f);
            std::uniform_int_distribution<int> length (1, 4096);
            const auto& parameters = p.getParameters();

            long counted = 0;
            for (int block = 0; block < 400; ++block)
            {
                // Parameter changes come from the host's thread, outside the count; so does the latency setting.
                for (int k = 0; k < 3; ++k)
                    parameters[(int) (unit (rng) * (float) parameters.size()) % parameters.size()]->setValueNotifyingHost (unit (rng));
                if (block % 37 == 0)
                    p.setLatencyMode (block % 74 == 0 ? LatencyMode::live : LatencyMode::normal);

                juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), 0, length (rng));

                myzel::testing::CountAllocations counter;
                p.processBlock (view, midi);
                counter.stop();
                counted += counter.count();

                // Keep the signal bounded while Output wanders.
                buffer = noise (channels, 4096, (unsigned) block);
            }

            INFO (main.getDescription() << ", key " << key.getDescription());
            CHECK (counted == 0);
        }
}

TEST_CASE ("Allocation: Character allocates nothing in any mode, placement or latency, its switches included", "[processor][realtime][character]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto latency : { LatencyMode::normal, LatencyMode::live })
        for (const auto rate : { 44100.0, 96000.0, 192000.0 })
        {
            BasaltProcessor p;
            p.setLatencyMode (latency);
            p.prepareToPlay (rate, 512);
            const auto set = [&p] (const char* id, float plain)
            {
                auto* parameter = p.getState().getParameter (id);
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
            };
            set ("mix", 50.0f);
            set ("drive", 18.0f);

            long counted = 0;
            juce::MidiBuffer midi;
            for (int block = 0; block < 120; ++block)
            {
                if (block % 10 == 0)
                {
                    set ("character", (float) (block / 10 % numCharacterModes));
                    set ("charPost", (float) (block / 40 % 2));
                }
                auto buffer = noise (p.getTotalNumInputChannels(), 512, (unsigned) block);
                myzel::testing::CountAllocations counter;
                p.processBlock (buffer, midi);
                counter.stop();
                counted += counter.count();
            }
            INFO (rate << " Hz, " << (latency == LatencyMode::live ? "Live" : "Normal"));
            CHECK (counted == 0);
        }
}
