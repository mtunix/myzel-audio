#include "dsp/models/inductor/InductorModel.h"

#include "dsp/common/Network.h"
#include "dsp/models/inductor/InductorControls.h"
#include "dsp/models/inductor/InductorTopology.h"
#include "dsp/models/inductor/generated/InductorShelves.h"

#include "common/dsp/Oversampler2x.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace viridian::dsp
{

namespace inductor
{
    /**
        A presence coil's excess at twice the network's rate, where even full Drive into full boosts
        leaves nothing to fold (NOTES.md, "Coils"), and its input as late as the resampling makes it.
    */
    class PresenceCoil
    {
    public:
        /** The pair's delay: 3.07 ... 3.22 samples from 1 to 7.2 kHz at 44.1 kHz. */
        static constexpr int delaySamples = 3;

        void prepare (double rate, const CoilParams& p, double farads) noexcept
        {
            leg.prepare (2.0 * rate, p, farads, transferOhms);
            reset();
        }

        void reset() noexcept
        {
            leg.reset();
            pair.reset();
            held = {};
            at = 0;
        }

        void setPot (double ohms, double share) noexcept { leg.setPot (ohms, share); }

        /** Returns the input, delaySamples late, plus what the real core adds to it. */
        double process (double volts) noexcept
        {
            double a = 0.0, b = 0.0;
            pair.upsample (volts, a, b);
            a = leg.process (a);
            b = leg.process (b);
            const auto late = std::exchange (held[(size_t) at], volts);
            at = at + 1 == delaySamples ? 0 : at + 1;
            return late + pair.downsample (a, b);
        }

        void flushDenormals() noexcept { leg.flushDenormals(); }

    private:
        SeriesCoilLeg leg;
        myzel::dsp::HalfBandPair<8> pair { 0.04 };
        std::array<double, (size_t) delaySamples> held {};
        int at = 0;
    };

    /** One channel's networks, or both channels' through the same ones; the coils are each channel's own. */
    class Channel
    {
    public:
        void setChannel (int c) noexcept { channel = c; }

        void prepare (double rate)
        {
            sampleRate = rate;
            volts = voltsPerUnit();
            // Above 72 kHz the networks take turns in a control block (console::CardChannel).
            const auto turns = networkControlBlock (rate) >= maxControlBlock;
            shelves.setStagger (turns ? channel * 2 : 0, 4);
            presence.setStagger (turns ? 1 + channel * 2 : 0, 4);
            shelves.prepare (rate);
            presence.prepare (rate);
            highPass.prepare (rate);
            lowPass.prepare (rate);
        }

        void align (std::int64_t clock) noexcept
        {
            shelves.align (clock);
            presence.align (clock);
            potPhase = 0;
        }

        void setPots (const Pots& p) noexcept
        {
            using S = generated::InductorShelves;
            static_assert (S::numControls == 3);
            shelves.setTargets ({ p.low, p.high, (double) p.lowCapacitor });
            presence.setTargets ({ (double) switches.presence, switches.hiQ ? 1.0 : 0.0, p.mid, p.midTrim });
        }

        void beginReset (const Pots& p) noexcept
        {
            switches = { p.highPass, p.lowPass, p.presence, p.hiQ };
            setPots (p);
            shelves.beginReset();
            presence.beginReset();
            if (switches.highPass > 0)
            {
                highPass.setTargets ({ (double) (switches.highPass - 1) });
                highPass.beginReset();
            }
            if (switches.lowPass > 0)
            {
                lowPass.setTargets ({ (double) (switches.lowPass - 1) });
                lowPass.beginReset();
            }
            step = 0;
        }

        bool resetStep() noexcept
        {
            switch (step)
            {
                case 0: step += shelves.resetStep() ? 1 : 0; return false;
                case 1: step += presence.resetStep() ? 1 : 0; return false;
                case 2: step += switches.highPass == 0 || highPass.resetStep() ? 1 : 0; return false;
                case 3: step += switches.lowPass == 0 || lowPass.resetStep() ? 1 : 0; return false;
                default: break;
            }
            const auto tank = presenceTank (switches.presence, switches.hiQ);
            for (auto& c : legs)
                c.prepare (sampleRate, coil (tank), tank.farads);
            if (switches.highPass > 0)
            {
                const auto& t = highPassTanks[(size_t) switches.highPass - 1];
                for (auto& c : shunts)
                    c.prepare (sampleRate, coil (t), t.farads, highPassSource, highPassLoad);
            }
            return true;
        }

        void clear() noexcept
        {
            shelves.clear();
            presence.clear();
            highPass.clear();
            lowPass.clear();
            for (auto& c : legs)
                c.reset();
            for (auto& c : shunts)
                c.reset();
            potPhase = 0;
        }

        void process (double* const* ch, int numChannels, int n) noexcept
        {
            shelves.process (ch, numChannels, n);
            movePot (n);
            for (int c = 0; c < numChannels; ++c)
                addLeg (legs[(size_t) c], ch[c], n);
            presence.process (ch, numChannels, n);
            if (switches.highPass > 0)
            {
                for (int c = 0; c < numChannels; ++c)
                    addShunt (shunts[(size_t) c], ch[c], n);
                highPass.process (ch, numChannels, n);
            }
            if (switches.lowPass > 0)
                lowPass.process (ch, numChannels, n);
        }

        void processPair (Channel& other, double* a, double* b, int n) noexcept
        {
            shelves.processPair (other.shelves, a, b, n);
            movePot (n);
            other.movePot (n);
            addLeg (legs[0], a, n);
            addLeg (other.legs[0], b, n);
            presence.processPair (other.presence, a, b, n);
            double* both[] { a, b };
            if (switches.highPass > 0)
            {
                addShunt (shunts[0], a, n);
                addShunt (other.shunts[0], b, n);
                highPass.process (both, 2, n);      // no pots: the same filter on both
            }
            if (switches.lowPass > 0)
                lowPass.process (both, 2, n);
        }

        std::complex<double> response (double hz) const noexcept
        {
            auto h = -shelves.response (hz) * presence.response (hz);
            if (switches.highPass > 0)
                h *= highPass.response (hz);
            if (switches.lowPass > 0)
                h *= lowPass.response (hz);
            return h;
        }

        std::complex<double> analogResponse (double hz) const noexcept
        {
            auto h = -shelves.analogResponse (hz) * presence.analogResponse (hz);
            if (switches.highPass > 0)
                h *= highPass.analogResponse (hz);
            if (switches.lowPass > 0)
                h *= lowPass.analogResponse (hz);
            return h;
        }

    private:
        static CoilParams coil (const Tank& t) noexcept
        {
            CoilParams p;
            p.inductance = t.henries;
            p.resistance = t.ohms;
            p.saturationFlux = InductorModel::coilSaturation (t.henries);
            return p;
        }

        /** The legs follow the presence network's gliding pot, read on the stage's grid: the network
            moves it inside a grid step, which a host's smaller block would otherwise see early. */
        void movePot (int n) noexcept
        {
            const auto isDue = potPhase == 0;
            potPhase = (potPhase + n) % networkStepSamples;
            if (! isDue)
                return;
            const auto wiper = presence.currentControls()[PresenceTopology::gain];
            const auto winding = presenceTank (switches.presence, switches.hiQ).ohms;
            for (auto& c : legs)
                c.setPot (legResistance (wiper, winding), legShare (wiper));
        }

        /** The shelves' amplifier inverts and so does the presence band's: the signal here is upside down. */
        void addLeg (PresenceCoil& leg, double* x, int n) const noexcept
        {
            for (int i = 0; i < n; ++i)
                x[i] = -leg.process (x[i] * volts) / volts;
            leg.flushDenormals();
        }

        void addShunt (ShuntCoil& shunt, double* x, int n) const noexcept
        {
            for (int i = 0; i < n; ++i)
                x[i] += shunt.process (x[i] * volts) / volts;
            shunt.flushDenormals();
        }

        Network<generated::InductorShelves> shelves;
        Network<PresenceTopology> presence;
        Network<HighPassTopology> highPass;
        Network<LowPassTopology> lowPass;
        std::array<PresenceCoil, 2> legs;
        std::array<ShuntCoil, 2> shunts;
        Switches switches;
        double sampleRate = 96000.0, volts = 1.0;
        int channel = 0, step = 0, potPhase = 0;
    };

    struct NetworkTraits
    {
        using Pots = inductor::Pots;
        using Switches = inductor::Switches;
        using Channel = inductor::Channel;

        static constexpr Stage::Rate rate = Stage::Rate::host;
        static constexpr int numSpread = 4, delaySamples = PresenceCoil::delaySamples;

        static Pots potsFor (const EqParams& eq) noexcept { return inductor::potsFor (eq); }
        static Switches switchesOf (const Pots& p) noexcept { return { p.highPass, p.lowPass, p.presence, p.hiQ }; }

        static void setSwitches (Pots& p, const Switches& s) noexcept
        {
            p.highPass = s.highPass;
            p.lowPass = s.lowPass;
            p.presence = s.presence;
            p.hiQ = s.hiQ;
        }

        static bool glides (const Switches&, const Pots&) noexcept { return true; }

        static void spread (Pots& p, const double* u, double amount) noexcept
        {
            for (auto* gain : { &p.low, &p.mid, &p.high })
                *gain = std::clamp (0.5 + (*gain - 0.5) * (1.0 + amount * *u++), 0.0, 1.0);
            // The tank's parts within half the spread, their root's share of it.
            p.midTrim = std::clamp (0.5 + 0.25 * amount / PresenceTopology::trimRange * *u, 0.0, 1.0);
        }

        static HissAndHum::Spec noiseSpec() noexcept
        {
            using M = InductorModel;
            const auto unit = voltsPerUnit();
            return { dbuToVolts (M::hissDbu) / unit, 50.0, dbuToVolts (M::humDbu) * std::numbers::sqrt2 / unit,
                     dbuToVolts (M::thirdDbu) * std::numbers::sqrt2 / unit };
        }
    };
} // namespace inductor

myzel::dsp::LineAmpParams InductorModel::ampParams() noexcept
{
    return { 1.0, loopGain, dbuToVolts (clipDbu) * std::numbers::sqrt2 * 0.5 * (1.0 + negativeSwing), 1.0, slewRate };
}

myzel::dsp::TransformerParams InductorModel::inputTransformer() noexcept
{
    myzel::dsp::TransformerParams p {};
    p.core = { 5.5e5, 3.0, 1.0, 0.5, 3.0e-7 };
    p.R1 = 600.0 + 200.0;
    p.Cc = 0.0;
    p.Lleak = 10.0e-3;
    p.R2 = 200.0;
    p.Cw = 150.0e-12;
    p.RL = 10.0e3;
    p.saturationFlux = 0.35;
    p.smallSignalInductance = 180.0;
    return p;
}

myzel::dsp::TransformerParams InductorModel::outputTransformer() noexcept
{
    myzel::dsp::TransformerParams p {};
    p.core = { 1.1e6, 20.0, 5.0, 0.7, 2.0e-6 };
    p.R1 = 40.0 + 30.0;
    p.Cc = 0.0;
    p.Lleak = 1.5e-3;
    p.R2 = 30.0;
    p.Cw = 1.0e-9;
    p.RL = 1500.0;
    p.saturationFlux = 0.45;
    p.smallSignalInductance = 28.0;
    return p;
}

InductorModel::InductorModel()
    : inputIron (inputTransformer()), outputIron (outputTransformer()), inputAmp (ampParams(), restingVolts()), outputAmp (ampParams(), restingVolts()),
      network (std::make_unique<SwitchedNetworkStage<inductor::NetworkTraits>>())
{
    inductor::prepareLaws();
    list = { &inputIron, &inputAmp, network.get(), &outputAmp, &outputIron };
}

InductorModel::~InductorModel() = default;

void InductorModel::prepare (double, int, int) {}

void InductorModel::build()
{
    for (auto* s : list)
        if (s != network.get())
            s->reset();
    network->build();
}

void InductorModel::beginBuild() noexcept
{
    for (auto* s : list)
        if (s != network.get())
            s->reset();
    network->beginBuild();
}

void InductorModel::reset() noexcept
{
    for (auto* s : list)
        s->reset();
}

bool InductorModel::ready() const noexcept { return network->isReady(); }

void InductorModel::setSettings (const ModelSettings& s) noexcept { network->settings (s); }

std::complex<double> InductorModel::networkResponse (double hz) const noexcept { return network->response (hz, false); }

std::complex<double> InductorModel::networkAnalogResponse (double hz) const noexcept { return network->response (hz, true); }

std::complex<double> InductorModel::ironResponse (double hz) const noexcept
{
    return inputIron.response (hz) * outputIron.response (hz);
}

bool InductorModel::isSwitching() const noexcept { return network->switching(); }

} // namespace viridian::dsp
