// The drive stage (../../src/dsp/engine/NOTES.md, Drive): the curve's limits, log cosh, the ADAA
// against its closed form, the aliasing rows of the NOTES' simulation through the real stage, and
// the bypassed and driven paths crossfading when the drive crosses 0.

#include "VoiceHarness.h"

#include <juce_dsp/juce_dsp.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdio>

using namespace agate::voice;
using namespace agate::voice::testing;

namespace
{
    /** The NOTES' simulation (drive.py): the largest line below 20 kHz that is not a harmonic (±8 bins) or DC, dB re the fundamental. */
    double worstAlias (const std::vector<double>& y, double f0, double rate)
    {
        constexpr int order = 16, n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> buffer (2 * (size_t) n, 0.0f);

        for (int i = 0; i < n; ++i)
        {
            const auto t = 2.0 * std::numbers::pi * i / (n - 1);
            const auto w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t);
            buffer[(size_t) i] = (float) (y[(size_t) i] * w);
        }

        fft.performFrequencyOnlyForwardTransform (buffer.data());
        const auto top = *std::max_element (buffer.begin(), buffer.begin() + n / 2);

        std::vector<bool> masked ((size_t) n / 2, false);
        for (int b = 0; b < 8; ++b)
            masked[(size_t) b] = true;
        for (int h = 1; h * f0 < rate / 2.0; ++h)
        {
            const auto b = (int) std::lround (h * f0 * n / rate);
            for (int j = std::max (b - 8, 0); j <= std::min (b + 8, n / 2 - 1); ++j)
                masked[(size_t) j] = true;
        }

        auto worst = 0.0f;
        for (int b = 0; b < n / 2; ++b)
            if (! masked[(size_t) b] && (double) b * rate / n < 20000.0)
                worst = std::max (worst, buffer[(size_t) b]);

        return toDb ((double) worst / (double) top);
    }

    struct AliasRow
    {
        double f0, driveDb;
        double naive, adaa, twiceNaive, twiceAdaa;      // the NOTES' simulation, dB
    };

    constexpr std::array<AliasRow, 7> simulation { {
        { 1000.0, 24.0, -57.8, -63.9, -122.6, -118.8 },
        { 1000.0, 36.0, -32.1, -38.1, -53.3, -66.0 },
        { 2500.0, 12.0, -78.8, -87.7, -125.4, -134.3 },
        { 2500.0, 24.0, -30.3, -38.5, -61.1, -74.4 },
        { 2500.0, 36.0, -22.9, -30.9, -33.0, -46.1 },
        { 5000.0, 12.0, -41.0, -53.1, -94.2, -101.3 },
        { 5000.0, 24.0, -19.5, -29.8, -37.2, -56.1 },
    } };

    struct Measured
    {
        double naive, adaa, twiceNaive, twiceAdaa;
    };

    Measured measureRow (const AliasRow& row)
    {
        constexpr double rate = 48000.0;
        constexpr int n = 1 << 16, settle = 4096;
        const auto f0 = std::round (row.f0 * n / rate) * rate / n;
        const auto d = std::pow (10.0, row.driveDb / 20.0);

        std::vector<double> x (n + settle);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = 0.5 * std::sin (2.0 * std::numbers::pi * f0 * (double) i / rate);

        auto tail = [&] (const std::vector<double>& y) { return std::vector<double> (y.end() - n, y.end()); };

        std::vector<double> naive (x.size()), adaa (x.size()), twiceNaive (x.size()), twiceAdaa (x);
        AntiderivativeTanh shaper;
        myzel::dsp::Oversampler2x os;
        for (size_t i = 0; i < x.size(); ++i)
        {
            naive[i] = driveCurve (x[i], d);
            adaa[i] = shaper.process (x[i], d);
            double a, b;
            os.upsample (x[i], a, b);
            twiceNaive[i] = os.downsample (driveCurve (a, d), driveCurve (b, d));
        }

        Drive drive;
        drive.reset();
        const std::vector<double> drives (64, d);
        for (size_t i = 0; i < twiceAdaa.size(); i += 64)
            drive.process (twiceAdaa.data() + i, (int) std::min<size_t> (64, twiceAdaa.size() - i), 0, drives.data());

        return { worstAlias (tail (naive), f0, rate), worstAlias (tail (adaa), f0, rate),
                 worstAlias (tail (twiceNaive), f0, rate), worstAlias (tail (twiceAdaa), f0, rate) };
    }
} // namespace

