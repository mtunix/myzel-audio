// The ratio on the tick grid, the path switch at rx with its hysteresis, and Gate 7's player row
// (NOTES.md, Ratio and control; M1 test plan [ratio], [determinism]).

#include "PlayerHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <random>

using namespace agate;
using namespace agate::testing;
using Path = player::ZonePlayer::Path;

namespace
{
    std::vector<float> slowSine (std::int64_t n) { return sineFile (440.0, 48000.0, n, 0.5); }

    void renderSamples (player::ZonePlayer& p, int n)
    {
        std::array<float, 512> left {}, right {};
        std::array<float*, 2> out { left.data(), right.data() };
        p.render (out.data(), n);
    }
}

TEST_CASE ("Ratio: toPos rounds as llround does, halves away from zero", "[ratio]")
{
    // The ties and their neighbours, then ratios and positions over the whole range the player uses.
    const double tie = 1.0 / 8589934592.0, below = std::nextafter (tie, 0.0), above = std::nextafter (tie, 1.0);
    std::vector<double> values { 0.0, -0.0, tie, below, above, -tie, -below, -above, 1.0 + tie, 1.0 - tie, 3.0 * tie, -3.0 * tie,
                                 1.0 / 16777216.0, 4096.0, 2147483647.5, -2147483647.5 };

    std::mt19937_64 rng (11);
    std::uniform_real_distribution<double> ratio (0.0, 4096.0), exponent (-24.0, 31.0);
    std::uniform_int_distribution<std::int64_t> ticks (-(std::int64_t (1) << 40), std::int64_t (1) << 40);
    for (int i = 0; i < 200000; ++i)
    {
        values.push_back (ratio (rng));
        values.push_back (std::exp2 (exponent (rng)));
        values.push_back ((double) ticks (rng) * tie);
    }

    int mismatches = 0;
    for (const auto x : values)
        mismatches += player::toPos (x) == (player::Pos) std::llround (x * 4294967296.0) ? 0 : 1;
    INFO (mismatches << " of " << values.size() << " differ");
    CHECK (mismatches == 0);
}

TEST_CASE ("Ratio: the ramp lands on the tick's ratio exactly", "[ratio]")
{
    TestSample file ({ slowSine (100000) }, 48000.0);
    Voice v (kernelsFor (48000.0), file, wholeRegion (file), Tier::standard, 1.0);

    v.player.beginTick (1.0);
    renderSamples (v.player, 16);
    v.player.beginTick (1.5);
    const auto stepPerSample = (player::toPos (1.5) - player::toPos (1.0)) / 16;
    renderSamples (v.player, 7);
    CHECK (v.player.increment() == player::toPos (1.0) + 7 * stepPerSample);
    renderSamples (v.player, 9);
    CHECK (v.player.increment() == player::toPos (1.5));

    // The position is the sum of the increments the samples used.
    Pos expected = 16 * player::toPos (1.0);
    for (int i = 0; i < 16; ++i)
        expected += player::toPos (1.0) + i * stepPerSample;
    CHECK (v.player.position() == expected);
}

TEST_CASE ("Ratio: a voice started off the grid holds its start ratio until its first tick", "[ratio]")
{
    TestSample file ({ slowSine (100000) }, 48000.0);
    Voice v (kernelsFor (48000.0), file, wholeRegion (file), Tier::high, 0.8);
    renderSamples (v.player, 5);
    CHECK (v.player.increment() == player::toPos (0.8));
    CHECK (v.player.position() == 5 * player::toPos (0.8));
    v.player.beginTick (1.6);
    renderSamples (v.player, 16);
    CHECK (v.player.increment() == player::toPos (1.6));
}

