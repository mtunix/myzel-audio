#pragma once

#include "dsp/common/IronStage.h"
#include "dsp/common/OpAmpStage.h"
#include "dsp/common/SwitchedNetworkStage.h"
#include "dsp/models/EqModel.h"

#include <array>
#include <complex>
#include <memory>

namespace viridian::dsp
{

namespace proportional
{
    struct NetworkTraits;
}

/**
    Proportional: the stepped, reciprocal EQ around discrete op-amps (NOTES.md). An input op-amp,
    our own network of four proportional-Q sections and the band-pass filter (Alt), an output
    op-amp into a transformer.
*/
class ProportionalModel final : public EqModel
{
public:
    ProportionalModel();
    ~ProportionalModel() override;

    void prepare (double hostRate, int maxBlock, int numChannels) override;
    void build() override;
    void beginBuild() noexcept override;
    bool ready() const noexcept override;
    void reset() noexcept override;
    void setSettings (const ModelSettings&) noexcept override;
    std::span<Stage* const> stages() noexcept override { return list; }

    std::complex<double> networkResponse (double hz) const noexcept override;
    std::complex<double> networkAnalogResponse (double hz) const noexcept override;
    std::complex<double> ironResponse (double hz) const noexcept override;
    bool isSwitching() const noexcept override;

    /** The published clip level; loop gain and slew rate are ours (NOTES.md, "Amplifier and transformers"). */
    static constexpr double clipDbu = 30.0, loopGain = 1000.0, slewRate = 13.0e6;
    static myzel::dsp::LineAmpParams ampParams() noexcept;
    static myzel::dsp::TransformerParams transformerParams() noexcept;

    /** The hiss at Noise 100 %, in dBu. */
    static constexpr double hissDbu = -84.0;

private:
    OpAmpStage input, output;
    IronStage iron;
    std::unique_ptr<SwitchedNetworkStage<proportional::NetworkTraits>> network;
    std::array<Stage*, 4> list {};
};

} // namespace viridian::dsp
