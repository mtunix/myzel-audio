#include "dsp/models/inductor/InductorControls.h"

#include "dsp/models/inductor/InductorTopology.h"
#include "dsp/models/inductor/generated/InductorShelves.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

namespace viridian::dsp::inductor
{

namespace
{
    constexpr double maxGainDb = 18.0;
    constexpr double lowArm = 6800.0, lowPot = 50.0e3;
    constexpr double highShelfHz = 12000.0;

    double highShelfDb (double wiper)
    {
        using T = generated::InductorShelves;
        const double controls[T::numControls] { 0.5, wiper, 0.5 };
        T::Polynomials p;
        T::evaluate (controls, p);
        const std::complex<double> sigma { 0.0, 2.0 * std::numbers::pi * highShelfHz / T::omegaRef };
        std::complex<double> h { p.gain, 0.0 };
        for (int b = 0; b < p.numBlocks; ++b)
        {
            const auto& block = p.blocks[(size_t) b];
            std::complex<double> num {}, den {};
            for (int k = block.numDegree; k >= 0; --k)
                num = num * sigma + block.num[(size_t) k];
            for (int k = block.denDegree; k >= 0; --k)
                den = den * sigma + block.den[(size_t) k];
            h *= num / den;
        }
        return 20.0 * std::log10 (std::abs (h));
    }

    struct HighLaw
    {
        static constexpr int points = 129;
        static constexpr double range = 17.0;
        std::array<double, points> wiper {};

        HighLaw()
        {
            for (int i = 0; i < points; ++i)
            {
                const auto db = range * (2.0 * i / (points - 1) - 1.0);
                double low = 0.0, high = 1.0;
                for (int it = 0; it < 60; ++it)
                {
                    const auto mid = 0.5 * (low + high);
                    (highShelfDb (mid) < db ? low : high) = mid;
                }
                wiper[(size_t) i] = 0.5 * (low + high);
            }
            wiper[points / 2] = 0.5;
        }

        double at (double db) const noexcept
        {
            const auto x = std::clamp ((db / range + 1.0) * 0.5, 0.0, 1.0) * (points - 1);
            const auto i = std::min ((int) x, points - 2);
            const auto f = x - i;
            return (1.0 - f) * wiper[(size_t) i] + f * wiper[(size_t) i + 1];
        }
    };

    const HighLaw& highLaw()
    {
        static const HighLaw law;
        return law;
    }

    double limited (double db) noexcept { return std::clamp (db, -maxGainDb, maxGainDb); }
} // namespace

void prepareLaws() { (void) highLaw(); }

double lowWiper (double db) noexcept
{
    // (r + P x) / (r + P (1 - x)): the capacitors are open at DC.
    const auto g = std::pow (10.0, limited (db) / 20.0);
    return std::clamp ((g * (lowArm + lowPot) - lowArm) / (lowPot * (1.0 + g)), 0.0, 1.0);
}

double presenceWiper (double db, double windingOhms) noexcept
{
    // 1 + T (1 - 2 a) / (l + T a + P a (1 - a)) = g, for the boost; a cut is its mirror image.
    const auto excess = std::pow (10.0, std::abs (limited (db)) / 20.0) - 1.0;
    const auto l = legOhms + windingOhms, t = transferOhms, p = presencePot;
    const auto qa = -excess * p, qb = excess * (t + p) + 2.0 * t, qc = excess * l - t;
    const auto root = std::sqrt (std::max (qb * qb - 4.0 * qa * qc, 0.0));
    const auto a = std::clamp (-2.0 * qc / (qb + root), 0.0, 0.5);
    return db >= 0.0 ? 1.0 - a : a;
}

double highWiper (double db) noexcept { return highLaw().at (limited (db)); }

Pots potsFor (const EqParams& eq) noexcept
{
    Pots p;
    const auto& hpf = eq[Control::hpfFreq];
    const auto& lpf = eq[Control::lpfFreq];
    // The high-pass's Off is its first position, the low-pass's its last.
    p.highPass = hpf.off ? 0 : std::clamp (hpf.detent, 1, (int) highPassTanks.size());
    p.lowPass = lpf.off ? 0 : std::clamp (lpf.detent + 1, 1, (int) lowPassHz.size());
    p.lowCapacitor = std::clamp (eq[Control::lowFreq].detent, 0, 3);
    p.presence = std::clamp (eq[Control::lmFreq].detent, 0, (int) presenceTanks.size() - 1);
    p.hiQ = eq.alt;
    p.low = lowWiper (eq[Control::lowGain].value);
    p.mid = presenceWiper (eq[Control::lmGain].value, presenceTank (p.presence, p.hiQ).ohms);
    p.high = highWiper (eq[Control::highGain].value);
    return p;
}

} // namespace viridian::dsp::inductor
