// The Passive's networks against ngspice, and the valve amplifier's solved curve.

#include "dsp/models/passive/PassiveControls.h"
#include "dsp/models/passive/PassiveTopology.h"
#include "dsp/models/passive/ValveAmpStage.h"
#include "dsp/models/passive/ValveCurve.h"
#include "models/passive/NgspiceReference.h"

#include "common/dsp/FloatCompare.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

using namespace viridian::dsp;
using namespace viridian::dsp::passive;

namespace
{
    using T = PassiveTopology;

    template <std::size_t N>
    double coordinate (const std::array<double, N>& values, int position)
    {
        const auto [low, high] = std::minmax_element (values.begin(), values.end());
        return (values[(size_t) position] - *low) / (*high - *low);
    }

    std::complex<double> at (const std::array<double, 6>& p, std::complex<double> s)
    {
        std::complex<double> sum;
        for (size_t i = p.size(); i-- > 0;)
            sum = sum * s + p[i];
        return sum;
    }

    /** The networks at a reference's setting, without the amplifier's make-up. */
    double responseDb (const reference::Setting& r, double hz)
    {
        std::array<double, T::numControls> c {};
        const auto& s = r.switches;
        for (size_t i = 0; i < 6; ++i)
            c[i] = r.pots[i];
        c[T::boostC] = coordinate (boostFarads, s[0]);
        c[T::attenC] = coordinate (attenFarads, s[0]);
        c[T::highC] = coordinate (highFarads, s[1]);
        c[T::highL] = coordinate (highHenries, s[1]);
        c[T::cutC] = coordinate (cutFarads, s[2]);
        c[T::dipL] = coordinate (dipHenries, s[3]);
        c[T::dipC] = coordinate (dipFarads, s[3]);
        c[T::lowTrim] = c[T::highTrim] = c[T::dipTrim] = 0.5;
        T::Polynomials p;
        T::evaluate (c.data(), p);
        std::complex<double> h { T::flatLoss() * p.gain };
        for (int b = 0; b < p.numBlocks; ++b)
            h *= at (p.blocks[(size_t) b].num, { 0.0, 2.0 * std::numbers::pi * hz / T::omegaRef })
                 / at (p.blocks[(size_t) b].den, { 0.0, 2.0 * std::numbers::pi * hz / T::omegaRef });
        return 20.0 * std::log10 (std::abs (h));
    }
}

TEST_CASE ("The networks are the netlists, against ngspice", "[passive]")
{
    auto worst = 0.0;
    for (const auto& r : reference::settings)
        for (size_t k = 0; k < r.db.size(); ++k)
            worst = std::max (worst, std::abs (responseDb (r, 20.0 * std::pow (10.0, (double) k / 10.0)) - r.db[k]));
    INFO ("worst " << worst << " dB");
    CHECK (worst < 1.0e-4);
}

TEST_CASE ("The references visit every position of every switch", "[passive]")
{
    constexpr std::array<int, 4> positions { (int) boostFarads.size(), (int) highFarads.size(), (int) cutFarads.size(), (int) dipHz.size() };
    for (size_t s = 0; s < positions.size(); ++s)
        for (int p = 0; p < positions[s]; ++p)
        {
            INFO ("switch " << s << " at " << p);
            CHECK (std::any_of (reference::settings.begin(), reference::settings.end(), [&] (const auto& r) { return r.switches[s] == p; }));
        }
}

