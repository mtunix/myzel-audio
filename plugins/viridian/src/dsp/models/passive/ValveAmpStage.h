#pragma once

#include "dsp/chain/Stage.h"
#include "dsp/common/SwitchedNetworkStage.h"
#include "dsp/models/passive/ValveCurve.h"

#include "common/dsp/OpAmpClip.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace viridian::dsp::passive
{

/**
    The push-pull valve amplifier on N channels, volts in and out: the signal passes as a pure
    delay, and only the solved curve's distance from it (ValveCurve) is computed. Below quietVolts
    that is read off the curve as it is: its products from the fourth on lie under -100 dBc and the
    lower ones fold above the audio band. Louder, it runs at 8x the caller's rate, integrated under
    a triangle of one sample there against aliasing. The loudest lane decides for all of them; the two
    paths agree to about 1e-7 of the signal where they meet.
*/
template <int N>
class ValveAmp
{
public:
    /** Three half-band pairs (2 K + 1/2 each at its own rate), the triangle's sample at 8x and half a sample to a whole one. */
    static constexpr int latencySamples = 22;

    static constexpr double quietVolts = 4.0;

    ValveAmp() { reset(); }

    void reset() noexcept
    {
        history = {};
        write = 0;
        loudFor = 0;
        clearShaper();
    }

    void processFrame (const double* x, double* y) noexcept
    {
        auto& now = history[write];
        auto peak = 0.0;
        for (size_t c = 0; c < (size_t) N; ++c)
        {
            now[c] = x[c];
            peak = std::max (peak, std::abs (x[c]));
        }

        if (peak > quietVolts)
        {
            if (loudFor == 0)
                prime();
            loudFor = 2 * span;
        }

        const auto& centre = history[(write + history.size() - (size_t) latencySamples) % history.size()];
        Frame residual;
        if (loudFor > 0)
        {
            --loudFor;
            shapedFrame (now, residual);
        }
        else
            for (size_t c = 0; c < (size_t) N; ++c)
                residual[c] = curve.residual (centre[c]);

        for (size_t c = 0; c < (size_t) N; ++c)
            y[c] = centre[c] + residual[c];
        write = (write + 1) % history.size();
    }

private:
    using Frame = std::array<double, (size_t) N>;

    /** Below this step (V) the curve at its middle stands for the integral's quotient. */
    static constexpr double shortStep = 1.0e-3;

    /** The oversampled path's whole memory, in the caller's samples. */
    static constexpr int span = 2 * latencySamples;

    void clearShaper() noexcept
    {
        first.reset();
        second.reset();
        third.reset();
        last = {};
        lastIntegral = {};
        lastMean = {};
        held = {};
    }

    /** The oversampled path as if it had run all along: a loud sample is heard only `latencySamples` later. */
    void prime() noexcept
    {
        clearShaper();
        Frame unused;
        for (int i = span; i > 0; --i)
            shapedFrame (history[(write + history.size() - (size_t) i) % history.size()], unused);
    }

    void shapedFrame (const Frame& x, Frame& residual) noexcept
    {
        Frame at2[2], at4[2], at8[2], shaped2[2], shaped4[2];
        first.upsample (x.data(), at2[0].data(), at2[1].data());
        for (size_t i = 0; i < 2; ++i)
        {
            second.upsample (at2[i].data(), at4[0].data(), at4[1].data());
            for (size_t j = 0; j < 2; ++j)
            {
                third.upsample (at4[j].data(), at8[0].data(), at8[1].data());
                shape (at8[0]);
                shape (at8[1]);
                third.downsample (at8[0].data(), at8[1].data(), shaped4[j].data());
            }
            second.downsample (shaped4[0].data(), shaped4[1].data(), shaped2[i].data());
        }
        first.downsample (held.data(), shaped2[0].data(), residual.data());
        held = shaped2[1];
    }

    void shape (Frame& f) noexcept
    {
        for (size_t c = 0; c < (size_t) N; ++c)
        {
            const auto v = f[c], d = v - last[c], area = curve.integral (v);
            const auto mean = std::abs (d) < shortStep ? curve.residual (0.5 * (v + last[c])) : (area - lastIntegral[c]) / d;
            f[c] = 0.5 * (mean + lastMean[c]);
            last[c] = v;
            lastIntegral[c] = area;
            lastMean[c] = mean;
        }
    }

    const ValveCurve& curve = ValveCurve::get();
    myzel::dsp::FoldedHalfBand<8, N> first { 95.0 };
    myzel::dsp::FoldedHalfBand<3, N> second { 95.0 }, third { 95.0 };
    Frame last {}, lastIntegral {}, lastMean {}, held {};
    std::array<Frame, 64> history {};
    size_t write = 0;
    int loudFor = 0;
};

/** The amplifier at the chain's 2x, stereo as two lanes. */
class ValveAmpStage final : public Stage
{
public:
    Rate rate() const noexcept override { return Rate::oversampled; }

    void prepare (double, int, int) override { scale = voltsPerUnit(); }

    void reset() noexcept override
    {
        mono.reset();
        pair.reset();
    }

    void process (double* const* channels, int numChannels, int n, StageContext&) noexcept override
    {
        if (numChannels >= 2)
            for (int i = 0; i < n; ++i)
            {
                const double x[2] { channels[0][i] * scale, channels[1][i] * scale };
                double y[2];
                pair.processFrame (x, y);
                channels[0][i] = y[0] / scale;
                channels[1][i] = y[1] / scale;
            }
        else if (numChannels == 1)
            for (int i = 0; i < n; ++i)
            {
                const auto x = channels[0][i] * scale;
                mono.processFrame (&x, &channels[0][i]);
                channels[0][i] /= scale;
            }
    }

    double latencySamples() const noexcept override { return 0.5 * ValveAmp<1>::latencySamples; }

private:
    ValveAmp<1> mono;
    ValveAmp<2> pair;
    double scale = 1.0;
};

} // namespace viridian::dsp::passive
