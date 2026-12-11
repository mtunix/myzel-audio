// The engines, their delays and the latency (PLAN.md, Latency; src/dsp/clip/NOTES.md, The
// recommended oversampler, Latency).

#include "support/ProcessorHelpers.h"

#include "dsp/chain/EngineDesign.h"
#include "dsp/clip/HalfBand.h"
#include "dsp/clip/Resampler.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <complex>
#include <numbers>

using namespace galena;
using namespace galena::testing;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr OversamplingFilter linearPhase = OversamplingFilter::linear, minimumPhase = OversamplingFilter::minimum;

    /** The chain's impulse response at a factor, through the processor: Hard, Ceiling 0 dB, below every knee. */
    std::vector<double> chainImpulse (OversamplingFilter filter, int factorIndex, double rate, int length)
    {
        GalenaProcessor p;
        setParam (p, params::mode, 0.0f);
        p.getOversampling().setLive (factorIndex);
        p.getOversampling().setFilter (filter);
        p.prepareToPlay (rate, 512);

        constexpr float scale = 1.0f / 1024.0f;
        juce::AudioBuffer<float> in (1, length);
        in.clear();
        in.setSample (0, 0, scale);
        REQUIRE (p.setBusesLayout (layout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())));
        p.prepareToPlay (rate, 512);
        const auto out = run (p, in, { 512 });

        std::vector<double> h ((size_t) length);
        for (int i = 0; i < length; ++i)
            h[(size_t) i] = out.getSample (0, i) / scale;
        return h;
    }
}

TEST_CASE ("Engines: the oversampled rate is capped at 1.6 MHz", "[engine][latency]")
{
    using dsp::design::maxFactorIndex;
    CHECK (maxFactorIndex (44100.0) == 5);
    CHECK (maxFactorIndex (48000.0) == 5);
    CHECK (maxFactorIndex (50000.0) == 5);
    CHECK (maxFactorIndex (88200.0) == 4);
    CHECK (maxFactorIndex (96000.0) == 4);
    CHECK (maxFactorIndex (176400.0) == 3);
    CHECK (maxFactorIndex (192000.0) == 3);
    CHECK (maxFactorIndex (384000.0) == 2);
    CHECK (maxFactorIndex (1.0e6) == 0);
    CHECK (dsp::design::effectiveFactorIndex (5, 96000.0) == 4);
    CHECK (dsp::design::effectiveFactorIndex (5, 192000.0) == 3);
    CHECK (dsp::design::effectiveFactorIndex (2, 192000.0) == 2);
}

TEST_CASE ("Engines: the stages are Galena's, not JUCE's constructor's", "[engine]")
{
    using dsp::clip::transitionWidth;
    CHECK_THAT (transitionWidth (linearPhase, 1), WithinAbs (0.045, 1.0e-7));
    CHECK_THAT (transitionWidth (minimumPhase, 1), WithinAbs (0.045, 1.0e-7));
    for (int n = 2; n <= 5; ++n)
        CHECK_THAT (transitionWidth (linearPhase, n), WithinAbs (0.25, 1.0e-7));
    CHECK_THAT (transitionWidth (minimumPhase, 2), WithinAbs (0.245925, 1.0e-6));
    CHECK_THAT (transitionWidth (minimumPhase, 3), WithinAbs (0.3479625, 1.0e-6));
    CHECK_THAT (transitionWidth (minimumPhase, 4), WithinAbs (0.39898125, 1.0e-6));
    CHECK_THAT (transitionWidth (minimumPhase, 5), WithinAbs (0.424490625, 1.0e-6));

    for (int i = 1; i < numOversamplingFactors; ++i)
    {
        const auto os = dsp::clip::makeResampler (linearPhase, i, 64);
        CHECK (os->factor() == oversamplingFactor (i));
    }
}

