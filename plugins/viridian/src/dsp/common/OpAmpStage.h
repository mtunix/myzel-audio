#pragma once

#include "dsp/chain/Stage.h"
#include "dsp/common/SwitchedNetworkStage.h"

#include "common/dsp/OpAmpClip.h"

namespace viridian::dsp
{

/**
    An op-amp stage into its rails (OpAmpClip) at the chain's 2x; the clip runs at 8x inside it
    (console NOTES.md, "Amplifier"). Stereo as two lanes in one loop, the same to the bit as one
    stage per channel.
*/
class OpAmpStage final : public Stage
{
public:
    explicit OpAmpStage (const myzel::dsp::LineAmpParams& p) : params (p) {}

    Rate rate() const noexcept override { return Rate::oversampled; }

    void prepare (double stageRate, int, int) override
    {
        mono.setParams (params);
        mono.prepare (stageRate);
        pair.setParams (params);
        pair.prepare (stageRate);
        scale = voltsPerUnit();
    }

    void reset() noexcept override
    {
        mono.reset();
        pair.reset();
    }

    void process (double* const* channels, int numChannels, int numSamples, StageContext&) noexcept override
    {
        if (numChannels >= 2)
        {
            double* l = channels[0];
            double* r = channels[1];
            for (int i = 0; i < numSamples; ++i)
            {
                const double x[2] { l[i] * scale, r[i] * scale };
                double y[2];
                pair.processFrame (x, y);
                l[i] = y[0] / scale;
                r[i] = y[1] / scale;
            }
            pair.flushDenormals();
        }
        else if (numChannels == 1)
        {
            for (int i = 0; i < numSamples; ++i)
                channels[0][i] = mono.process (channels[0][i] * scale) / scale;
            mono.flushDenormals();
        }
    }

    double smallSignalGain() const noexcept override { return params.gain; }

    double latencySamples() const noexcept override { return 0.5 * myzel::dsp::OpAmpClip::latencySamples; }

private:
    myzel::dsp::LineAmpParams params;
    myzel::dsp::OpAmpClip mono;
    myzel::dsp::OpAmpClipLanes<2> pair;
    double scale = 1.0;
};

} // namespace viridian::dsp
