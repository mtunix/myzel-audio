#pragma once

#include "dsp/common/OpAmpStage.h"
#include "dsp/common/SwitchedNetworkStage.h"
#include "dsp/models/EqModel.h"

#include <array>
#include <complex>
#include <memory>

namespace viridian::dsp
{

namespace mastering
{
    struct NetworkTraits;
}

/**
    Mastering: the clean parametric (NOTES.md). A discrete input buffer, our own network of six
    buffered second-order sections and the output amp; both amps clip far above the Console's.
*/
class MasteringModel final : public EqModel
{
public:
    MasteringModel();
    ~MasteringModel() override;

    void prepare (double hostRate, int maxBlock, int numChannels) override;
    void build() override;
    void beginBuild() noexcept override;
    bool ready() const noexcept override;
    void reset() noexcept override;
    void setSettings (const ModelSettings&) noexcept override;
    std::span<Stage* const> stages() noexcept override { return list; }

    std::complex<double> networkResponse (double hz) const noexcept override;
    std::complex<double> networkAnalogResponse (double hz) const noexcept override;
    bool isSwitching() const noexcept override;

    /** Output swing in volts: +26.8 dBu; loop gain; slew rate (NOTES.md, "Amplifier"). */
    static constexpr double clipDbu = 26.8, loopGain = 5000.0, slewRate = 30.0e6;
    static myzel::dsp::LineAmpParams ampParams() noexcept;

    /** The hiss at Noise 100 %, in dBu: the figure for the EQ in circuit. */
    static constexpr double hissDbu = -80.0;

private:
    OpAmpStage input, output;
    std::unique_ptr<SwitchedNetworkStage<mastering::NetworkTraits>> network;
    std::array<Stage*, 3> list {};
};

} // namespace viridian::dsp