TEST_CASE ("Drive: the curve tends to x as d -> 0 and keeps full scale at full scale", "[drive]")
{
    for (auto x : { -1.0, -0.5, -1.0e-3, 0.0, 1.0e-6, 0.3, 0.9 })
    {
        REQUIRE (std::abs (driveCurve (x, 1.0e-4) - x) < 1.0e-8);
        REQUIRE (std::abs (driveCurve (-x, 5.0) + driveCurve (x, 5.0)) < 1.0e-15);
    }

    for (auto u : { 0.01, 0.1, 0.5, 1.0 })
    {
        const auto d = driveFactor (u);
        REQUIRE (std::abs (driveCurve (1.0, d) - 1.0) < 1.0e-15);
        REQUIRE (std::abs (driveCurve (-1.0, d) + 1.0) < 1.0e-15);
    }

    // d = 63·u²: the small-signal gain d/tanh d reaches about +36 dB at u = 1.
    REQUIRE (juce::exactlyEqual (driveFactor (1.0), 63.0));
    REQUIRE (std::abs (toDb (driveCurve (1.0e-9, 63.0) / 1.0e-9) - 35.99) < 0.01);
}

TEST_CASE ("Drive: log cosh is accurate near 0 and cannot overflow", "[drive]")
{
    for (auto v : { 1.0e-12, 1.0e-6, 1.0e-3, 0.1, 0.7, 0.999, 1.0, 1.5, 10.0, 40.0 })
    {
        // Below 1 the log1p form in long double: there cosh (v) rounds away the digits that matter.
        const auto lv = (long double) v, half = std::sinh (0.5L * lv);
        const auto reference = (double) (v < 1.0 ? std::log1p (2.0L * half * half) : std::log (std::cosh (lv)));
        REQUIRE (std::abs (logCosh (v) - reference) <= 4.0 * std::numeric_limits<double>::epsilon() * std::max (reference, 1.0e-300));
        REQUIRE (juce::exactlyEqual (logCosh (-v), logCosh (v)));
    }

    REQUIRE (std::isfinite (logCosh (1.0e4)));
    REQUIRE (std::abs (logCosh (1.0e4) - (1.0e4 - std::numbers::ln2)) < 1.0e-9);
}

TEST_CASE ("Drive: the ADAA is the mean of the curve over each step, the midpoint below 1e-5", "[drive]")
{
    const auto d = GENERATE (0.5, 4.0, 63.0);
    AntiderivativeTanh shaper;
    shaper.reset();

    // G(x) = log cosh (d·x)/(d·tanh d), in long double for the reference.
    auto G = [d] (long double x) { return std::log (std::cosh ((long double) d * x)) / ((long double) d * std::tanh ((long double) d)); };

    myzel::dsp::Rng rng (11);
    double previous = 0.0;
    auto worst = 0.0;

    for (int i = 0; i < 20000; ++i)
    {
        // Big steps, small steps and repeats.
        const auto x = i % 3 == 0 ? (double) rng.bipolar() : previous + (i % 3 == 1 ? 1.0e-3 : 1.0e-7) * (double) rng.bipolar();
        const auto y = shaper.process (x, d);
        const auto dx = x - previous;
        const auto expected = std::abs (dx) < 1.0e-5
                                  ? std::tanh (d * 0.5 * (x + previous)) / std::tanh (d)
                                  : (double) ((G (x) - G (previous)) / (long double) dx);

        // The double ADAA loses log10 (1/|dx|) digits to the difference; scale the error by |dx|.
        worst = std::max (worst, std::abs (y - expected) * std::min (1.0, std::abs (dx)) );
        previous = x;
    }

    INFO ("d " << d << ": worst error × step " << worst);
    REQUIRE (worst < 1.0e-13);
}