TEST_CASE ("The solved amplifier: unity at rest, monotonic, odd-heavy, clips by the published output", "[passive][amp]")
{
    const auto& curve = ValveCurve::get();
    CHECK (std::abs (curve.residual (0.0)) < 1.0e-15);
    CHECK (std::abs (curve.output (0.01) / 0.01 - 1.0) < 1.0e-4);
    auto lowestSlope = 1.0;
    for (auto x = -100.0; x < 100.0; x += 0.01)
        lowestSlope = std::min (lowestSlope, (curve.output (x + 0.01) - curve.output (x)) / 0.01);
    CHECK (lowestSlope > -1.0e-3);
    INFO ("loop gain " << curve.loopGain() << ", ends " << curve.output (-100.0) << " and " << curve.output (100.0) << " V");
    // The spec sheet's maximum output, +21 dBm, is 12.3 V peak: still within half a decibel, and little comes after it.
    CHECK (curve.output (12.3) > 11.6);
    CHECK (curve.output (-12.3) < -11.6);
    CHECK (curve.output (100.0) < 18.0);
    CHECK (curve.output (-100.0) > -18.0);

    // The integral belongs to the residual.
    for (auto x = -95.0; x < 95.0; x += 3.7)
        CHECK (std::abs ((curve.integral (x + 1.0e-4) - curve.integral (x - 1.0e-4)) / 2.0e-4 - curve.residual (x)) < 1.0e-5);
}

TEST_CASE ("The amplifier passes a small signal as a pure delay, and two lanes are one twice", "[passive][amp]")
{
    ValveAmp<1> one;
    ValveAmp<2> two;
    auto worst = 0.0;
    std::vector<double> x (4000);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = 1.0e-2 * std::sin (0.07 * (double) i) + (i > 2000 ? 40.0 * std::sin (0.3 * (double) i) : 0.0);
    for (size_t i = 0; i < x.size(); ++i)
    {
        double y = 0.0;
        const double in[2] { x[i], x[i] };
        double pair[2];
        one.processFrame (&x[i], &y);
        two.processFrame (in, pair);
        REQUIRE (myzel::dsp::isExactly (pair[0], pair[1]));
        REQUIRE (myzel::dsp::isExactly (pair[0], y));
        if (i >= 22 && i < 2000)
            worst = std::max (worst, std::abs (y / 1.0e-2 - x[i - 22] / 1.0e-2));
    }
    CHECK (worst < 1.0e-4);
}

TEST_CASE ("The clipped residual lines up with the straight path", "[passive][amp]")
{
    // A slow loud sine: the output is the curve of the input 22 samples ago.
    ValveAmp<1> amp;
    const auto& curve = ValveCurve::get();
    auto worst = 0.0;
    std::vector<double> x (6000);
    for (size_t i = 0; i < x.size(); ++i)
    {
        x[i] = 50.0 * std::sin (2.0 * std::numbers::pi * 200.0 / 96000.0 * (double) i);
        double y = 0.0;
        amp.processFrame (&x[i], &y);
        if (i > 200)
            worst = std::max (worst, std::abs (y - curve.output (x[i - 22])));
    }
    INFO ("worst " << worst << " V");
    CHECK (worst < 0.05);
}

TEST_CASE ("The amplifier's quiet and oversampled paths meet without a step", "[passive][amp]")
{
    // Sines just below and just above the threshold: the same waveform, scaled, through either path.
    constexpr auto below = 0.999 * ValveAmp<1>::quietVolts, above = 1.001 * ValveAmp<1>::quietVolts;
    for (const auto hz : { 100.0, 1000.0, 10000.0 })
    {
        ValveAmp<1> quiet, loud;
        auto worst = 0.0;
        for (int i = 0; i < 6000; ++i)
        {
            const auto x = std::sin (2.0 * std::numbers::pi * hz / 96000.0 * i);
            const auto a = below * x, b = above * x;
            double ya = 0.0, yb = 0.0;
            quiet.processFrame (&a, &ya);
            loud.processFrame (&b, &yb);
            if (i > 200)
                worst = std::max (worst, std::abs (ya / below - yb / above));
        }
        INFO (hz << " Hz: " << 20.0 * std::log10 (worst) << " dB");
        CHECK (worst < 1.0e-5);
    }
}

TEST_CASE ("The pots' tapers", "[passive]")
{
    CHECK (std::abs (audioTaper (0.0)) < 1.0e-15);
    CHECK (std::abs (audioTaper (1.0) - 1.0) < 1.0e-15);
    CHECK (std::abs (audioTaper (0.5) - 0.15) < 1.0e-12);
}
