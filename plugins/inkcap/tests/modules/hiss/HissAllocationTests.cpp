// The audio thread allocates nothing: every operator new on this thread is counted while
// HissModule::process runs, through every type, seed, transport jump and change (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "dsp/modules/hiss/HissModule.h"

#include "support/Analysis.h"

#include <catch2/catch_test_macros.hpp>


using namespace inkcap;
using namespace inkcap::dsp;

TEST_CASE ("Hiss: process allocates nothing", "[hiss][realtime]")
{
    constexpr double fs = 48000.0;
    constexpr int block = 256;
    HissModule module;
    module.prepare ({ fs, block, 2 });
    GridClock clock;
    clock.prepare (fs);

    auto in = analysis::programme (fs, 8.0, 3);
    long counted = 0;
    for (int64_t start = 0; start + block <= (int64_t) in.size(); start += block)
    {
        const auto t = (double) start / fs;
        HissSettings s;
        s.on = t < 7.0;
        s.amount = 1.0f;
        s.type = (decltype (s.type)) ((int) (t * 1.7) % 3);
        s.tone = (float) std::sin (t);
        s.follow = (float) std::cos (0.7 * t);

        // The host plays, then loops back to bar 3 at 4 s; the seed changes at 2.5 s; Damage dips to 0.
        const auto position = t < 4.0 ? start : start - (int64_t) (2.0 * fs);
        dsp::HostPosition host;
        host.playing = host.hasPpq = host.hasSeconds = true;
        host.bpm = 120.0;
        host.ppq = (double) position / fs * 2.0;
        host.seconds = (double) position / fs;
        clock.advance (host, 120.0, block);
        const BlockContext context { clock, t > 1.0 && t < 1.5 ? 0.0f : 0.9f, (float) (0.5 + 0.5 * std::sin (2.0 * t)), t < 2.5 ? 1u : 2u };

        float* channels[] = { in.left.data() + start, in.right.data() + start };
        myzel::testing::CountAllocations counter;
        module.process ({ channels, 2, block, clock.blockStart() }, s, context);
        counter.stop();
        counted += counter.count();
    }
    CHECK (counted == 0);
}
