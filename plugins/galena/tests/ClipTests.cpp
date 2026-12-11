// The curves, their antiderivatives and ADAA, the pre-filters and the curve stage
// (src/dsp/clip/NOTES.md, The curves, Antialiasing, Pre-filters).

#include "dsp/clip/Adaa.h"
#include "dsp/clip/CurveStage.h"
#include "dsp/clip/HalfBand.h"
#include "dsp/clip/PreFilters.h"
#include "support/AdaaCheck.h"
#include "support/AdaaReference.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <random>
#include <vector>

using namespace galena;
using namespace galena::dsp::clip;
using namespace galena::measure::adaa;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr Mode allModes[] { Mode::hard, Mode::soft, Mode::smooth, Mode::warm };

    const char* nameOf (Mode m)
    {
        switch (m)
        {
            case Mode::hard: return "Hard";
            case Mode::soft: return "Soft";
            case Mode::smooth: return "Smooth";
            case Mode::warm: return "Warm";
        }
        return "?";
    }
}

TEST_CASE ("Clip: the curves' table, continuity and bound", "[clip]")
{
    // NOTES.md, The curves: g(1) = 1 − (1 − t)/4.
    CHECK (juce::exactlyEqual (g (shapeOf (Mode::hard), 1.0), 1.0));
    CHECK_THAT (g (shapeOf (Mode::soft), 1.0), WithinAbs (0.875, 1.0e-15));
    CHECK_THAT (g (shapeOf (Mode::smooth), 1.0), WithinAbs (0.8125, 1.0e-15));
    CHECK_THAT (20.0 * std::log10 (0.875), WithinAbs (-1.160, 0.001));
    CHECK_THAT (20.0 * std::log10 (0.8125), WithinAbs (-1.804, 0.001));
    CHECK_THAT (20.0 * std::log10 (softSide.e), WithinAbs (3.522, 0.001));
    CHECK_THAT (20.0 * std::log10 (smoothSide.e), WithinAbs (4.861, 0.001));

    // Ge and G2e (NOTES.md, Antiderivatives).
    CHECK_THAT (hardSide.ge, WithinAbs (0.5, 1.0e-15));
    CHECK_THAT (hardSide.g2e, WithinAbs (1.0 / 6.0, 1.0e-15));
    CHECK_THAT (softSide.ge, WithinAbs (23.0 / 24.0, 1.0e-15));
    CHECK_THAT (softSide.g2e, WithinAbs (0.5208333, 1.0e-7));
    CHECK_THAT (smoothSide.ge, WithinAbs (1.15625, 1.0e-15));
    CHECK_THAT (smoothSide.g2e, WithinAbs (0.7526042, 1.0e-7));

    // Warm is Soft above and Smooth below.
    CHECK (juce::exactlyEqual (g (shapeOf (Mode::warm), 0.9), g (shapeOf (Mode::soft), 0.9)));
    CHECK (juce::exactlyEqual (g (shapeOf (Mode::warm), -0.9), g (shapeOf (Mode::smooth), -0.9)));

    for (const auto m : allModes)
    {
        INFO (nameOf (m));
        const auto s = shapeOf (m);
        auto largestStep = 0.0, largestSlopeStep = 0.0;
        const auto h = 1.0e-4;
        auto previous = g (s, -6.0), previousSlope = 0.0;   // flat at −6
        for (auto u = -6.0 + h; u <= 6.0; u += h)
        {
            const auto value = g (s, u);
            REQUIRE (std::abs (value) <= 1.0);
            const auto slope = (value - previous) / h;
            REQUIRE (slope >= -1.0e-9);
            REQUIRE (slope <= 1.0 + 1.0e-9);
            largestStep = std::max (largestStep, std::abs (value - previous));
            if (m != Mode::hard)
                largestSlopeStep = std::max (largestSlopeStep, std::abs (slope - previousSlope));
            previous = value;
            previousSlope = slope;
        }
        CHECK (largestStep <= h * 1.0000001);
        if (m != Mode::hard)
            CHECK (largestSlopeStep < 1.0e-3);   // C¹: the slope never jumps
        CHECK (juce::exactlyEqual (g (s, 6.0), 1.0));
        CHECK (juce::exactlyEqual (g (s, -6.0), -1.0));
    }
}

