#include "dsp/clip/CurveStage.h"

#include "dsp/clip/Adaa.h"
#include "dsp/clip/PreFilters.h"

#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <cassert>

namespace galena::dsp::clip
{

using myzel::dsp::isExactly;

namespace
{
    constexpr double third = 1.0 / 3.0;

    /** Off: the bare curve; the linear segment is the input itself, so idle is bit-identical. */
    template <Mode M>
    void bareCurve (const float* in, const float* ceiling, int n, float* y) noexcept
    {
        constexpr auto shape = shapeOf (M);
        for (int i = 0; i < n; ++i)
        {
            const double c = ceiling[i];
            const double v = in[i];
            const auto bounds = boundsFor (shape, c);
            y[i] = regionOf (bounds, v) == linear ? in[i] : (float) (c * g (shape, v / c));
        }
    }

    /**
        Whether host sample j's oversampled samples need a Ceiling of their own: with a phase set, while
        c moves around j (else c[j] is every one of them).
    */
    inline bool moving (const float* ceiling, int j, bool interpolated) noexcept
    {
        return interpolated && ! (isExactly (ceiling[j - 1], ceiling[j]) && isExactly (ceiling[j + 1], ceiling[j]));
    }

    /** c at host sample j + p, p in (−1, 1): a straight line between neighbours. */
    inline double ceilingAt (const float* ceiling, int j, double p) noexcept
    {
        const double here = ceiling[j];
        return p < 0.0 ? here + (here - (double) ceiling[j - 1]) * p : here + ((double) ceiling[j + 1] - here) * p;
    }

    /** 2×: first-order ADAA over (x̃[n−1], x̃[n]); filtered[0] is the sample before the block. */
    template <Mode M>
    void firstOrder (const double* filtered, const float* ceiling, const CeilingPhase& phase, int n, int factor, float* y, float* linearPart) noexcept
    {
        constexpr auto shape = shapeOf (M);
        auto c = -1.0, inverse = 1.0;
        Bounds bounds {};
        int previous = linear;

        const auto setCeiling = [&] (double next, int i)
        {
            c = next;
            inverse = 1.0 / c;
            bounds = boundsFor (shape, c);
            previous = regionOf (bounds, filtered[i]);
        };

        const auto sample = [&] (int i)
        {
            const auto a = filtered[i], b = filtered[i + 1];
            const auto region = regionOf (bounds, b);
            const auto mean = (a + b) * 0.5;
            double out;

            if (region == previous && region == linear)
                out = mean;
            else if (region == previous && region == clipPos)
                out = c;
            else if (region == previous && region == clipNeg)
                out = -c;
            else
                out = c * adaa1 (shape, a * inverse, b * inverse, previous, region);

            y[i] = (float) out;
            if (linearPart != nullptr)
                linearPart[i] = (float) mean;
            previous = region;
        };

        for (int j = 0, i = 0; j < n; ++j)
        {
            if (moving (ceiling, j, phase.interpolated))
            {
                for (int m = 0; m < factor; ++m, ++i)
                {
                    const auto next = ceilingAt (ceiling, j, phase.value + (double) m / factor);
                    if (! isExactly (next, c))
                        setCeiling (next, i);
                    sample (i);
                }
                continue;
            }

            if (! isExactly ((double) ceiling[j], c))
                setCeiling (ceiling[j], i);
            for (int m = 0; m < factor; ++m, ++i)
                sample (i);
        }
    }

    /** 4× and up: second-order ADAA over (x̃[n−2], x̃[n−1], x̃[n]); filtered[0], [1] are before the block. */
    template <Mode M>
    void secondOrder (const double* filtered, const float* ceiling, const CeilingPhase& phase, int n, int factor, float* y, float* linearPart) noexcept
    {
        constexpr auto shape = shapeOf (M);
        auto c = -1.0, inverse = 1.0;
        Bounds bounds {};
        int older = linear, previous = linear;

        const auto setCeiling = [&] (double next, int i)
        {
            c = next;
            inverse = 1.0 / c;
            bounds = boundsFor (shape, c);
            older = regionOf (bounds, filtered[i]);
            previous = regionOf (bounds, filtered[i + 1]);
        };

        const auto sample = [&] (int i)
        {
            const auto a = filtered[i], b = filtered[i + 1], d = filtered[i + 2];
            const auto region = regionOf (bounds, d);
            const auto mean = (a + b + d) * third;
            double out;

            if (region == previous && region == older && region == linear)
                out = mean;
            else if (region == previous && region == older && region == clipPos)
                out = c;
            else if (region == previous && region == older && region == clipNeg)
                out = -c;
            else
                out = c * adaa2 (shape, a * inverse, b * inverse, d * inverse, older, previous, region);

            y[i] = (float) out;
            if (linearPart != nullptr)
                linearPart[i] = (float) mean;
            older = previous;
            previous = region;
        };

        for (int j = 0, i = 0; j < n; ++j)
        {
            if (moving (ceiling, j, phase.interpolated))
            {
                for (int m = 0; m < factor; ++m, ++i)
                {
                    const auto next = ceilingAt (ceiling, j, phase.value + (double) m / factor);
                    if (! isExactly (next, c))
                        setCeiling (next, i);
                    sample (i);
                }
                continue;
            }

            if (! isExactly ((double) ceiling[j], c))
                setCeiling (ceiling[j], i);
            for (int m = 0; m < factor; ++m, ++i)
                sample (i);
        }
    }

