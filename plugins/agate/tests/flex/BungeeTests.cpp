// The Bungee library builds and runs on this system (src/dsp/flex/NOTES.md, Build): M1's smoke test,
// so CI on every system answers whether the static target compiles before Flex needs it in M2.

#include <bungee/Bungee.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>

TEST_CASE ("Bungee: one second of noise stretched and pitched, output finite", "[flex][bungee]")
{
    constexpr int rate = 48000, channels = 2, frames = rate;

    Bungee::Stretcher<Bungee::Basic> stretcher ({ rate, rate }, channels);
    CHECK (std::strcmp (stretcher.edition(), "Basic") == 0);

    // Padded by the largest grain on both sides, so a grain over either end reads valid memory; the
    // mute counts tell Bungee those frames are silence.
    const auto pad = stretcher.maxInputFrameCount();
    const auto stride = frames + 2 * pad;
    std::vector<float> input ((size_t) (channels * stride), 0.0f);
    std::mt19937 rng (1);
    std::uniform_real_distribution<float> uniform (-0.5f, 0.5f);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            input[(size_t) (c * stride + pad + i)] = uniform (rng);

    for (const auto& [speed, pitch] : { std::pair { 0.75, 1.0 }, std::pair { 1.5, std::pow (2.0, 7.0 / 12.0) } })
    {
        INFO ("speed " << speed << ", pitch " << pitch);

        Bungee::Request request {};
        request.position = 0.0;
        request.speed = speed;
        request.pitch = pitch;
        request.reset = true;
        request.resampleMode = resampleMode_autoOut;
        stretcher.preroll (request);

        long produced = 0;
        double peak = 0.0;
        bool finite = true;
        for (int grain = 0; grain < 10000 && request.position < frames; ++grain)
        {
            const auto chunk = stretcher.specifyGrain (request);
            REQUIRE (chunk.begin >= -pad);
            REQUIRE (chunk.end <= frames + pad);

            const auto muteHead = std::clamp (-chunk.begin, 0, chunk.end - chunk.begin);
            const auto muteTail = std::clamp (chunk.end - frames, 0, chunk.end - chunk.begin);
            stretcher.analyseGrain (input.data() + pad + chunk.begin, stride, muteHead, muteTail);

            Bungee::OutputChunk out {};
            stretcher.synthesiseGrain (out);
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < out.frameCount; ++i)
                {
                    const auto x = out.data[i + c * out.channelStride];
                    finite = finite && std::isfinite (x);
                    peak = std::max (peak, (double) std::abs (x));
                }
            produced += out.frameCount;
            stretcher.next (request);
        }

        CHECK (finite);
        CHECK (request.position >= frames);
        CHECK (peak > 0.05);
        CHECK (peak < 2.0);
        // Output length follows 1 / speed (the grains before the start and after the end aside).
        CHECK (std::abs ((double) produced - frames / speed) < 0.2 * frames / speed);
    }
}