TEST_CASE ("Drive: the ADAA is continuous across its 1e-5 switch", "[drive]")
{
    for (auto d : { 0.5, 4.0, 63.0 })
    {
        for (auto x0 : { -0.9, -0.01, 0.0, 0.02, 0.5 })
        {
            AntiderivativeTanh a, b;
            a.reset();
            b.reset();
            a.process (x0, d);
            b.process (x0, d);
            const auto below = a.process (x0 + 0.99e-5, d);
            const auto above = b.process (x0 + 1.01e-5, d);
            INFO ("d " << d << " x " << x0);
            REQUIRE (std::abs (below - above) < 1.0e-6 * std::max (1.0, d));
        }
    }
}

TEST_CASE ("Drive: the aliasing rows of the NOTES' simulation, through the real stage", "[drive]")
{
    // 1× naive and 1× ADAA repeat the simulation's arithmetic, so they match within 3 dB. The 2×
    // columns ran SciPy's long FIR in the simulation; the stage runs the IIR half-band of
    // common/dsp/Oversampler2x.h, which the M1 measurement takes over: 2× + ADAA must stay within
    // 3 dB of the simulation or better.
    std::printf ("\nDrive aliasing at 48 kHz, sine 0.5, worst non-harmonic line below 20 kHz (dB re fundamental)\n");
    std::printf ("%7s %6s | %8s %8s %8s %8s | simulation %8s %8s %8s %8s\n", "f0", "drive", "naive", "ADAA1", "2x", "2x+ADAA",
                 "naive", "ADAA1", "2x", "2x+ADAA");

    for (const auto& row : simulation)
    {
        const auto m = measureRow (row);
        std::printf ("%7.0f %6.0f | %8.1f %8.1f %8.1f %8.1f | %19.1f %8.1f %8.1f %8.1f\n", row.f0, row.driveDb, m.naive, m.adaa,
                     m.twiceNaive, m.twiceAdaa, row.naive, row.adaa, row.twiceNaive, row.twiceAdaa);

        INFO ("f0 " << row.f0 << " drive " << row.driveDb << " dB");
        CHECK (std::abs (m.naive - row.naive) <= 3.0);
        CHECK (std::abs (m.adaa - row.adaa) <= 3.0);
        CHECK (m.twiceAdaa <= row.twiceAdaa + 3.0);
    }
}

TEST_CASE ("Drive: switching on and off crossfades the two paths over 2 ms", "[drive][voice]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    VoiceRig rig (rate);
    rig.start();
    REQUIRE_FALSE (rig.voice.driving());

    const auto x = sine (220.0, 0.5, rate, (int) (0.2 * rate));
    Samples l, r;

    // On at 50 ms, off at 120 ms, on the tick grid; a light drive keeps the click metric readable.
    const auto on = (int) (0.05 * rate) / 16 * 16, off = (int) (0.12 * rate) / 16 * 16;
    rig.runFrom (x, l, r, 0, on);
    rig.control.drive = 0.1f;
    rig.runFrom (x, l, r, on, off - on);
    REQUIRE (rig.voice.driving());
    const auto mid = rig.voice.driveAmount();
    rig.control.drive = 0.0f;
    rig.runFrom (x, l, r, off, (int) x.size() - off);
    REQUIRE_FALSE (rig.voice.driving());

    REQUIRE (std::abs (mid - driveFactor ((double) 0.1f)) < 1.0e-12);

    // Before: the dry signal itself; after the fade out: the dry signal again.
    const auto fade = (int) std::lround (0.002 * rate);
    for (int i = 0; i < on; ++i)
        REQUIRE (juce::exactlyEqual (l[(size_t) i], x[(size_t) i]));
    for (int i = off + fade; i < (int) x.size(); ++i)
        REQUIRE (juce::exactlyEqual (l[(size_t) i], x[(size_t) i]));

    const auto rms = 0.5 / std::sqrt (2.0);
    const auto crestOn = clickCrestDb (l, on - (int) (0.005 * rate), on + fade + (int) (0.05 * rate), rms);
    const auto crestOff = clickCrestDb (l, off - (int) (0.005 * rate), off + fade + (int) (0.05 * rate), rms);
    INFO ("crest on " << crestOn << " dB, off " << crestOff << " dB at " << rate);
    CHECK (crestOn <= -60.0);
    CHECK (crestOff <= -60.0);
}
