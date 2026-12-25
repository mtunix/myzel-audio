#include "dsp/models/passive/PassiveModel.h"

#include "dsp/common/Network.h"
#include "dsp/models/passive/PassiveControls.h"
#include "dsp/models/passive/PassiveTopology.h"

#include <algorithm>
#include <cmath>

namespace viridian::dsp
{

namespace passive
{
    /** One channel's networks. */
    class Channel
    {
    public:
        void setChannel (int c) noexcept { channel = c; }

        void prepare (double sampleRate)
        {
            // Above 72 kHz the two channels design half a control block apart (console::CardChannel).
            network.setStagger (networkControlBlock (sampleRate) < maxControlBlock ? 0 : channel, 2);
            network.prepare (sampleRate);
        }

        void align (std::int64_t clock) noexcept { network.align (clock); }
        void setPots (const Pots& p) noexcept { network.setTargets (controlsFor (p)); }

        void beginReset (const Pots& p) noexcept
        {
            network.setTargets (controlsFor (p));
            network.beginReset();
        }

        bool resetStep() noexcept { return network.resetStep(); }
        void clear() noexcept { network.clear(); }

        void process (double* const* channels, int numChannels, int n) noexcept { network.process (channels, numChannels, n); }
        void processPair (Channel& other, double* a, double* b, int n) noexcept { network.processPair (other.network, a, b, n); }

        std::complex<double> response (double hz) const noexcept { return network.response (hz); }
        std::complex<double> analogResponse (double hz) const noexcept { return network.analogResponse (hz); }

    private:
        using T = PassiveTopology;

        static Network<T>::Controls controlsFor (const Pots& p) noexcept
        {
            Network<T>::Controls c {};
            c[T::lowBoost] = p.lowBoost;
            c[T::lowAtten] = p.lowAtten;
            c[T::highBoost] = p.highBoost;
            c[T::bandwidth] = p.bandwidth;
            c[T::highAtten] = p.highAtten;
            c[T::dip] = p.dip;
            c[T::boostC] = c[T::attenC] = p.lowFreq;
            c[T::highC] = c[T::highL] = p.highFreq;
            c[T::cutC] = p.attenFreq;
            c[T::dipL] = c[T::dipC] = p.dipFreq;
            c[T::lowTrim] = p.lowTrim;
            c[T::highTrim] = p.highTrim;
            c[T::dipTrim] = p.dipTrim;
            return c;
        }

        Network<T> network;
        int channel = 0;
    };

    struct NetworkTraits
    {
        using Pots = passive::Pots;
        using Switches = passive::Switches;
        using Channel = passive::Channel;

        static constexpr Stage::Rate rate = Stage::Rate::host;
        static constexpr int numSpread = 8;

        static Pots potsFor (const EqParams& eq) noexcept { return passive::potsFor (eq); }
        static Switches switchesOf (const Pots&) noexcept { return {}; }
        static void setSwitches (Pots&, const Switches&) noexcept {}
        static bool glides (const Switches&, const Pots&) noexcept { return true; }

        static void spread (Pots& p, const double* u, double amount) noexcept
        {
            // A pot at its end stays there: flat is flat on both channels.
            for (auto* x : { &p.lowBoost, &p.lowAtten, &p.highBoost, &p.highAtten, &p.dip })
                *x = std::clamp (*x * (1.0 + amount * *u++), 0.0, 1.0);
            for (auto* t : { &p.lowTrim, &p.highTrim, &p.dipTrim })
                *t = std::clamp (0.5 + 0.25 * amount / PassiveTopology::trimRange * *u++, 0.0, 1.0);
        }

        static HissAndHum::Spec noiseSpec() noexcept
        {
            using M = PassiveModel;
            const auto unit = voltsPerUnit();
            return { dbuToVolts (M::hissDbu) / unit, 50.0, dbuToVolts (M::humDbu) * std::numbers::sqrt2 / unit,
                     dbuToVolts (M::thirdDbu) * std::numbers::sqrt2 / unit };
        }
    };
} // namespace passive

myzel::dsp::TransformerParams PassiveModel::inputTransformer() noexcept
{
    // 600:600, a nickel core driven from 600 ohm into the networks.
    myzel::dsp::TransformerParams p {};
    p.core = { 5.5e5, 3.0, 1.0, 0.5, 3.0e-7 };
    p.R1 = 600.0 + 30.0;
    p.Cc = 0.0;
    p.Lleak = 2.0e-3;
    p.R2 = 30.0;
    p.Cw = 300.0e-12;
    p.RL = 5.0e3;
    p.saturationFlux = 0.35;
    p.smallSignalInductance = 80.0;
    return p;
}

myzel::dsp::TransformerParams PassiveModel::outputTransformer() noexcept
{
    // The pair's plate resistance seen at the secondary, divided by the feedback the tertiary closes (NOTES.md).
    myzel::dsp::TransformerParams p {};
    p.core = { 1.1e6, 20.0, 5.0, 0.7, 2.0e-6 };
    p.R1 = 83.0;
    p.Cc = 0.0;
    p.Lleak = 0.8e-3;
    p.R2 = 30.0;
    p.Cw = 3.0e-9;
    p.RL = 620.0 * 600.0 / (620.0 + 600.0);
    p.saturationFlux = 0.35;
    p.smallSignalInductance = 12.0;
    return p;
}

PassiveModel::PassiveModel()
    : inputIron (inputTransformer()), outputIron (outputTransformer()),
      network (std::make_unique<SwitchedNetworkStage<passive::NetworkTraits>>())
{
    list = { &inputIron, network.get(), &amp, &outputIron };
}

PassiveModel::~PassiveModel() = default;

void PassiveModel::prepare (double, int, int) {}

void PassiveModel::build()
{
    for (auto* s : list)
        if (s != network.get())
            s->reset();
    network->build();
}

void PassiveModel::beginBuild() noexcept
{
    for (auto* s : list)
        if (s != network.get())
            s->reset();
    network->beginBuild();
}

void PassiveModel::reset() noexcept
{
    for (auto* s : list)
        s->reset();
}

bool PassiveModel::ready() const noexcept { return network->isReady(); }

void PassiveModel::setSettings (const ModelSettings& s) noexcept { network->settings (s); }

std::complex<double> PassiveModel::networkResponse (double hz) const noexcept { return network->response (hz, false); }

std::complex<double> PassiveModel::networkAnalogResponse (double hz) const noexcept { return network->response (hz, true); }

std::complex<double> PassiveModel::ironResponse (double hz) const noexcept
{
    return inputIron.response (hz) * outputIron.response (hz);
}

bool PassiveModel::isSwitching() const noexcept { return network->switching(); }

} // namespace viridian::dsp
