// Character on its own, against src/dsp/character/NOTES.md: the tables, the antialiasing, and each
// shape through the oversampler. The aliasing and Mix gates run through the processor
// (tests/support/CharacterGates.cpp).

#include "common/testing/Allocations.h"
#include "dsp/character/Character.h"
#include "support/Signals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <complex>
#include <cstring>
#include <limits>

using namespace basalt;
using namespace basalt::dsp;
using basalt::measure::Samples;
using basalt::measure::dbOf;
using basalt::measure::gainOf;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr CharacterMode modes[] { CharacterMode::warm, CharacterMode::iron, CharacterMode::edge };
    constexpr double rates[] { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

    const char* nameOf (CharacterMode m)
    {
        switch (m)
        {
            case CharacterMode::warm: return "Warm";
            case CharacterMode::iron: return "Iron";
            case CharacterMode::edge: return "Edge";
            case CharacterMode::off:  break;
        }
        return "Off";
    }

    /** One channel through a fresh Character. */
    Samples run (CharacterMode mode, double driveDb, const Samples& in, double rate, LatencyMode latency = LatencyMode::normal, int block = 512)
    {
        Character c;
        c.prepare (rate, latency);
        c.start (mode, driveDb);
        auto out = in;
        for (int at = 0; at < (int) out.size(); at += block)
        {
            float* p = out.data() + at;
            c.process (&p, 1, std::min (block, (int) out.size() - at), mode, driveDb);
        }
        return out;
    }

    /** The amplitude at a frequency over the last `length` samples, whole periods of it. */
    std::complex<double> tone (const Samples& x, double hz, double rate, int length)
    {
        std::complex<double> sum {};
        const auto from = x.size() - (size_t) length;
        for (int i = 0; i < length; ++i)
            sum += (double) x[from + (size_t) i] * std::polar (1.0, -2.0 * std::numbers::pi * std::fmod (hz * (double) (from + (size_t) i), rate) / rate);
        return 2.0 * sum / (double) length;
    }

    /** Harmonics 1 … 10 of a sine through Character, in dB (full scale 0), read over one second. */
    std::vector<double> harmonics (CharacterMode mode, double driveDb, double hz, double amplitude, double rate = 48000.0)
    {
        const auto length = (int) rate;
        const auto y = run (mode, driveDb, measure::sine (hz, 3 * length, rate, amplitude), rate);
        std::vector<double> h;
        for (int k = 1; k <= 10 && k * hz < 0.5 * rate; ++k)
            h.push_back (dbOf (std::abs (tone (y, k * hz, rate, length)) + 1.0e-15));
        return h;
    }

    double thdDb (const std::vector<double>& h)
    {
        auto power = 0.0;
        for (size_t k = 1; k < h.size(); ++k)
            power += std::pow (10.0, h[k] / 10.0);
        return 10.0 * std::log10 (power) - h[0];
    }
}

TEST_CASE ("Character: the tables are the curves, with their exact antiderivatives", "[character][tables]")
{
    const auto edge = [] (double u)
    {
        constexpr auto k = character::edgeHardness;
        const auto s = std::tanh (k);
        const auto logCosh = [] (double x) { return std::abs (x) + std::log1p (std::exp (-2.0 * std::abs (x))) - std::numbers::ln2; };
        return (logCosh (k * (u / s + 1.0)) - logCosh (k * (u / s - 1.0))) / (2.0 * k);
    };

    auto worstWarm = 0.0, worstEdge = 0.0, worstFirst = 0.0, worstSlope = 0.0;
    for (int i = -30000; i <= 30000; ++i)
    {
        const auto x = i * 0.001 + 0.00037;
        worstWarm = std::max (worstWarm, std::abs (character::warmTable().value (x) - std::tanh (x)));
        worstEdge = std::max (worstEdge, std::abs (character::edgeTable().value (x) - edge (x)));

        const auto logCosh = std::abs (x) + std::log1p (std::exp (-2.0 * std::abs (x))) - std::numbers::ln2;
        worstFirst = std::max (worstFirst, std::abs (character::warmTable().first (x) - logCosh));

        for (const auto* t : { &character::warmTable(), &character::edgeTable() })
        {
            constexpr auto h = 1.0e-4;
            worstSlope = std::max (worstSlope, std::abs ((t->second (x + h) - t->second (x - h)) / (2.0 * h) - t->first (x)));
        }
    }

    CAPTURE (worstWarm, worstEdge, worstFirst, worstSlope);
    CHECK (worstWarm < 1.0e-10);
    CHECK (worstEdge < 1.5e-9);
    CHECK (worstFirst < 1.0e-9);
    CHECK (worstSlope < 1.0e-7);
    for (const auto* t : { &character::warmTable(), &character::edgeTable() })
    {
        CHECK_THAT (t->first (0.0), WithinAbs (0.0, 0.0));
        CHECK_THAT (t->second (0.0), WithinAbs (0.0, 0.0));
        CHECK_THAT (t->value (1000.0), WithinAbs (1.0, 1.0e-12));
    }
}

