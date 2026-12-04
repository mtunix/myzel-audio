// The kernels and the position arithmetic (NOTES.md, M1 test plan: [kernels], [position]).

#include "PlayerHarness.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <random>

using namespace agate;
using namespace agate::testing;
using player::lanes::NativeLanes;
using player::lanes::ScalarLanes;

namespace
{
    bool sameBits (float a, float b) { return std::memcmp (&a, &b, sizeof (float)) == 0; }

    TestSample noiseFile (int channels, std::int64_t frames, unsigned seed)
    {
        std::mt19937 rng (seed);
        std::uniform_real_distribution<float> u (-0.5f, 0.5f);
        std::vector<std::vector<float>> chans ((size_t) channels, std::vector<float> ((size_t) frames));
        for (auto& c : chans)
            for (auto& v : c)
                v = u (rng);
        return TestSample (std::move (chans), 48000.0);
    }

    /** The prototype's half-band (M0, agate_interp.h HalfBand::design (48, 14)): g_k = sinc (k + ½)·w ((k + ½)/48), Σ 2g = 1. */
    std::array<double, 48> prototypeHalfBand()
    {
        std::array<double, 48> g {};
        double sum = 0.0;
        for (int k = 0; k < 48; ++k)
        {
            const double t = k + 0.5;
            g[(size_t) k] = player::design::sinc (t) * player::design::kaiser (t / 48.0, 14.0);
            sum += 2.0 * g[(size_t) k];
        }
        for (auto& v : g)
            v /= sum;
        return g;
    }

    /** The 2× source's response at f (a fraction of the file rate): the half-band on the zero-stuffed file, halved. */
    double halfBandResponse (const std::array<double, 48>& g, double f)
    {
        const double w = 2.0 * std::numbers::pi * f / 2.0;
        double h = 1.0;
        for (int k = 0; k < 48; ++k)
            h += 2.0 * g[(size_t) k] * std::cos ((2 * k + 1) * w);
        return h / 2.0;
    }
}

TEST_CASE ("Kernels: the 2x table's phase 0 is a unit impulse and every phase sums to one", "[kernels]")
{
    player::TwoXTable t;
    t.build();

    for (int j = 0; j < player::TwoXTable::taps; ++j)
        CHECK (sameBits (t.value[(size_t) j], j == 7 ? 1.0f : 0.0f));

    double worst = 0.0;
    for (int p = 0; p <= player::TwoXTable::phases; ++p)
    {
        double sum = 0.0;
        for (int j = 0; j < player::TwoXTable::taps; ++j)
            sum += t.value[(size_t) (p * player::TwoXTable::taps + j)];
        worst = std::max (worst, std::abs (sum - 1.0));
    }
    CHECK (worst < 1.0e-6);
}

TEST_CASE ("Kernels: native lanes equal the scalar reference bit for bit", "[kernels]")
{
    const auto& k = kernelsFor (48000.0);
    auto file = noiseFile (2, 20000, 3);
    const stream::SampleView view (file.sample(), nullptr);
    stream::FrameRun run;
    REQUIRE (view.find (10000, run));

    std::mt19937 rng (5);
    std::uniform_int_distribution<std::int64_t> frame (2000, 18000);
    std::uniform_int_distribution<std::uint32_t> frac;

    int mismatches = 0, cases = 0;
    for (int i = 0; i < 4000; ++i)
    {
        const Pos p = player::wholePos (frame (rng)) + frac (rng);
        float a[2] {}, b[2] {};

        player::readTwoX<NativeLanes, true> (k.twoX(), run, p, a);
        player::readTwoX<ScalarLanes, true> (k.twoX(), run, p, b);
        mismatches += sameBits (a[0], b[0]) && sameBits (a[1], b[1]) ? 0 : 1;
        ++cases;

        for (auto tier : { Tier::standard, Tier::high, Tier::render })
        {
            const auto& scaled = k.scaled (tier);
            const auto setup = scaled.prepare (1.0 + 7.0 * (double) (i % 97) / 96.0);
            player::readScaled<NativeLanes, true> (scaled, setup, run, p, a);
            player::readScaled<ScalarLanes, true> (scaled, setup, run, p, b);
            mismatches += sameBits (a[0], b[0]) && sameBits (a[1], b[1]) ? 0 : 1;
            ++cases;
        }
    }
    INFO (mismatches << " of " << cases << " reads differ");
    CHECK (mismatches == 0);
}