    template <Mode M>
    void curveFor (Scheme scheme, const float* in, const double* filtered, const float* ceiling, const CeilingPhase& phase, int n, int factor, float* y,
                   float* linearPart) noexcept
    {
        switch (scheme)
        {
            case Scheme::bare:   bareCurve<M> (in, ceiling, n, y); break;
            case Scheme::first:  firstOrder<M> (filtered, ceiling, phase, n, factor, y, linearPart); break;
            case Scheme::second: secondOrder<M> (filtered, ceiling, phase, n, factor, y, linearPart); break;
        }
    }
}

void StageScratch::allocate (int maxOversampledSamples)
{
    padded.assign ((size_t) (maxOversampledSamples + 8 + CurveStage::maxPad), 0.0f);
    from.assign ((size_t) maxOversampledSamples, 0.0f);
    filtered.assign ((size_t) maxOversampledSamples + 2, 0.0);
}

void CurveStage::prepare (int index)
{
    factorIndex = index;
    oversampling = oversamplingFactor (index);
    taps = index == 0 ? 0 : (index == 1 ? (int) c8.size() : (int) c5[0].size());
    held.assign ((size_t) (std::max (taps - 1, 0) + maxPad), 0.0f);
    setPad (0);
}

void CurveStage::setPad (int oversampledSamples)
{
    assert (oversampledSamples >= 0 && oversampledSamples <= maxPad && (taps > 0 || oversampledSamples == 0));
    pad = std::clamp (oversampledSamples, 0, maxPad);
    history = taps > 0 ? taps - 1 + pad : 0;
    reset();
}

void CurveStage::setCeilingPhase (double p) noexcept
{
    assert (p > -1.0 && p <= 0.0);
    phase = { std::clamp (p, -1.0 + 1.0e-12, 0.0), true };
}

void CurveStage::reset() noexcept
{
    std::fill (held.begin(), held.end(), 0.0f);
    filteredHeld[0] = filteredHeld[1] = 0.0;
}

void CurveStage::runCurve (Mode mode, const float* in, const double* filtered, const float* ceiling, int n, float* y, float* linearPart) const noexcept
{
    const auto scheme = schemeFor (factorIndex);
    switch (mode)
    {
        case Mode::hard:   curveFor<Mode::hard> (scheme, in, filtered, ceiling, phase, n, oversampling, y, linearPart); break;
        case Mode::soft:   curveFor<Mode::soft> (scheme, in, filtered, ceiling, phase, n, oversampling, y, linearPart); break;
        case Mode::smooth: curveFor<Mode::smooth> (scheme, in, filtered, ceiling, phase, n, oversampling, y, linearPart); break;
        case Mode::warm:   curveFor<Mode::warm> (scheme, in, filtered, ceiling, phase, n, oversampling, y, linearPart); break;
    }
}

void CurveStage::process (float* x, const float* ceiling, int n, const CurveBlend& blend, float* linearPart, StageScratch& scratch) noexcept
{
    const auto total = n * oversampling;
    const double* filtered = nullptr;

    if (taps == 0)
    {
        if (linearPart != nullptr)
            std::copy (x, x + total, linearPart);
    }
    else
    {
        // The pad and the pre-filter's reach, then this block, in one run.
        auto* padded = scratch.padded.data();
        std::copy (held.begin(), held.begin() + history, padded);
        std::copy (x, x + total, padded + history);

        const auto kept = taps == 8 ? 1 : 2;   // ADAA's previous pre-filtered samples
        auto* out = scratch.filtered.data();
        std::copy (filteredHeld + 2 - kept, filteredHeld + 2, out);
        const auto* source = padded + taps - 1;

        if (taps == 8)
        {
            const auto& h = c8;
            for (int i = 0; i < total; ++i)
            {
                const auto* s = source + i;
                out[kept + i] = h[0] * ((double) s[0] + (double) s[-7]) + h[1] * ((double) s[-1] + (double) s[-6])
                              + h[2] * ((double) s[-2] + (double) s[-5]) + h[3] * ((double) s[-3] + (double) s[-4]);
            }
        }
        else
        {
            const auto& h = c5For (factorIndex);
            for (int i = 0; i < total; ++i)
            {
                const auto* s = source + i;
                out[kept + i] = h[0] * ((double) s[0] + (double) s[-4]) + h[1] * ((double) s[-1] + (double) s[-3]) + h[2] * (double) s[-2];
            }
        }

        std::copy (padded + total, padded + total + history, held.begin());
        filteredHeld[0] = out[total + kept - 2];
        filteredHeld[1] = out[total + kept - 1];
        filtered = out;
    }

    if (! blend.fading)
    {
        runCurve (blend.to, x, filtered, ceiling, n, x, linearPart);
        return;
    }

    // The outgoing curve first: in Off it reads x, which the incoming one then overwrites.
    auto* from = scratch.from.data();
    runCurve (blend.from, x, filtered, ceiling, n, from, nullptr);
    runCurve (blend.to, x, filtered, ceiling, n, x, linearPart);

    const auto step = 1.0f / (float) oversampling;
    for (int j = 0, i = 0; j < n; ++j)
    {
        const auto w0 = blend.weights[j], dw = blend.weights[j + 1] - w0;
        for (int m = 1; m <= oversampling; ++m, ++i)
        {
            const auto w = w0 + dw * (float) m * step;
            x[i] = from[i] + w * (x[i] - from[i]);
        }
    }
}

} // namespace galena::dsp::clip
