#pragma once

#include "dsp/common/IronStage.h"
#include "dsp/common/OpAmpStage.h"
#include "dsp/common/SaturatingCoil.h"
#include "dsp/common/SwitchedNetworkStage.h"
#include "dsp/models/EqModel.h"

#include <array>
#include <complex>
#include <memory>

namespace viridian::dsp
{

namespace inductor
{
    struct NetworkTraits;
}

/**
    Inductor: the transformer-coupled class-A console module with inductor mids (NOTES.md). Input
    transformer, amplifier, the networks (shelves, presence band, high-pass, low-pass) with the
    presence and high-pass coils' real cores at the host rate (their flux holds no treble; NOTES.md,
    "Coils"), output amplifier and transformer.
*/
class InductorModel final : public EqModel
{
public:
    InductorModel();
    ~InductorModel() override;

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

    /** The published output level; the pull-down half gives in first (NOTES.md, "Amplifier and transformers"). */
    static constexpr double clipDbu = 26.0, negativeSwing = 0.93, loopGain = 600.0, slewRate = 10.0e6;
    static myzel::dsp::LineAmpParams ampParams() noexcept;

    /** Where the class-A stages rest in their swing: below the middle, so that the pull-down rail comes first. */
    static double restingVolts() noexcept { return -0.5 * (1.0 - negativeSwing) * dbuToVolts (clipDbu) * std::numbers::sqrt2; }
    static myzel::dsp::TransformerParams inputTransformer() noexcept;
    static myzel::dsp::TransformerParams outputTransformer() noexcept;

    /** Flux linkage a coil saturates at, for its inductance: the turns grow with its root (NOTES.md, "Coils"). */
    static double coilSaturation (double henries) noexcept { return 0.03 * std::sqrt (henries); }

    /** The hiss and hum at Noise 100 %, in dBu. */
    static constexpr double hissDbu = -83.0, humDbu = -92.0, thirdDbu = -98.0;

private:
    IronStage inputIron, outputIron;
    OpAmpStage inputAmp, outputAmp;
    std::unique_ptr<SwitchedNetworkStage<inductor::NetworkTraits>> network;
    std::array<Stage*, 5> list {};
};

} // namespace viridian::dsp