TEST_CASE ("Ratio: the path switch at rx crossfades one tick and returns only below rx * 2^(-1/12)", "[ratio]")
{
    const auto& k = kernelsFor (48000.0);
    TestSample file ({ slowSine (200000) }, 48000.0);
    Voice v (k, file, wholeRegion (file), Tier::standard, 1.0);
    CHECK (v.player.path() == Path::twoX);

    v.player.beginTick (1.0);
    renderSamples (v.player, 16);
    v.player.beginTick (1.1);
    CHECK (v.player.path() == Path::scaled);
    CHECK (v.player.crossfadingPath());
    renderSamples (v.player, 10);
    CHECK (v.player.crossfadingPath());
    renderSamples (v.player, 6);
    CHECK_FALSE (v.player.crossfadingPath());

    // Inside the band of hysteresis the voice stays on the scaled path.
    for (const double r : { 1.06, 1.02, 1.008 })
    {
        v.player.beginTick (r);
        renderSamples (v.player, 16);
        CHECK (v.player.path() == Path::scaled);
    }
    // The tick's larger end ratio decides: the tick ramping down from 1.008 stays scaled, the next one returns.
    v.player.beginTick (1.0);
    CHECK (v.player.path() == Path::scaled);
    renderSamples (v.player, 16);
    v.player.beginTick (1.0);
    CHECK (v.player.path() == Path::twoX);
    CHECK (v.player.crossfadingPath());
    renderSamples (v.player, 16);

    // Draft never leaves its path; above the cap the stretch holds at 8.
    Voice draft (k, file, wholeRegion (file), Tier::draft, 3.0);
    draft.player.beginTick (3.0);
    CHECK (draft.player.path() == Path::linear2x);
    Voice fast (k, file, wholeRegion (file), Tier::render, 12.0);
    fast.player.beginTick (12.0);
    CHECK (fast.player.path() == Path::scaled);
    CHECK (juce::exactlyEqual (fast.player.stretch(), 8.0));
}

