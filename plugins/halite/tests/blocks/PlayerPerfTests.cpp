// What Blocks costs: 2000 blocks in a 10-minute song. Reports only; pin it: taskset -c 2 HaliteTests_blocks "[.perf]"

#include "PlayerRun.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdio>

using namespace halite;
using namespace halite::testing;

TEST_CASE ("Player: cost", "[.perf]")
{
    using Clock = std::chrono::steady_clock;
    constexpr int size = 512;
    for (const auto rate : { 48000.0, 96000.0, 192000.0 })
    {
        const auto n = samplesFor (10.0, rate);
        const SongAudio song { { pinkNoise (n, 0.1, 3), pinkNoise (n, 0.1, 4) }, 0 };
        auto stretch = scanned (song, rate, 0.0, 10.0);
        const auto ten = stretch.columns;
        while (stretch.columns.size() < 120000)
            stretch.columns.insert (stretch.columns.end(), ten.begin(), ten.end());
        std::vector<blocks::Block> list;
        for (int b = 0; b < 2000; ++b)
            list.push_back (blockAt (0.3 * b + 0.1, 0.3 * b + 0.2, -8.0f));

        const auto passOf = [&] (int kind)
        {
            const juce::ScopedNoDenormals noDenormals;
            auto best = 1.0e9, worst = 1.0e9;
            for (int pass = 0; pass < 7; ++pass)
            {
                auto chain = std::make_unique<dsp::HaliteChain>();
                chain->prepare (rate, size, 2, LatencyMode::normal);
                chain->blockPlayer().publish (planOf (list, { stretch }));
                dsp::ChainSettings s;
                s.shape = Shape::wide;
                s.blocksOn = kind == 1;
                auto buffer = song.channels;
                auto peak = 0.0;
                const auto start = Clock::now();
                for (int i = 0; i + size <= n; i += size)
                {
                    const auto from = Clock::now();
                    std::array<float*, 2> channels { buffer[0].data() + i, buffer[1].data() + i };
                    // Ten seconds near the end of the song.
                    chain->process (channels.data(), 2, size, s, nullptr, 0, { (std::int64_t) (580.0 * rate) + i, true, true });
                    peak = std::max (peak, std::chrono::duration<double> (Clock::now() - from).count());
                }
                best = std::min (best, std::chrono::duration<double> (Clock::now() - start).count());
                worst = std::min (worst, peak);
                CHECK (std::abs (chain->blockPlayer().following() - (float) kind) < 1.0e-6f);
            }
            return std::pair { 100.0 * best / 10.0, 100.0 * worst * rate / size };
        };
        const auto [off, offWorst] = passOf (0);
        const auto [on, onWorst] = passOf (1);
        std::printf ("%6.0f Hz, Wide, %% of a core: Auto %.3f, Blocks %.3f (costliest block %.2f, %.2f)\n", rate, off, on, offWorst, onWorst);
    }
}
