#pragma once

#include "dsp/common/IronStage.h"
#include "dsp/common/SwitchedNetworkStage.h"
#include "dsp/models/EqModel.h"
#include "dsp/models/passive/ValveAmpStage.h"

#include <array>
#include <complex>
#include <memory>

namespace viridian::dsp
{

namespace passive
{
    struct NetworkTraits;
}

/**
    Passive: the program equaliser and the dip, passive networks between transformers, and the
    push-pull valve amplifier that makes up their loss (NOTES.md).
*/
class PassiveModel final : public EqModel
{
public:
    PassiveModel();
    ~PassiveModel() override;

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

    static myzel::dsp::TransformerParams inputTransformer() noexcept;
    static myzel::dsp::TransformerParams outputTransformer() noexcept;

    /** The hiss at Noise 100 %, in dBu: 92 dB below +10 dBm; the hum is ours. */
    static constexpr double hissDbu = -82.0, humDbu = -88.0, thirdDbu = -96.0;

private:
    IronStage inputIron, outputIron;
    passive::ValveAmpStage amp;
    std::unique_ptr<SwitchedNetworkStage<passive::NetworkTraits>> network;
    std::array<Stage*, 4> list {};
};

} // namespace viridian::dsp