TEST_CASE ("Clip: G and G2 are the antiderivatives of g", "[clip]")
{
    for (const auto m : allModes)
    {
        INFO (nameOf (m));
        const auto s = shapeOf (m);
        for (auto u = -5.3; u <= 4.0; u += 0.37)
        {
            const auto first = integrate (s, std::min<Real> (0, u), std::max<Real> (0, u), [] (Real) { return Real (1); });
            CHECK_THAT (G (s, u), WithinAbs ((double) (u >= 0 ? first : -first), 1.0e-14));

            // G2 = ∫₀ᵘ G: G is piecewise cubic in u, so Simpson on a fine split is exact to rounding.
            Real second = 0;
            const auto lo = std::min (0.0, u), hi = std::max (0.0, u);
            const auto steps = 4000;
            for (int k = 0; k < steps; ++k)
            {
                const Real u0 = lo + (hi - lo) * k / steps, u1 = lo + (hi - lo) * (k + 1) / steps;
                second += (u1 - u0) / 6 * (G (s, (double) u0) + 4 * G (s, (double) ((u0 + u1) / 2)) + G (s, (double) u1));
            }
            CHECK_THAT (G2 (s, u), WithinAbs ((double) (u >= 0 ? second : -second), 1.0e-9));
        }
    }
}

TEST_CASE ("Clip: first-order ADAA against the exact mean", "[clip][adaa]")
{
    // Spacings either side of ε1 = 10⁻⁶ included, where the quotient is worst conditioned.
    for (const auto m : allModes)
    {
        INFO (nameOf (m));
        const auto e = galena::measure::adaa1Errors (m);
        INFO ("uniform " << e.uniform << ", near the boundaries " << e.nearBoundaries << ", spacings about eps1 " << e.nearEpsilon << ", largest |value| "
                         << e.largest);
        CHECK (e.largest <= 1.0);
        CHECK (e.uniform <= 1.0e-12);
        CHECK (e.nearBoundaries <= 1.0e-5);
        CHECK (e.nearEpsilon <= 1.0e-5);
    }
}

TEST_CASE ("Clip: second-order ADAA against the exact simplex mean", "[clip][adaa]")
{
    // NOTES.md, Ill-conditioning: tolerance 10⁻⁵ against an exact reference, triples near t, e and
    // ±1 at small spacings, the fallback |d − a| < ε2, and every spacing either side of ε2.
    for (const auto m : allModes)
    {
        INFO (nameOf (m));
        const auto e = galena::measure::adaa2Errors (m);
        INFO ("uniform " << e.uniform << ", near " << e.nearBoundaries << ", fallback " << e.fallback << ", spacings about eps2 " << e.nearEpsilon
                         << ", largest |value| " << e.largest);
        CHECK (e.largest <= 1.0);
        CHECK (e.uniform <= 1.0e-9);
        CHECK (e.nearBoundaries <= 1.0e-5);
        CHECK (e.fallback <= 1.0e-5);
        CHECK (e.nearEpsilon <= 1.0e-5);
    }
}

TEST_CASE ("Clip: the knee shortcuts equal the general formula", "[clip][adaa]")
{
    for (const auto m : { Mode::soft, Mode::smooth, Mode::warm })
    {
        INFO (nameOf (m));
        const auto s = shapeOf (m);
        myzel::testing::PortableRandom rng (31u);
        for (const auto positive : { true, false })
        {
            const auto& side = positive ? s.pos : s.neg;
            const auto knee = [&rng, &side] { return rng.uniform (side.t + 0.01, side.e - 0.01); };
            for (int k = 0; k < 2000; ++k)
            {
                const auto sign = positive ? 1.0 : -1.0;
                const auto a = sign * knee(), b = sign * knee(), d = sign * knee();
                CHECK_THAT (kneeMean1 (side, positive, a, b), WithinAbs ((double) adaa1Ref (s, a, b), 1.0e-14));
                CHECK_THAT (kneeMean2 (side, positive, a, b, d), WithinAbs ((double) adaa2Ref (s, a, b, d), 1.0e-14));
            }
        }
    }
}

TEST_CASE ("Clip: the pre-filters sum to 1, are symmetric and flatten ADAA's droop", "[clip]")
{
    auto sum = 0.0;
    for (size_t k = 0; k < c8.size(); ++k)
    {
        sum += c8[k];
        CHECK (juce::exactlyEqual (c8[k], c8[c8.size() - 1 - k]));
    }
    CHECK_THAT (sum, WithinAbs (1.0, 1.0e-9));

    for (const auto& taps : c5)
    {
        sum = 0.0;
        for (size_t k = 0; k < taps.size(); ++k)
        {
            sum += taps[k];
            CHECK (juce::exactlyEqual (taps[k], taps[taps.size() - 1 - k]));
        }
        CHECK_THAT (sum, WithinAbs (1.0, 1.0e-9));
    }

    // |L·C| to 20 kHz at 44.1 kHz · M (NOTES.md, Pre-filters: ±0.00717, ±0.00181, ±0.000026, < 10⁻⁶ dB).
    const auto response = [] (const std::vector<double>& taps, double f, double rate)
    {
        std::complex<double> h;
        for (size_t k = 0; k < taps.size(); ++k)
            h += taps[k] * std::polar (1.0, -2.0 * std::numbers::pi * f / rate * (double) k);   // libc++: no negative magnitude
        return 20.0 * std::log10 (std::abs (h));
    };
    const auto convolve = [] (const std::vector<double>& a, const std::vector<double>& b)
    {
        std::vector<double> c (a.size() + b.size() - 1, 0.0);
        for (size_t i = 0; i < a.size(); ++i)
            for (size_t j = 0; j < b.size(); ++j)
                c[i + j] += a[i] * b[j];
        return c;
    };

    const double limits[] { 0.0, 0.0072, 0.00182, 0.00003, 0.000002, 0.000002 };
    for (int index = 1; index < 6; ++index)
    {
        const auto combined = index == 1 ? convolve ({ c8.begin(), c8.end() }, { 0.5, 0.5 })
                                         : convolve ({ c5For (index).begin(), c5For (index).end() }, { 1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0 });
        auto worst = 0.0;
        for (auto f = 10.0; f <= 20000.0; f += 10.0)
            worst = std::max (worst, std::abs (response (combined, f, 44100.0 * oversamplingFactor (index))));
        INFO ("factor index " << index << ": " << worst << " dB");
        CHECK (worst <= limits[index]);
    }
}

