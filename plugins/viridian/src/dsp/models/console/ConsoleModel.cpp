#include "dsp/models/console/ConsoleModel.h"

#include "dsp/models/console/ConsoleCard.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace viridian::dsp
{

namespace console
{
    /** Both cards for one channel; the pots say which one runs. */
    class Channel
    {
    public:
        void setChannel (int c) noexcept { channel = c; }

        void prepare (double sampleRate)
        {
            early = makeEarlyCard();
            later = makeLaterCard();
            for (auto* c : { early.get(), later.get() })
            {
                c->setChannel (channel);
                c->prepare (sampleRate);
            }
        }

        void align (std::int64_t clock) noexcept { card().align (clock); }
        void setPots (const Pots& p) noexcept { card().setPots (p); }

        void beginReset (const Pots& p) noexcept
        {
            onLater = p.later;
            card().beginReset (p);
        }

        bool resetStep() noexcept { return card().resetStep(); }

        void clear() noexcept
        {
            for (auto* c : { early.get(), later.get() })
                if (c != nullptr)
                    c->clear();
        }

        void process (double* const* channels, int numChannels, int n) noexcept { card().process (channels, numChannels, n); }
        void processPair (Channel& other, double* a, double* b, int n) noexcept { card().processPair (other.card(), a, b, n); }

        std::complex<double> response (double hz) const noexcept { return card().response (hz); }
        std::complex<double> analogResponse (double hz) const noexcept { return card().analogResponse (hz); }

    private:
        CardChannel& card() const noexcept { return onLater ? *later : *early; }

        std::unique_ptr<CardChannel> early, later;
        bool onLater = false;
        int channel = 0;
    };

    struct NetworkTraits
    {
        using Pots = console::Pots;
        using Channel = console::Channel;

        struct Switches
        {
            bool later = false, hpfIn = false, lpfIn = false, hfBell = true, lfBell = true;

            bool operator== (const Switches&) const = default;
        };

        static constexpr Stage::Rate rate = Stage::Rate::host;
        static constexpr int numSpread = 12;

        static Pots potsFor (const EqParams& eq) noexcept { return console::potsFor (eq); }
        static Switches switchesOf (const Pots& p) noexcept { return { p.later, p.hpfIn, p.lpfIn, p.hf.bell, p.lf.bell }; }

        static void setSwitches (Pots& p, const Switches& s) noexcept
        {
            p.later = s.later;
            p.hpfIn = s.hpfIn;
            p.lpfIn = s.lpfIn;
            p.hf.bell = s.hfBell;
            p.lf.bell = s.lfBell;
        }

        /** Pots for the other card follow its laws. */
        static bool glides (const Switches& s, const Pots& p) noexcept { return s.later == p.later; }

        static void spread (Pots& p, const double* u, double amount) noexcept
        {
            auto scaled = [&] (double& x) { x = std::clamp (x * (1.0 + amount * *u++), 0.0, 1.0); };
            auto centred = [&] (double& x) { x = std::clamp (0.5 + (x - 0.5) * (1.0 + amount * *u++), 0.0, 1.0); };
            scaled (p.hpf);
            scaled (p.lpf);
            for (auto* b : { &p.hf, &p.hmf, &p.lmf, &p.lf })
            {
                centred (b->gain);
                scaled (b->freq);
            }
            scaled (p.hmf.q);
            scaled (p.lmf.q);
        }

        static HissAndHum::Spec noiseSpec() noexcept
        {
            using M = ConsoleModel;
            const auto volts = voltsPerUnit();
            return { dbuToVolts (M::hissDbu) / volts, M::humHz, dbuToVolts (M::humDbu) * std::sqrt (2.0) / volts,
                     dbuToVolts (M::thirdDbu) * std::sqrt (2.0) / volts };
        }
    };
} // namespace console

//==============================================================================
ConsoleModel::ConsoleModel()
    : input (inputAmpParams()), output (summingAmpParams()),
      network (std::make_unique<SwitchedNetworkStage<console::NetworkTraits>>())
{
    list = { &input, network.get(), &output };
}

ConsoleModel::~ConsoleModel() = default;

double ConsoleModel::voltsPerUnit() noexcept { return dsp::voltsPerUnit(); }

myzel::dsp::LineAmpParams ConsoleModel::inputAmpParams() noexcept
{
    return { 1.0, openLoopGain, swing, 1.0, slewRate };
}

myzel::dsp::LineAmpParams ConsoleModel::summingAmpParams() noexcept
{
    // Inverting, four 4K75 at its virtual earth: the loop sees a quarter of the output.
    return { 1.0, 0.25 * openLoopGain, swing, 1.0, slewRate };
}

void ConsoleModel::prepare (double, int, int) {}

void ConsoleModel::build()
{
    input.reset();
    output.reset();
    network->build();
}

void ConsoleModel::beginBuild() noexcept
{
    input.reset();
    output.reset();
    network->beginBuild();
}

void ConsoleModel::reset() noexcept
{
    for (auto* s : list)
        s->reset();
}

bool ConsoleModel::ready() const noexcept { return network->isReady(); }

void ConsoleModel::setSettings (const ModelSettings& s) noexcept
{
    network->settings (s);
}

std::complex<double> ConsoleModel::networkResponse (double hz) const noexcept { return network->response (hz, false); }

std::complex<double> ConsoleModel::networkAnalogResponse (double hz) const noexcept { return network->response (hz, true); }

bool ConsoleModel::isSwitching() const noexcept { return network->switching(); }

} // namespace viridian::dsp
