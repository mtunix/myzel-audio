// The audio thread allocates nothing: every operator new on the calling thread is counted while
// the chain runs (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "dsp/chain/EqChain.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <random>
#include <vector>

using namespace viridian;

TEST_CASE ("Allocation: the chain allocates nothing while every parameter is automated", "[chain][realtime]")
{
    for (const auto fs : { 44100.0, 192000.0 })
    {
        const int block = 64;
        const auto blocks = (int) (2.0 * fs) / block;

        // Every parameter at random, a few changing per block: model, Alt, shape keys, filters into
        // and out of their Off zones, EQ In, Stereo, Tolerance on and off, Noise, Drive, Output.
        std::mt19937 rng (17);
        std::uniform_real_distribution<float> unit (0.0f, 1.0f);
        std::vector<dsp::ChainSettings> settings ((size_t) blocks);
        dsp::ChainSettings s;
        s.model = Model::console;
        for (auto& at : settings)
        {
            for (int k = 0; k < 3; ++k)
            {
                const auto which = (int) (unit (rng) * 24.0f);
                if (which < numControls)
                    s.positions[(size_t) which] = unit (rng) < 0.3f ? (unit (rng) < 0.5f ? 0.0f : 1.0f) : unit (rng);
                else if (which == numControls)
                    s.model = unit (rng) < 0.7f ? Model::console : static_cast<Model> ((int) (unit (rng) * numModels) % numModels);
                else if (which == numControls + 1)
                    s.alt = ! s.alt;
                else if (which == numControls + 2)
                    s.eqIn = unit (rng) < 0.8f;
                else if (which == numControls + 3)
                    s.stereo = static_cast<StereoMode> ((int) (unit (rng) * 3.0f) % 3);
                else if (which == numControls + 4)
                    s.tolerance = unit (rng) < 0.5f ? 0.0f : unit (rng);
                else if (which == numControls + 5)
                    s.noise = unit (rng);
                else if (which == numControls + 6)
                    s.autoGain = unit (rng) < 0.5f;
                else
                    s.driveDb = -12.0f + 36.0f * unit (rng), s.outputDb = -24.0f + 48.0f * unit (rng);
            }
            at = s;
        }

        dsp::EqChain chain;
        chain.prepare (fs, block, 2, settings.front());
        std::vector<float> l ((size_t) block), r ((size_t) block);
        float* ptrs[] { l.data(), r.data() };
        std::uniform_real_distribution<float> audio (-0.5f, 0.5f);
        for (auto& x : l)
            x = audio (rng);
        r = l;
        chain.process (ptrs, 2, block, settings.front());

        myzel::testing::CountAllocations counter;
        for (const auto& at : settings)
            chain.process (ptrs, 2, block, at);
        counter.stop();

        INFO (fs << " Hz: " << counter.count() << " allocations in " << blocks << " blocks");
        CHECK (counter.count() == 0);
    }
}