TEST_CASE ("Clip: with a Ceiling phase the curve reads c on the line between host samples", "[clip]")
{
    for (int index = 1; index < numOversamplingFactors; ++index)
        for (const auto m : allModes)
        {
            INFO (nameOf (m) << ", factor index " << index);
            const auto factor = oversamplingFactor (index);
            constexpr int n = 256;
            constexpr double phase = -0.375;
            CurveStage moving, held;
            for (auto* s : { &moving, &held })
            {
                s->prepare (index);
                s->setPad (std::min (3, factor - 1));
            }
            moving.setCeilingPhase (phase);
            StageScratch scratch;
            scratch.allocate (n * factor);

            std::mt19937 rng (43u + (unsigned) index);
            std::uniform_real_distribution<float> hot (-8.0f, 8.0f), level (0.06f, 1.0f);
            std::vector<float> x ((size_t) (n * factor)), copy, ceiling ((size_t) n + 2);
            CurveBlend blend;
            blend.to = m;

            for (int block = 0; block < 40; ++block)
            {
                // Every third block a Ceiling that jumps every host sample, else a constant one.
                const auto jumping = block % 3 == 0;
                const auto still = level (rng);
                for (auto& c : ceiling)
                    c = jumping ? level (rng) : still;
                for (auto& v : x)
                    v = hot (rng);
                copy = x;
                const auto* c = ceiling.data() + 1;
                moving.process (x.data(), c, n, blend, nullptr, scratch);
                held.process (copy.data(), c, n, blend, nullptr, scratch);

                for (int j = 0; j < n; ++j)
                    for (int k = 0; k < factor; ++k)
                    {
                        const auto i = (size_t) (j * factor + k);
                        const auto p = phase + (double) k / factor;
                        const auto bound = p < 0.0 ? c[j] + (c[j] - (double) c[j - 1]) * p : c[j] + ((double) c[j + 1] - c[j]) * p;
                        REQUIRE (std::abs (x[i]) <= bound * (1.0 + 1.0e-6));
                        // A constant Ceiling reads as held: the same samples, once the history agrees.
                        if (! jumping && block > 1 && j > 1)
                            REQUIRE_FALSE (std::abs (x[i] - copy[i]) > 0.0f);
                    }
            }
        }
}

TEST_CASE ("Clip: the curve stage stays under each sample's Ceiling and is L below the knee", "[clip]")
{
    for (int index = 0; index < numOversamplingFactors; ++index)
        for (const auto m : allModes)
        {
            INFO (nameOf (m) << ", factor index " << index);
            const auto factor = oversamplingFactor (index);
            constexpr int n = 256;
            CurveStage stage;
            stage.prepare (index);
            stage.setPad (index > 0 ? std::min (3, factor - 1) : 0);
            StageScratch scratch;
            scratch.allocate (n * factor);

            std::mt19937 rng (41u + (unsigned) index);
            std::uniform_real_distribution<float> hot (-8.0f, 8.0f), level (0.06f, 1.0f);
            std::vector<float> x ((size_t) (n * factor)), linear ((size_t) (n * factor)), ceiling ((size_t) n);
            CurveBlend blend;
            blend.to = m;

            for (int block = 0; block < 40; ++block)
            {
                // A Ceiling that jumps every host sample: the bound holds per sample whatever it does.
                for (auto& c : ceiling)
                    c = level (rng);
                for (auto& v : x)
                    v = hot (rng);
                stage.process (x.data(), ceiling.data(), n, blend, linear.data(), scratch);
                for (int i = 0; i < n * factor; ++i)
                    REQUIRE (std::abs (x[(size_t) i]) <= ceiling[(size_t) (i / factor)]);
            }

            // Small signals: y is L exactly, so Delta's L − y is exactly 0.
            stage.reset();
            std::uniform_real_distribution<float> small (-0.05f, 0.05f);
            std::fill (ceiling.begin(), ceiling.end(), 1.0f);
            for (int block = 0; block < 10; ++block)
            {
                for (auto& v : x)
                    v = small (rng);
                const auto input = x;
                stage.process (x.data(), ceiling.data(), n, blend, linear.data(), scratch);
                for (size_t i = 0; i < x.size(); ++i)
                {
                    REQUIRE (juce::exactlyEqual (x[i], linear[i]));
                    if (index == 0)
                        REQUIRE (juce::exactlyEqual (x[i], input[i]));
                }
            }
        }
}