TEST_CASE ("Ratio: crossing rx is as clean as the paths themselves", "[ratio]")
{
    // A sine through a voice whose ratio steps across rx and back (file rate = host rate): the error
    // against the analytic sine, at or below the band edge outside ±2 kHz of the tone, in a window
    // around each switch, against the same voice held on each path (the M1 prototype's case A).
    std::printf ("\nPath switch at rx, worst error spectrum (dB re 0.5) around the switch, 5 kHz sine:\n");
    for (const auto host : { 44100.0, 48000.0, 96000.0 })
        for (const auto tier : { Tier::standard, Tier::high })
        {
            const auto& k = kernelsFor (host);
            const double rx = k.switchRatio();
            const double below = rx / 1.04, above = rx * 1.01;
            const std::int64_t n = 16384;
            const double fIn = 5000.0;
            TestSample file ({ sineFile (fIn, host, 60000) }, host);

            auto renderWith = [&] (std::function<double (std::int64_t)> ratioAt)
            {
                Voice v (k, file, wholeRegion (file), tier, ratioAt (0), 1000);
                Drive d;
                d.ratioAtTick = ratioAt;
                d.block = 512;
                return run (v.player, n, d)[0];
            };

            // The analytic output: the file's sine at the voice's position.
            auto errorSpectrum = [&] (const std::vector<float>& y, std::function<double (std::int64_t)> ratioAt, std::int64_t from)
            {
                std::vector<float> e (4096);
                double pos = 1000.0, inc = ratioAt (0), target = ratioAt (0);
                std::vector<double> positions ((size_t) n);
                for (std::int64_t i = 0; i < n; ++i)
                {
                    if (i % 16 == 0)
                    {
                        inc = target;
                        target = ratioAt (i / 16);
                    }
                    positions[(size_t) i] = pos;
                    pos += inc + (target - inc) * (double) (i % 16) / 16.0;
                }
                for (size_t i = 0; i < e.size(); ++i)
                {
                    const auto t = (size_t) from + i;
                    e[i] = y[t] - (float) (0.5 * std::sin (2.0 * std::numbers::pi * fIn / host * positions[t] + 0.3));
                }
                // The kernels' delay is zero, but the analytic ramp is not the fixed-point one: compare spectra away from the tone.
                std::vector<std::complex<double>> a (e.size());
                const auto i0 = besselI0 (20.0);
                double norm = 0.0;
                for (size_t i = 0; i < e.size(); ++i)
                {
                    const double r = 2.0 * (double) i / (double) (e.size() - 1) - 1.0;
                    const double w = besselI0 (20.0 * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0;
                    a[i] = { e[i] * w, 0.0 };
                    norm += w;
                }
                fft (a);
                double worst = 0.0;
                for (size_t b = 0; b <= e.size() / 2; ++b)
                {
                    const double f = (double) b * host / (double) e.size();
                    if (f <= bandEdge (host) && std::abs (f - fIn * ratioAt (0)) > 2000.0)
                        worst = std::max (worst, std::abs (a[b]) / (norm / 2.0));
                }
                return toDb (worst / 0.5);
            };

            const auto stepUp = [below, above] (std::int64_t tick) { return tick < 512 ? below : above; };
            const auto heldBelow = [below] (std::int64_t) { return below; };
            const auto heldAbove = [above] (std::int64_t) { return above; };
            const auto switched = errorSpectrum (renderWith (stepUp), stepUp, 512 * 16 - 2048);
            const auto onTwoX = errorSpectrum (renderWith (heldBelow), heldBelow, 512 * 16 - 2048);
            const auto onScaled = errorSpectrum (renderWith (heldAbove), heldAbove, 512 * 16 - 2048);
            std::printf ("  host %5.1f kHz %-8s rx %.4f: held on 2x %7.1f, held scaled %7.1f, crossing %7.1f\n", host / 1000.0, tierName (tier),
                         rx, onTwoX, onScaled, switched);
            CHECK (switched <= std::max (onTwoX, onScaled) + 6.0);
        }
}

TEST_CASE ("Ratio: hysteresis keeps a vibrato about rx from switching every cycle", "[ratio]")
{
    // A ±50-cent vibrato at 6 Hz centred on rx, 10 s: 12 switches a second without hysteresis.
    for (const auto host : { 44100.0, 48000.0 })
    {
        const auto& k = kernelsFor (host);
        const double rx = k.switchRatio();
        TestSample file ({ sineFile (300.0, host, (std::int64_t) (12.5 * host)) }, host);
        Voice v (k, file, wholeRegion (file), Tier::standard, rx);
        auto ratioAt = [rx, host] (std::int64_t tick) { return rx * std::pow (2.0, 0.5 * std::sin (2.0 * std::numbers::pi * 6.0 * 16.0 * (double) tick / host) / 12.0); };
        int switches = 0;
        auto last = v.player.path();
        const auto ticks = (std::int64_t) (10.0 * host / 16.0);
        for (std::int64_t t = 0; t < ticks; ++t)
        {
            v.player.beginTick (ratioAt (t));
            switches += v.player.path() != last ? 1 : 0;
            last = v.player.path();
            renderSamples (v.player, 16);
        }
        INFO ("host " << host << ": " << switches << " switches in 10 s");
        CHECK (switches <= 1);
    }
}

TEST_CASE ("Gate 7: a looped, modulated voice renders identically at every block size", "[determinism]")
{
    const std::int64_t n = 400000;
    std::vector<float> left ((size_t) n), right ((size_t) n);
    for (std::int64_t i = 0; i < n; ++i)
    {
        left[(size_t) i] = (float) (0.4 * std::sin (0.0123 * (double) i) + 0.2 * std::sin (1.9 * (double) i));
        right[(size_t) i] = (float) (0.3 * std::sin (0.017 * (double) i + 1.0) + 0.2 * std::sin (2.3 * (double) i));
    }
    TestSample file ({ left, right }, 44100.0);
    auto region = wholeRegion (file);
    region.loop.mode = player::LoopMode::forward;
    region.loop.start = 100000;
    region.loop.end = 130000;
    region.loop.crossfade = 2000;
    region.fadeIn = 300;

    // ±7 st at 1.5 Hz plus ±0.3 st at 31 Hz, host 48 kHz, on the absolute grid.
    const auto ratioAt = [] (std::int64_t tick)
    {
        const double t = 16.0 * (double) tick / 48000.0;
        const double st = 7.0 * std::sin (2.0 * std::numbers::pi * 1.5 * t) + 0.3 * std::sin (2.0 * std::numbers::pi * 31.0 * t);
        return std::pow (2.0, st / 12.0) * 44100.0 / 48000.0;
    };

    for (const auto tier : allTiers)
    {
        auto renderAt = [&] (int block)
        {
            Voice v (kernelsFor (48000.0), file, region, tier, ratioAt (0), 0, player::toPos (0.3));
            Drive d;
            d.ratioAtTick = ratioAt;
            d.block = block;
            return run (v.player, 96000, d);
        };
        const auto ref = renderAt (512);
        for (const int block : { 1, 7, 64 })
        {
            INFO (tierName (tier) << ", block " << block);
            CHECK (renderAt (block) == ref);
        }
    }
}