TEST_CASE ("Character: antialiasing reads quiet input as the mean of three samples, and still input as the curve", "[character][tables]")
{
    character::Adaa2 a;
    const auto& table = character::edgeTable();
    a.start (table, 0.0, 0.0);
    myzel::testing::PortableRandom rng (5);
    double x1 = 0.0, x2 = 0.0, worst = 0.0;
    for (int i = 0; i < 20000; ++i)
    {
        // Steps on both sides of the window where the expansions take over, quiet enough for the curve to be straight.
        const auto x = rng.uniform (-1.0, 1.0) * (i % 3 == 0 ? 1.0e-5 : 3.0e-4);
        worst = std::max (worst, std::abs (a.process (table, x) - (x + x1 + x2) / 3.0));
        x2 = x1;
        x1 = x;
    }
    CAPTURE (worst);
    CHECK (worst < 1.0e-10);

    for (const auto still : { 0.4, -1.3, 7.0, 50.0 })
    {
        auto y = 0.0;
        for (int i = 0; i < 4; ++i)
            y = a.process (table, still);
        CHECK_THAT (y, WithinAbs (table.value (still), 1.0e-9));
    }
}

TEST_CASE ("Character: a quiet signal passes at unity, delayed by a whole number of samples, at every rate and Drive", "[character][transparency]")
{
    for (const auto rate : rates)
        for (const auto mode : modes)
            for (const auto drive : { 0.0, 6.0, 24.0 })
            {
                INFO (nameOf (mode) << ", " << rate << " Hz, Drive " << drive);
                const auto delay = Character::delaySamples (rate);
                auto worstDb = 0.0, worstDegrees = 0.0;
                for (const auto hz : { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 20000.0 })
                {
                    const auto length = (int) (rate / 10.0);
                    const auto in = measure::sine (hz, 5 * length, rate, 0.001);
                    const auto out = run (mode, drive, in, rate);
                    auto ratio = tone (out, hz, rate, length) / tone (in, hz, rate, length)
                               * std::polar (1.0, 2.0 * std::numbers::pi * hz * delay / rate);
                    if (mode == CharacterMode::edge)
                    {
                        // Followed by its shelf: 1 + (10^(Drive / 160) − 1) · HP, a first-order high-pass at 4 kHz.
                        const auto g = std::tan (std::numbers::pi * 4000.0 / rate);
                        const auto s = std::complex<double> { 0.0, std::tan (std::numbers::pi * hz / rate) };
                        ratio /= 1.0 + (gainOf (drive / 8.0) - 1.0) * s / (s + g);
                    }
                    worstDb = std::max (worstDb, std::abs (dbOf (std::abs (ratio))));
                    worstDegrees = std::max (worstDegrees, std::abs (std::arg (ratio)) * 180.0 / std::numbers::pi);
                }
                CAPTURE (worstDb, worstDegrees);
                CHECK (worstDb < 0.01);
                CHECK (worstDegrees < 0.5);
            }
}

TEST_CASE ("Character: the dry path matches the wet one in Live", "[character][transparency]")
{
    for (const auto rate : rates)
        for (const auto mode : modes)
        {
            INFO (nameOf (mode) << ", " << rate << " Hz");
            const auto in = measure::whiteNoise ((int) (0.2 * rate), 0.0005, 11u);
            const auto wet = run (mode, 0.0, in, rate, LatencyMode::live);
            auto dry = in;
            CharacterDry d;
            d.prepare (rate, LatencyMode::live);
            float* p = dry.data();
            d.process (&p, 1, (int) dry.size());

            auto difference = 0.0, power = 0.0;
            for (size_t i = dry.size() / 2; i < dry.size(); ++i)
            {
                difference += std::pow ((double) wet[i] - dry[i], 2.0);
                power += std::pow ((double) dry[i], 2.0);
            }
            const auto db = 10.0 * std::log10 (difference / power);
            CAPTURE (db);
            CHECK (db < -50.0);
        }
}