TEST_CASE ("Kernels: the scaled kernel follows the double-precision windowed sinc", "[kernels]")
{
    // Measured against Σ x[m]·h((m − p)/s)/s in double, h the Kaiser-windowed sinc the table holds.
    auto file = noiseFile (1, 20000, 7);
    const stream::SampleView view (file.sample(), nullptr);
    stream::FrameRun run;
    REQUIRE (view.find (10000, run));

    std::mt19937 rng (9);
    std::uniform_int_distribution<std::int64_t> frame (3000, 17000);
    std::uniform_int_distribution<std::uint32_t> frac;

    std::printf ("\nScaled kernel against its double reference (max |error|, signal ±0.5):\n");
    for (const auto host : { 44100.0, 48000.0, 96000.0 })
    {
        const auto& k = kernelsFor (host);
        for (auto tier : { Tier::standard, Tier::high, Tier::render })
        {
            const auto& scaled = k.scaled (tier);
            const double half = scaled.half(), beta = scaled.beta();
            double worst = 0.0;
            for (const double s : { 1.0, 1.37, 2.0, 4.3, 8.0 })
            {
                const auto setup = scaled.prepare (s);
                for (int i = 0; i < 300; ++i)
                {
                    const Pos p = player::wholePos (frame (rng)) + frac (rng);
                    const double pos = (double) player::intOf (p) + (double) player::fractionOf (p) / 4294967296.0;
                    double ref = 0.0;
                    for (auto m = (std::int64_t) std::floor (pos - half * s) - 1; m <= (std::int64_t) std::ceil (pos + half * s) + 1; ++m)
                    {
                        const double u = ((double) m - pos) / s;
                        if (std::abs (u) < half)
                            ref += (double) file.planeE (0, m) * player::design::sinc (u) * player::design::kaiser (u / half, beta);
                    }
                    ref /= s;
                    float v[2] {};
                    player::readScaled<NativeLanes, false> (scaled, setup, run, p, v);
                    worst = std::max (worst, std::abs ((double) v[0] - ref));
                }
            }
            std::printf ("  host %5.1f kHz %-8s (%3d taps): %.3g\n", host / 1000.0, tierName (tier), scaled.taps(), worst);
            // Linux measures up to 4.5e-7, MSVC 4.84e-7 (44.1 kHz Render): a few float ulps at ±0.5.
            CHECK (worst < 6.0e-7);
        }
    }
}

TEST_CASE ("Kernels: the common half-band against the M0 prototype's", "[kernels]")
{
    // NOTES.md (The 2× source) asked for equality to 1e-12; 135.7 dB gives β = 13.9954, not 14, so the
    // taps differ slightly. Both responses are measured here instead.
    const auto& common = halfBandTaps();
    const auto proto = prototypeHalfBand();

    double diff = 0.0;
    for (size_t k = 0; k < 48; ++k)
        diff = std::max (diff, std::abs (common[k] - proto[k]));

    auto response = [] (const std::array<double, 48>& g, double& pass, double& stop)
    {
        pass = 0.0;
        stop = -400.0;
        for (int i = 0; i <= 4000; ++i)
        {
            const double f = 0.4535 * i / 4000.0;
            pass = std::max (pass, std::abs (toDb (halfBandResponse (g, f))));
            const double fs = 0.5465 + (1.0 - 0.5465) * i / 4000.0;
            stop = std::max (stop, toDb (std::abs (halfBandResponse (g, fs))));
        }
    };

    double passCommon = 0, stopCommon = 0, passProto = 0, stopProto = 0;
    response (common, passCommon, stopCommon);
    response (proto, passProto, stopProto);
    std::printf ("\nHalf-band: max |tap difference| %.3g; common pass band ±%.2g dB, stop band %.1f dB; prototype ±%.2g dB, %.1f dB\n",
                 diff, passCommon, stopCommon, passProto, stopProto);

    double dc = 0.0;
    for (auto g : common)
        dc += 2.0 * g;
    CHECK (dc == Catch::Approx (1.0).margin (1.0e-12));
    CHECK (diff < 1.0e-5);
    CHECK (passCommon < 1.0e-5);
    CHECK (stopCommon < -133.0);
}

