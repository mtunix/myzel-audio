#pragma once

#include "dsp/chain/Stage.h"
#include "dsp/common/SwitchedNetworkStage.h"

#include "common/dsp/OpAmpClip.h"

#include <algorithm>
#include <cmath>

namespace viridian::dsp
{

/**
    An op-amp stage into its rails (OpAmpClip) at the chain's 2x; the clip runs at 8x inside it
    (console NOTES.md, "Amplifier"). Stereo as two lanes in one loop, the same to the bit as one
    stage per channel. An amp that rests off the middle of its swing (`restingVolts`) reaches one
    rail first; its output is read against the rest.
*/
class OpAmpStage final : public Stage
{
public:
    explicit OpAmpStage (const myzel::dsp::LineAmpParams& p, double restingVolts = 0.0) : params (p), bias (restingVolts) {}

    Rate rate() const noexcept override { return Rate::oversampled; }

    void prepare (double stageRate, int, int) override
    {
        mono.setParams (params);
        mono.prepare (stageRate);
        pair.setParams (params);
        pair.prepare (stageRate);
        scale = voltsPerUnit();
        limit = maxSwings * params.rail / params.gain;
        settle();
    }

    void reset() noexcept override
    {
        mono.reset();
        pair.reset();
        settle();
    }

    void process (double* const* channels, int numChannels, int numSamples, StageContext&) noexcept override
    {
        if (numChannels >= 2)
        {
            double* l = channels[0];
            double* r = channels[1];
            for (int i = 0; i < numSamples; ++i)
            {
                const double x[2] { drive (l[i]), drive (r[i]) };
                double y[2];
                pair.processFrame (x, y);
                l[i] = (y[0] - rest) / scale;
                r[i] = (y[1] - rest) / scale;
            }
            pair.flushDenormals();
        }
        else if (numChannels == 1)
        {
            for (int i = 0; i < numSamples; ++i)
                channels[0][i] = (mono.process (drive (channels[0][i])) - rest) / scale;
            mono.flushDenormals();
        }
    }

    double smallSignalGain() const noexcept override { return params.gain; }

    double latencySamples() const noexcept override { return 0.5 * myzel::dsp::OpAmpClip::latencySamples; }

private:
    /** Far beyond the rails the clip's polynomials lose their digits; no signal through an EQ gets here. */
    static constexpr double maxSwings = 64.0;

    double drive (double x) const noexcept { return std::clamp (x * scale, -limit, limit) + bias; }

    /** The amps as if they had always stood at rest: silence in is silence out from the first sample. */
    void settle() noexcept
    {
        rest = 0.0;
        if (std::abs (bias) <= 0.0)
            return;
        const double x[2] { bias, bias };
        double y[2] {};
        for (int i = 0; i < 4 * myzel::dsp::OpAmpClip::latencySamples; ++i)
        {
            rest = mono.process (bias);
            pair.processFrame (x, y);
        }
    }

    myzel::dsp::LineAmpParams params;
    myzel::dsp::OpAmpClip mono;
    myzel::dsp::OpAmpClipLanes<2> pair;
    double scale = 1.0, limit = 1.0, bias = 0.0, rest = 0.0;
};

} // namespace viridian::dsp