TEST_CASE ("Character: Warm leads with the second harmonic", "[character][warm]")
{
    for (const auto drive : { 6.0, 12.0 })
        for (const auto level : { -30.0, -24.0, -18.0, -12.0, -6.0 })
        {
            const auto h = harmonics (CharacterMode::warm, drive, 1000.0, gainOf (level));
            CAPTURE (drive, level, h[1] - h[0], h[2] - h[0]);
            CHECK (h[1] > h[2]);
        }

    // The specification's own figures (NOTES.md, Drive and its compensation).
    const auto h = harmonics (CharacterMode::warm, 6.0, 1000.0, gainOf (-15.0));
    CHECK_THAT (h[1] - h[0], WithinAbs (-32.0, 0.5));
    CHECK_THAT (h[2] - h[0], WithinAbs (-54.0, 0.7));
    CHECK_THAT (h[0] + 15.0, WithinAbs (-0.25, 0.05));
}

TEST_CASE ("Character: Warm's moving DC is gone 60 ms after a burst", "[character][warm]")
{
    constexpr auto rate = 48000.0;
    const auto start = 4800, stop = start + 9600;
    auto x = measure::silence (48000);
    const auto s = measure::sine (1000.0, stop - start, rate, gainOf (-6.0));
    std::copy (s.begin(), s.end(), x.begin() + start);
    const auto y = run (CharacterMode::warm, 12.0, x, rate);

    auto peak = 0.0;
    for (const auto v : y)
        peak = std::max (peak, std::abs ((double) v));

    // A one-pole at 20 Hz leaves the thump and drops the rest.
    const auto pole = 1.0 - std::exp (-2.0 * std::numbers::pi * 20.0 / rate);
    auto low = 0.0;
    auto lastLoud = 0;
    for (int i = stop + Character::delaySamples (rate); i < (int) y.size(); ++i)
    {
        low += (y[(size_t) i] - low) * pole;
        if (std::abs (low) > 0.001 * peak)
            lastLoud = i;
    }
    const auto ms = 1000.0 * (lastLoud - stop) / rate;
    CAPTURE (ms);
    CHECK (ms <= 60.0);
}

TEST_CASE ("Character: Iron saturates the bass first, 12 dB an octave, and holds DC", "[character][iron]")
{
    const auto at60 = thdDb (harmonics (CharacterMode::iron, 6.0, 60.0, gainOf (-15.0)));
    const auto at240 = thdDb (harmonics (CharacterMode::iron, 6.0, 240.0, gainOf (-15.0)));
    CAPTURE (at60, at240);
    CHECK_THAT (at60 - at240, WithinAbs (24.0, 2.0));

    constexpr auto rate = 48000.0;
    auto x = measure::sine (1000.0, (int) (2.0 * rate), rate, 0.5);
    for (auto& v : x)
        v += 0.5f;
    const auto y = run (CharacterMode::iron, 6.0, x, rate);
    auto peak = 0.0, lastDc = 0.0, dcBefore = 0.0;
    const auto n = y.size(), second = (size_t) (0.1 * rate);
    for (size_t i = 200; i < n; ++i)
        peak = std::max (peak, std::abs ((double) y[i]));
    for (size_t i = 0; i < second; ++i)
    {
        lastDc += y[n - 1 - i] / (double) second;
        dcBefore += y[n / 2 + i] / (double) second;
    }
    CAPTURE (peak, lastDc, dcBefore);
    CHECK (peak <= 1.0);
    CHECK (lastDc <= 0.5);
    CHECK (lastDc > 0.2);
    CHECK_THAT (lastDc - dcBefore, WithinAbs (0.0, 1.0e-4));
}

TEST_CASE ("Character: Edge is odd, clean under its knee and brighter above it", "[character][edge]")
{
    for (const auto drive : { 0.0, 6.0, 12.0, 24.0 })
    {
        const auto h = harmonics (CharacterMode::edge, drive, 1000.0, 1.0);
        for (size_t k = 1; k < h.size(); k += 2)
        {
            CAPTURE (drive, k + 1, h[k] - h[0]);
            CHECK (h[k] - h[0] < -120.0);
        }
    }
    const auto quiet = harmonics (CharacterMode::edge, 6.0, 1000.0, gainOf (-15.0));
    CHECK (quiet[2] - quiet[0] < -65.0);
}

