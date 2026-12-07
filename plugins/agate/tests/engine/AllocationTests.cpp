// The engine's audio path allocates nothing: every operator new on the calling thread is counted
// while Engine::process runs (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "Script.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>

using namespace agate::testing;

TEST_CASE ("Real time: the counter sees an allocation", "[realtime]")
{
    static int* volatile sink = nullptr;
    myzel::testing::CountAllocations counter;
    sink = new int (3);
    counter.stop();
    delete sink;
    CHECK (counter.count() == 1);
}

TEST_CASE ("Real time: process allocates nothing over the full script, snapshot swaps included", "[realtime]")
{
    for (const auto flavour : { ScriptFlavour::poly, ScriptFlavour::mpe })
        for (const auto mode : { VoiceMode::poly, VoiceMode::legato })
        {
            const auto script = makeScript (99u, 96000, flavour);

            Rig rig;
            rig.engine.setObserver (nullptr);
            rig.context.parameters.voiceMode = mode;
            rig.context.parameters.glide = 0.02f;
            rig.load (script.instrument, script.samples);

            // Events cut into blocks outside the count: the processor hands them over the same way.
            constexpr int blockSize = 128;
            std::vector<std::vector<Event>> blocks ((size_t) (script.frames / blockSize + 1));
            for (const auto& e : script.events)
            {
                auto local = e;
                local.time = e.time % blockSize;
                blocks[(size_t) (e.time / blockSize)].push_back (local);
            }

            OutputBuses out;
            for (size_t b = 0; b < (size_t) numOutputBuses; ++b)
                out.channels[b] = { rig.buffers[b][0].data(), rig.buffers[b][1].data() };

            long counted = 0;
            for (size_t k = 0; k < blocks.size() && (std::int64_t) k * blockSize < script.frames; ++k)
            {
                if (k % 100 == 50)
                {
                    auto edited = script.instrument;
                    edited.groups[0].levelDb = -(float) (k % 7);
                    rig.load (edited, script.samples);
                    rig.engine.collectGarbage();
                }

                myzel::testing::CountAllocations counter;
                rig.engine.process (blocks[k], rig.context, out, blockSize);
                counter.stop();
                counted += counter.count();
            }

            INFO ("flavour " << (int) flavour << ", mode " << (int) mode);
            CHECK (counted == 0);
            CHECK (rig.engine.telemetry().steals.load() > 0);
        }
}