TEST_CASE ("Engines: Linear's half-band taps meet their stop bands", "[engine]")
{
    // NOTES.md, Linear's own stages: −116.04 dB (stage 1) and −136.07 dB (inner stages) as float taps.
    const auto check = [] (const auto& outer, double tw, double stopDb)
    {
        const auto p = outer.size();
        std::vector<double> h (4 * p - 1, 0.0);
        for (size_t i = 0; i < p; ++i)
            h[2 * i] = h[h.size() - 1 - 2 * i] = (double) outer[i];
        h[2 * p - 1] = 0.5;

        auto worstStop = -400.0, worstPass = 0.0;
        for (int i = 0; i <= 8000; ++i)
        {
            const auto f = 0.5 * i / 8000.0;
            std::complex<double> sum;
            for (size_t n = 0; n < h.size(); ++n)
                sum += h[n] * std::polar (1.0, -2.0 * std::numbers::pi * f * (double) n);   // libc++: no negative magnitude
            const auto db = 20.0 * std::log10 (std::abs (sum));
            if (f >= 0.25 + tw / 2.0)
                worstStop = std::max (worstStop, db);
            if (f <= 0.25 - tw / 2.0)
                worstPass = std::max (worstPass, std::abs (db));
        }
        INFO ("taps " << h.size() << ": stop band " << worstStop << " dB, passband " << worstPass << " dB");
        CHECK (worstStop <= stopDb);
        CHECK (worstPass <= 1.0e-4);
    };
    check (dsp::clip::halfBandFirst, dsp::clip::transitionWidth (linearPhase, 1), -115.9);
    check (dsp::clip::halfBandInner, dsp::clip::transitionWidth (linearPhase, 2), -135.9);
    CHECK (dsp::clip::HalfBand<dsp::clip::halfBandFirst>::taps == 159);
    CHECK (dsp::clip::HalfBand<dsp::clip::halfBandInner>::taps == 31);
}

TEST_CASE ("Engines: D(M) per factor and filter, as NOTES measured", "[engine][latency]")
{
    using dsp::design::engineDelay;

    // Linear: the resampler's delay plus the curve stage's, a multiple of 1/M (NOTES.md, Latency).
    const double linear[] { 0.0, 81.0, 87.25, 90.625, 92.3125, 93.15625 };
    for (int i = 0; i < numOversamplingFactors; ++i)
    {
        INFO ("factor index " << i);
        CHECK_THAT (engineDelay (linearPhase, i, 48000.0), WithinAbs (linear[i], 1.0e-9));
        const auto inOversampled = engineDelay (linearPhase, i, 48000.0) * oversamplingFactor (i);
        CHECK_THAT (inOversampled, WithinAbs (std::round (inOversampled), 1.0e-9));
    }

    // Minimum: the group delay at 100 Hz, 48 kHz (NOTES: 6.087, 6.188, 6.363, 6.454, 6.461).
    const double minimum[] { 0.0, 6.087, 6.188, 6.363, 6.454, 6.461 };
    for (int i = 0; i < numOversamplingFactors; ++i)
    {
        INFO ("factor index " << i);
        CHECK_THAT (engineDelay (minimumPhase, i, 48000.0), WithinAbs (minimum[i], 0.002));
    }

    // Linear's impulse response has the same delay at every frequency.
    for (int i = 1; i < numOversamplingFactors; ++i)
        for (const auto f : { 100.0, 1000.0, 10000.0 })
            CHECK_THAT (dsp::design::groupDelay (dsp::design::impulseResponse (linearPhase, i), f, 48000.0),
                        WithinAbs (engineDelay (linearPhase, i, 48000.0), 1.0e-3));
}

