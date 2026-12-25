#pragma once

#include "common/dsp/Oversampler2x.h"
#include "dsp/Modes.h"

#include <array>

namespace basalt::dsp::character
{

/**
    The oversampling around Character's shapes (NOTES.md, Oversampling), two channels a frame: 4x at
    44.1/48 kHz, 2x at 88.2/96, none at 176.4/192, so a shape always runs at 176 … 192 kHz. Normal
    uses linear-phase half-bands, padded so that the shapes' own three samples of delay make the
    whole path an integer delay (delaySamples()); Live the shared minimum-phase cascade.
*/
class Resampler
{
public:
    static constexpr int channels = 2;
    static constexpr int maxFactor = 4;

    using Frame = std::array<double, channels>;
    using Frames = std::array<Frame, maxFactor>;

    static int factorFor (double hostRate) noexcept { return hostRate < 64000.0 ? 4 : (hostRate < 128000.0 ? 2 : 1); }

    /** Up, a shape (one sample for ADAA, two for the compensation) and down in Normal, in host samples. */
    static int delaySamples (double hostRate) noexcept
    {
        switch (factorFor (hostRate))
        {
            case 4:  return 76;     // 68.5 + 6.25 + (3 + 2 of padding) / 4
            case 2:  return 70;     // 68.5 + 3 / 2
            default: return 3;
        }
    }

    /** Not real-time safe only in that a stream must reset() after it. */
    void setUp (double hostRate, LatencyMode mode) noexcept
    {
        oversampling = factorFor (hostRate);
        linearPhase = mode == LatencyMode::normal;
        reset();
    }

    void reset() noexcept
    {
        outer.reset();
        inner.reset();
        padding = {};
        for (auto& c : cascade)
            c.reset();
    }

    int factor() const noexcept { return oversampling; }

    /** One host frame up to factor() frames, in time order. */
    void up (const Frame& x, Frames& y) noexcept
    {
        if (oversampling == 1)
        {
            y[0] = x;
        }
        else if (linearPhase)
        {
            if (oversampling == 2)
            {
                outer.upsample (x.data(), y[0].data(), y[1].data());
                return;
            }
            Frame a, b;
            outer.upsample (x.data(), a.data(), b.data());
            inner.upsample (a.data(), y[0].data(), y[1].data());
            inner.upsample (b.data(), y[2].data(), y[3].data());
        }
        else
        {
            for (size_t c = 0; c < channels; ++c)
            {
                double a, b;
                cascade[c].outer.upsample (x[c], a, b);
                if (oversampling == 2)
                {
                    y[0][c] = a;
                    y[1][c] = b;
                    continue;
                }
                cascade[c].mid.upsample (a, y[0][c], y[1][c]);
                cascade[c].mid.upsample (b, y[2][c], y[3][c]);
            }
        }
    }

    /** factor() frames back down to one. */
    void down (const Frames& x, Frame& y) noexcept
    {
        if (oversampling == 1)
        {
            y = x[0];
        }
        else if (linearPhase)
        {
            if (oversampling == 2)
            {
                outer.downsample (x[0].data(), x[1].data(), y.data());
                return;
            }
            Frame a, b;
            inner.downsample (padding[0].data(), padding[1].data(), a.data());
            inner.downsample (x[0].data(), x[1].data(), b.data());
            padding = { x[2], x[3] };
            outer.downsample (a.data(), b.data(), y.data());
        }
        else
        {
            for (size_t c = 0; c < channels; ++c)
            {
                if (oversampling == 2)
                {
                    y[c] = cascade[c].outer.downsample (x[0][c], x[1][c]);
                    continue;
                }
                const auto a = cascade[c].mid.downsample (x[0][c], x[1][c]);
                const auto b = cascade[c].mid.downsample (x[2][c], x[3][c]);
                y[c] = cascade[c].outer.downsample (a, b);
            }
        }
    }

private:
    myzel::dsp::FoldedHalfBand<34, channels> outer { 100.0 };
    myzel::dsp::FoldedHalfBand<6, channels> inner { 100.0 };
    std::array<Frame, 2> padding {};    // two samples at 4x, which make Normal's delay an integer
    std::array<myzel::dsp::OversamplerCascade<4>, channels> cascade;
    int oversampling = 4;
    bool linearPhase = true;
};

} // namespace basalt::dsp::character