TEST_CASE ("Clip: a mode crossfade stays under the Ceiling and lands on the new curve", "[clip]")
{
    constexpr int n = 128, factor = 4;
    CurveStage stage, reference;
    stage.prepare (2);
    reference.prepare (2);
    StageScratch scratch;
    scratch.allocate (n * factor);

    std::mt19937 rng (51u);
    std::uniform_real_distribution<float> hot (-4.0f, 4.0f);
    std::vector<float> x ((size_t) (n * factor)), ceiling ((size_t) n, 0.5f), weights ((size_t) n + 1);
    for (size_t i = 0; i <= (size_t) n; ++i)
        weights[i] = (float) i / n;

    CurveBlend fade { Mode::warm, Mode::hard, weights.data(), true }, steady { Mode::warm };
    for (auto& v : x)
        v = hot (rng);
    auto copy = x;
    stage.process (x.data(), ceiling.data(), n, fade, nullptr, scratch);
    reference.process (copy.data(), ceiling.data(), n, steady, nullptr, scratch);

    for (const auto v : x)
        REQUIRE (std::abs (v) <= 0.5f);
    // The block's last host sample has weight 1 on its last oversampled sample.
    CHECK (juce::exactlyEqual (x.back(), copy.back()));
}

TEST_CASE ("Clip: the half-band stages equal direct convolution in any block sizes", "[clip]")
{
    const auto check = [] (auto& whole, auto& pieces, const auto& outer)
    {
        const auto p = outer.size();
        std::vector<double> h (4 * p - 1, 0.0);
        for (size_t i = 0; i < p; ++i)
            h[2 * i] = h[h.size() - 1 - 2 * i] = (double) outer[i];
        h[2 * p - 1] = 0.5;

        constexpr int n = 1000;
        std::mt19937 rng (47);
        std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
        std::vector<float> x (n), w (2 * n);
        for (auto& v : x)
            v = dist (rng);
        for (auto& v : w)
            v = dist (rng);

        // Up: 2 · (h * x zero-stuffed); down: (h * w) at the even samples.
        std::vector<double> upRef (2 * n, 0.0), downRef (n, 0.0);
        for (int m = 0; m < 2 * n; ++m)
            for (size_t j = 0; j < h.size(); ++j)
                if (const auto k = m - (int) j; k >= 0 && k % 2 == 0)
                    upRef[(size_t) m] += 2.0 * h[j] * (double) x[(size_t) (k / 2)];
        for (int i = 0; i < n; ++i)
            for (size_t j = 0; j < h.size(); ++j)
                if (const auto k = 2 * i - (int) j; k >= 0)
                    downRef[(size_t) i] += h[j] * (double) w[(size_t) k];

        std::vector<float> up (2 * n), down (n), upPieces (2 * n), downPieces (n);
        whole.up (0, x.data(), n, up.data());
        whole.down (1, w.data(), n, down.data());
        const int sizes[] { 1, 7, 333, 17, 64 };
        for (int pos = 0, s = 0; pos < n; ++s)
        {
            const auto len = std::min (sizes[s % 5], n - pos);
            pieces.up (0, x.data() + pos, len, upPieces.data() + 2 * pos);
            pieces.down (1, w.data() + 2 * pos, len, downPieces.data() + pos);
            pos += len;
        }

        auto upError = 0.0, downError = 0.0;
        for (int m = 0; m < 2 * n; ++m)
            upError = std::max (upError, std::abs ((double) up[(size_t) m] - upRef[(size_t) m]));
        for (int i = 0; i < n; ++i)
            downError = std::max (downError, std::abs ((double) down[(size_t) i] - downRef[(size_t) i]));
        INFO ("taps " << h.size() << ": up " << upError << ", down " << downError);
        CHECK (upError <= 1.0e-6);
        CHECK (downError <= 1.0e-6);
        CHECK (up == upPieces);
        CHECK (down == downPieces);
    };

    HalfBand<halfBandFirst> first, firstPieces;
    check (first, firstPieces, halfBandFirst);
    HalfBand<halfBandInner> inner, innerPieces;
    check (inner, innerPieces, halfBandInner);
}
