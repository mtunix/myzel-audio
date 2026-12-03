#include "dsp/stream/HalfBand.h"

#include "common/dsp/Oversampler2x.h"

#include <array>

namespace agate::stream::halfBand
{

namespace
{
    struct Taps
    {
        std::array<double, margin> g {};

        Taps()
        {
            // upsample()'s filtered output is 2·Σ c[j]·x[m − j], j = 0 … 95, with c symmetric; folded about
            // the centre, O[i] = Σ 2·c[47 − k]·(x[i − k] + x[i + 1 + k]).
            const myzel::dsp::LinearPhaseHalfBand<47> filter (135.7);
            for (int k = 0; k < margin; ++k)
                g[(size_t) k] = 2.0 * filter.coefficient (47 - k);
        }
    };

    const Taps& taps()
    {
        static const Taps t;
        return t;
    }
} // namespace

double tap (int k) noexcept { return taps().g[(size_t) k]; }

void computeOdd (const float* e, float* o, int n) noexcept
{
    const auto& g = taps().g;

    for (int i = 0; i < n; i += block)
    {
        std::array<double, block> acc {};
        for (int k = 0; k < margin; ++k)
        {
            const auto gk = g[(size_t) k];
            const auto* before = e + i - k;
            const auto* after = e + i + 1 + k;
            for (int t = 0; t < block; ++t)
                acc[(size_t) t] += gk * ((double) before[t] + (double) after[t]);
        }

        for (int t = 0; t < block; ++t)
            o[i + t] = (float) acc[(size_t) t];
    }
}

} // namespace agate::stream::halfBand