TEST_CASE ("Character: the output does not depend on the block size, across a mode change either", "[character][blocks]")
{
    const auto in = measure::pink (24000, 48000.0, 3u, -14.0);
    const auto render = [&] (int block)
    {
        Character c;
        c.prepare (48000.0, LatencyMode::normal);
        c.start (CharacterMode::warm, 6.0);
        auto out = in;
        for (int at = 0; at < (int) out.size();)
        {
            const auto later = at >= 9600;
            const auto n = std::min ({ block, (int) out.size() - at, later ? block : 9600 - at });
            float* p = out.data() + at;
            c.process (&p, 1, n, later ? CharacterMode::edge : CharacterMode::warm, later ? 18.0 : 6.0);
            at += n;
        }
        return out;
    };

    const auto one = render (1);
    for (const auto block : { 7, 256, 4096 })
        CHECK (std::memcmp (one.data(), render (block).data(), one.size() * sizeof (float)) == 0);
}

TEST_CASE ("Character: a mode change that waits for the last fade starts on the same sample whatever the blocks", "[character][blocks]")
{
    const auto in = measure::pink (9600, 48000.0, 3u, -14.0);
    const auto render = [&] (int block)
    {
        Character c;
        c.prepare (48000.0, LatencyMode::normal);
        c.start (CharacterMode::warm, 12.0);
        auto out = in;
        for (int at = 0; at < (int) out.size(); at += block)
        {
            float* p = out.data() + at;
            const auto mode = at < 1920 ? CharacterMode::warm : (at < 2400 ? CharacterMode::iron : CharacterMode::edge);
            c.process (&p, 1, std::min (block, (int) out.size() - at), mode, 12.0);
        }
        return out;
    };

    const auto one = render (1);
    for (const auto block : { 32, 96, 480 })
        CHECK (std::memcmp (one.data(), render (block).data(), one.size() * sizeof (float)) == 0);
}

TEST_CASE ("Character: what follows a pause does not depend on when silence stops the computing", "[character][warm]")
{
    // Warm's bias recovers over the pause: a quiet tone after it comes back smoothly with the pause's length, never in a step.
    auto before = 0.0;
    for (int ms = 100; ms <= 1000; ms += 20)
    {
        auto x = measure::sine (1000.0, 24000, 48000.0, 0.9);
        x.resize ((size_t) (24000 + 48 * ms), 0.0f);
        const auto quiet = measure::sine (1000.0, 1200, 48000.0, 0.001);
        x.insert (x.end(), quiet.begin(), quiet.end());
        const auto y = run (CharacterMode::warm, 24.0, x, 48000.0);
        const auto level = dbOf (std::abs (tone (y, 1000.0, 48000.0, 480)) / 0.001);
        INFO (ms << " ms of silence: " << level << " dB");
        if (ms > 100)
            CHECK (std::abs (level - before) < 0.6);
        before = level;
    }
    CHECK (before > -1.5);
}

TEST_CASE ("Character: silence ends in exact zeros and costs nothing, a NaN leaves no trace", "[character][realtime]")
{
    for (const auto mode : modes)
    {
        INFO (nameOf (mode));
        Character c;
        c.prepare (48000.0, LatencyMode::normal);
        c.start (mode, 12.0);

        auto x = measure::whiteNoise (4800, 0.5, 9u);
        x[100] = std::numeric_limits<float>::quiet_NaN();
        x[101] = std::numeric_limits<float>::infinity();
        x.resize (4800 + 240000, 0.0f);     // Warm's bias takes some 3 s back to rest
        float* p = x.data();
        {
            const myzel::testing::CountAllocations counter;
            c.process (&p, 1, (int) x.size(), mode, 12.0);
            CHECK (counter.count() == 0);
        }
        CHECK (c.resting());
        auto finite = true;
        for (const auto v : x)
            finite = finite && std::isfinite (v);
        CHECK (finite);
        CHECK_THAT (x.back(), WithinAbs (0.0, 0.0));

        // Sound wakes it.
        auto y = measure::sine (1000.0, 4800, 48000.0, 0.1);
        p = y.data();
        c.process (&p, 1, (int) y.size(), mode, 12.0);
        CHECK_FALSE (c.resting());
        CHECK (std::abs (y[4000]) + std::abs (y[4012]) > 0.05f);
    }
}