TEST_CASE ("Engines: the latency per filter and rate is the table's", "[engine][latency]")
{
    // PLAN.md, Latency: Linear 94 / 93 / 91, Minimum 7.
    for (const auto rate : { 44100.0, 48000.0 })
        CHECK (dsp::GalenaChain::latencySamples (linearPhase, rate) == 94);
    for (const auto rate : { 88200.0, 96000.0 })
        CHECK (dsp::GalenaChain::latencySamples (linearPhase, rate) == 93);
    for (const auto rate : { 176400.0, 192000.0 })
        CHECK (dsp::GalenaChain::latencySamples (linearPhase, rate) == 91);
    for (const auto rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        CHECK (dsp::GalenaChain::latencySamples (minimumPhase, rate) == 7);
}

TEST_CASE ("Engines: the pads put every engine at T", "[engine][latency]")
{
    // NOTES.md, Latency: 27 oversampled samples of pad at 4× … 32× (Linear, 48 kHz); Minimum 2, 3, 5, 9, 17.
    const int linearPads[] { 94 * 1, 13 * 2, 27, 27, 27, 27 };
    const int minimumPads[] { 7, 2, 3, 5, 9, 17 };
    for (int i = 0; i < numOversamplingFactors; ++i)
    {
        INFO ("factor index " << i);
        const auto l = dsp::design::planFor (linearPhase, i, 48000.0);
        const auto m = dsp::design::planFor (minimumPhase, i, 48000.0);
        CHECK (l.padHost * oversamplingFactor (i) + l.padOversampled == linearPads[i]);
        CHECK (m.padHost * oversamplingFactor (i) + m.padOversampled == minimumPads[i]);
        CHECK (l.padOversampled < oversamplingFactor (i));
        CHECK (m.padOversampled < oversamplingFactor (i));
        CHECK_THAT (l.delay + (double) linearPads[i] / oversamplingFactor (i), WithinAbs (94.0, 1.0e-9));
    }

    // The curve reads the Ceiling the up path delayed: 4×, Linear, 48 kHz: 6.75 + 43.25 + 0.75 = 50.75.
    CHECK (dsp::design::planFor (linearPhase, 2, 48000.0).curveDelay == 50);
    CHECK_THAT (dsp::design::planFor (linearPhase, 2, 48000.0).curvePhase, WithinAbs (-0.75, 1.0e-9));
    CHECK (dsp::design::planFor (linearPhase, 0, 48000.0).curveDelay == 94);
}

TEST_CASE ("Engines: the curve's Ceiling is readable one sample either side of the block", "[engine][latency]")
{
    // CurveStage reads c[j − 1] … c[j + 1] of the stream the chain delays by curveDelay: it must be ≥ 1.
    for (const auto rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (const auto filter : { linearPhase, minimumPhase })
            for (int i = 1; i <= dsp::design::maxFactorIndex (rate); ++i)
            {
                INFO (rate << " Hz, factor index " << i);
                const auto plan = dsp::design::planFor (filter, i, rate);
                CHECK (plan.curveDelay >= 1);
                CHECK (plan.curvePhase > -1.0);
                CHECK (plan.curvePhase <= 0.0);
            }
}

TEST_CASE ("Engines: every engine through the chain is the same delay T", "[engine][latency]")
{
    // Linear: a pure delay of T at every frequency; Minimum: T within 0.1 samples at 100 Hz.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr int length = 8192;

    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (const auto filter : { linearPhase, minimumPhase })
            for (int i = 0; i <= dsp::design::maxFactorIndex (rate); ++i)
            {
                INFO (rate << " Hz, " << (filter == linearPhase ? "Linear" : "Minimum") << ", factor index " << i);
                const auto t = dsp::GalenaChain::latencySamples (filter, rate);
                const auto h = chainImpulse (filter, i, rate, length);
                const auto at100 = dsp::design::groupDelay (h, 100.0, rate);
                if (filter == linearPhase)
                {
                    CHECK_THAT (at100, WithinAbs (t, 1.0e-3));
                    CHECK_THAT (dsp::design::groupDelay (h, 10000.0, rate), WithinAbs (t, 1.0e-3));
                }
                else
                {
                    CHECK_THAT (at100, WithinAbs (t, 0.1));
                }

                // Off is the input delayed by T, exactly.
                if (i == 0)
                    for (int n = 0; n < length; ++n)
                        REQUIRE (juce::exactlyEqual (h[(size_t) n], n == t ? 1.0 : 0.0));
            }
}

TEST_CASE ("Engines: the resamplers' passband and rejection", "[engine]")
{
    // NOTES.md, The recommended oversampler: Linear ±0.0001 dB to 20 kHz; the curve stage's L·C within
    // ±0.0072 dB (2×), ±0.0019 (4×), ±0.0001 from 8× at 44.1 kHz.
    const double limits[] { 0.0, 0.0075, 0.002, 0.0002, 0.0002, 0.0002 };
    for (const auto filter : { linearPhase, minimumPhase })
        for (int i = 1; i < numOversamplingFactors; ++i)
        {
            const auto& h = dsp::design::impulseResponse (filter, i);
            auto worst = 0.0;
            for (double f = 20.0; f <= 20000.0; f *= 1.02)
            {
                std::complex<double> sum;
                const auto w = 2.0 * std::numbers::pi * f / 44100.0;
                for (size_t n = 0; n < h.size(); ++n)
                    sum += h[n] * std::polar (1.0, -w * (double) n);   // libc++: no negative magnitude
                worst = std::max (worst, std::abs (20.0 * std::log10 (std::abs (sum))));
            }
            INFO ((filter == linearPhase ? "Linear" : "Minimum") << ", factor index " << i << ": " << worst << " dB");
            CHECK (worst <= limits[i]);
        }
}

TEST_CASE ("Engines: warm-up lengths are finite and short", "[engine]")
{
    for (const auto filter : { linearPhase, minimumPhase })
        for (int i = 1; i < numOversamplingFactors; ++i)
        {
            const auto w = dsp::design::warmUpSamples (filter, i);
            INFO ((filter == linearPhase ? "Linear" : "Minimum") << ", factor index " << i << ": " << w);
            CHECK (w > 0);
            CHECK (w < 2048);
        }
}