TEST_CASE ("Kernels: the tables per host rate", "[kernels]")
{
    using player::scaledDesign;
    CHECK (scaledDesign (Tier::standard, 44100.0).taps == 32);
    CHECK (scaledDesign (Tier::high, 44100.0).taps == 96);
    CHECK (scaledDesign (Tier::render, 44100.0).taps == 96);
    CHECK (scaledDesign (Tier::standard, 48000.0).taps == 16);
    CHECK (scaledDesign (Tier::high, 48000.0).taps == 48);
    CHECK (scaledDesign (Tier::render, 48000.0).taps == 64);
    CHECK (scaledDesign (Tier::standard, 96000.0).taps == 8);
    CHECK (scaledDesign (Tier::high, 96000.0).taps == 16);
    CHECK (scaledDesign (Tier::render, 96000.0).taps == 24);
    CHECK (scaledDesign (Tier::render, 64000.0).beta == Catch::Approx (16.75));
    CHECK (scaledDesign (Tier::high, 192000.0).beta == Catch::Approx (14.5));

    CHECK (player::switchRatioFor (44100.0) == Catch::Approx (1.0));
    CHECK (player::switchRatioFor (48000.0) == Catch::Approx (1.0674).margin (1.0e-4));
    CHECK (player::switchRatioFor (88200.0) == Catch::Approx (1.4149).margin (1.0e-4));
    CHECK (player::switchRatioFor (96000.0) == Catch::Approx (1.4486).margin (1.0e-4));

    // P = 400 covers the widest kernel at the stretch cap, its group over-read included.
    for (const auto host : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        for (auto tier : { Tier::standard, Tier::high, Tier::render })
            CHECK (kernelsFor (host).scaled (tier).reach (8.0) <= stream::padFrames);
}

//==============================================================================
TEST_CASE ("Position: n steps equal one multiply, at any block size", "[position]")
{
    const auto& k = kernelsFor (48000.0);
    auto file = noiseFile (1, 400000, 11);

    for (const double r : { 0.37, 0.97, 1.0, 1.0000001, 2.71, 7.9 })
        for (const int block : { 1, 7, 64, 512 })
        {
            Voice v (k, file, wholeRegion (file), Tier::standard, r, 1000, player::toPos (0.37));
            Drive d;
            d.ratioAtTick = [r] (std::int64_t) { return r; };
            d.block = block;
            const std::int64_t n = 40000;
            run (v.player, n, d);
            CHECK (v.player.position() == player::wholePos (1000) + player::toPos (0.37) + n * player::toPos (r));
        }
}

TEST_CASE ("Position: forward wraps and alternate reflections are exact", "[position]")
{
    const auto& k = kernelsFor (48000.0);
    auto file = noiseFile (1, 100000, 13);
    const Pos ls = player::wholePos (20000), le = player::wholePos (20777), last = le - player::posOne, length = le - ls;

    for (const double r : { 0.5, 1.37, 7.9 })
    {
        auto region = wholeRegion (file);
        region.loop.mode = player::LoopMode::forward;
        region.loop.start = 20000;
        region.loop.end = 20777;
        Voice v (k, file, region, Tier::standard, r, 0, player::toPos (0.25));
        Drive d;
        d.ratioAtTick = [r] (std::int64_t) { return r; };
        const std::int64_t n = 60000;
        run (v.player, n, d);
        auto expected = player::toPos (0.25) + n * player::toPos (r);
        if (expected >= le)
            expected = ls + (expected - ls) % length;
        CHECK (v.player.position() == expected);

        region.loop.mode = player::LoopMode::alternate;
        Voice a (k, file, region, Tier::standard, r, 0, player::toPos (0.25));
        run (a.player, n, d);
        // Unfolded, the position walks the line; folded about ls and last it is a triangle of period 2 (last − ls).
        auto u = player::toPos (0.25) + n * player::toPos (r) - ls;
        const auto period = 2 * (last - ls);
        Pos folded = ls + u;
        if (u > last - ls)
        {
            u %= period;
            folded = u <= last - ls ? ls + u : ls + period - u;
        }
        CHECK (a.player.position() == folded);
    }
}

TEST_CASE ("Position: the ratio is clamped only to keep the arithmetic finite", "[position]")
{
    const auto& k = kernelsFor (48000.0);
    auto file = noiseFile (1, 1000, 17);
    Voice tiny (k, file, wholeRegion (file), Tier::standard, 0.0);
    CHECK (tiny.player.increment() == player::toPos (1.0 / 16777216.0));
    Voice huge (k, file, wholeRegion (file), Tier::standard, 1.0e9);
    CHECK (huge.player.increment() == player::toPos (4096.0));
}
