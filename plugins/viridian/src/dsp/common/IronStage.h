#pragma once

#include "dsp/chain/Stage.h"
#include "dsp/common/SwitchedNetworkStage.h"

#include "common/dsp/TransformerStage.h"

#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace viridian::dsp
{

/**
    One audio transformer with a hysteretic core (common/dsp/TransformerStage.h) at the chain's 2x.
    The signal is in the model's volts on the primary; the turns ratio is the caller's, folded into
    the reference level.
*/
class IronStage final : public Stage
{
public:
    explicit IronStage (const myzel::dsp::TransformerParams& p) : params (p)
    {
        for (auto& c : cores)
            c.setParams (p);
        gain = std::abs (p.smallSignalResponse (referenceHz));
    }

    /** Where the small-signal gain is read: well inside the flat middle of the response. */
    static constexpr double referenceHz = 1000.0;

    Rate rate() const noexcept override { return Rate::oversampled; }

    void prepare (double stageRate, int, int) override
    {
        for (auto& c : cores)
            c.prepare (stageRate);
        rate2x = stageRate;
        scale = voltsPerUnit();
    }

    void reset() noexcept override
    {
        for (auto& c : cores)
            c.reset();
    }

    void process (double* const* channels, int numChannels, int n, StageContext&) noexcept override
    {
        if (numChannels >= 2)
            for (int i = 0; i < n; ++i)
            {
                auto l = channels[0][i] * scale, r = channels[1][i] * scale;
                myzel::dsp::TransformerStage::processPair (cores[0], l, cores[1], r);
                channels[0][i] = l / scale;
                channels[1][i] = r / scale;
            }
        else if (numChannels == 1)
            for (int i = 0; i < n; ++i)
                channels[0][i] = cores[0].process (channels[0][i] * scale) / scale;
        for (auto& c : cores)
            c.flushDenormals();
    }

    double smallSignalGain() const noexcept override { return gain; }

    /** The linearised transformer over its gain at referenceHz, as the trapezoidal rule plays it: what it adds to a model's curve. */
    std::complex<double> response (double hz) const noexcept
    {
        const auto played = rate2x > 2.0 * hz ? rate2x / std::numbers::pi * std::tan (std::numbers::pi * hz / rate2x) : hz;
        return params.smallSignalResponse (played) / gain;
    }

private:
    myzel::dsp::TransformerParams params;
    std::array<myzel::dsp::TransformerStage, 2> cores;
    double gain = 1.0, scale = 1.0, rate2x = 0.0;
};

} // namespace viridian::dsp
