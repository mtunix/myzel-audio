// Short X = 0 loops (src/dsp/player/NOTES.md, Seam buffer): a loop of one period of periodic material
// plays the unlooped file exactly, at every ratio and tier; "[.perf]" reports its cost against the unlooped file.

#include "support/EngineRig.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <numbers>

using namespace agate;
using namespace agate::measure;

namespace
{
    std::pair<int, float> keyForRatio (double r)
    {
        const auto v = 12.0 * std::log2 (r);
        return { 60 + (int) std::lround (v), (float) (v - std::round (v)) };
    }

    Rendered renderLoop (EngineRig& rig, const juce::File& path, player::Tier tier, double r, const engine::LoopSettings& loop, std::int64_t total)
    {
        auto in = bareInstrument();
        in.samples.push_back (sampleOf ("s00000001", path));
        auto zone = wholeZone ("z00000001", "s00000001", 60);
        zone.loop = loop;
        in.groups[0].zones.push_back (zone);
        REQUIRE (rig.load (in));
        rig.engine().reset();
        rig.context.parameters.quality = tier;
        rig.context.offline = false;
        const auto [key, tune] = keyForRatio (r);
        rig.context.parameters.tune = tune;
        return rig.render ({ events::on (0, key) }, total, { 256, 0u, false });
    }

    void shortLoops (bool report)
    {
        for (const auto period : { 16, 48 })
        {
            constexpr std::int64_t loopAt = 9600, frames = 800000, total = 40000;
            MemoryFiles files;
            juce::AudioBuffer<float> x (1, (int) frames);
            for (std::int64_t i = 0; i < frames; ++i)
                x.setSample (0, (int) i, (float) (0.5 * std::cos (2.0 * std::numbers::pi * (double) (((i - loopAt) % period + period) % period) / (double) period)));
            const auto path = files.add ("p", x, 48000.0);
            RigSetup setup;
            setup.readers = files.source();
            EngineRig rig (setup);

            for (const auto tier : { player::Tier::standard, player::Tier::high })
                for (const auto r : { 0.5, 1.0, 2.71, 4.3 })
                {
                    const auto unlooped = renderLoop (rig, path, tier, r, {}, total);
                    engine::LoopSettings loop;
                    loop.mode = engine::LoopMode::forward;
                    loop.start = loopAt;
                    loop.end = loopAt + period;
                    const auto looped = renderLoop (rig, path, tier, r, loop, total);

                    INFO ("period " << period << ", tier " << (int) tier << ", r " << r);
                    CHECK (looped.channels[0] == unlooped.channels[0]);
                    if (report)
                        std::printf ("period %2d tier %d r %.2f: cycles unlooped %lld, one-period loop %lld (x%.2f)\n", period, (int) tier, r,
                                     (long long) unlooped.cycles, (long long) looped.cycles, (double) looped.cycles / (double) std::max<std::int64_t> (1, unlooped.cycles));
                }
        }
    }
} // namespace

TEST_CASE ("Short loops: a one-period X = 0 loop plays the unlooped file exactly", "[player][seams]")
{
    shortLoops (false);
}

TEST_CASE ("Short loops: cost of a one-period loop against the unlooped file", "[.perf][seams]")
{
    shortLoops (true);
}
