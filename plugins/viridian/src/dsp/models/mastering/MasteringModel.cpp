#include "dsp/models/mastering/MasteringModel.h"

#include "dsp/common/Network.h"
#include "dsp/models/mastering/MasteringControls.h"
#include "dsp/models/mastering/MasteringTopology.h"

#include <algorithm>
#include <cmath>

namespace viridian::dsp
{

namespace mastering
{
    /** One channel's network. */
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
        using T = MasteringTopology;

        static Network<T>::Controls controlsFor (const Pots& p) noexcept
        {
            Network<T>::Controls c {};
            c[T::hpfIn] = p.hpfIn ? 1.0 : 0.0;
            c[T::hpfFreq] = p.hpf;
            c[T::lpfIn] = p.lpfIn ? 1.0 : 0.0;
            c[T::lpfFreq] = p.lpf;
            c[T::lowBell] = p.low.bell ? 1.0 : 0.0;
            c[T::highBell] = p.high.bell ? 1.0 : 0.0;
            auto put = [&c] (int first, const BandPots& b)
            {
                c[(size_t) first] = b.freq;
                c[(size_t) first + 1] = b.gain;
                c[(size_t) first + 2] = b.q;
            };
            put (T::lowFreq, p.low);
            put (T::lowMidFreq, p.lowMid);
            put (T::highMidFreq, p.highMid);
            put (T::highFreq, p.high);
            return c;
        }

        Network<T> network;
        int channel = 0;
    };

    struct NetworkTraits
    {
        using Pots = mastering::Pots;
        using Switches = mastering::Switches;
        using Channel = mastering::Channel;

        static constexpr Stage::Rate rate = Stage::Rate::host;
        static constexpr int numSpread = 14;

        static Pots potsFor (const EqParams& eq) noexcept { return mastering::potsFor (eq); }
        static Switches switchesOf (const Pots& p) noexcept { return { p.hpfIn, p.lpfIn, p.low.bell, p.high.bell }; }

        static void setSwitches (Pots& p, const Switches& s) noexcept
        {
            p.hpfIn = s.hpfIn;
            p.lpfIn = s.lpfIn;
            p.low.bell = s.lowBell;
            p.high.bell = s.highBell;
        }

        static bool glides (const Switches&, const Pots&) noexcept { return true; }

        /** A frequency within half the spread, a gain and a Q by the whole of it, in their own units. */
        static void spread (Pots& p, const double* u, double amount) noexcept
        {
            auto factor = [&] (double& x, const LogRange& range, double share)
            { x = std::clamp (x + std::log (1.0 + share * amount * *u++) / std::log (range.ratio()), 0.0, 1.0); };
            factor (p.hpf, hpfHz, 0.5);
            factor (p.lpf, lpfHz, 0.5);
            const LogRange* ranges[] { &lowHz, &lowMidHz, &highMidHz, &highHz };
            BandPots* bands[] { &p.low, &p.lowMid, &p.highMid, &p.high };
            for (int b = 0; b < 4; ++b)
            {
                factor (bands[b]->freq, *ranges[b], 0.5);
                bands[b]->gain = std::clamp (0.5 + (bands[b]->gain - 0.5) * (1.0 + amount * *u++), 0.0, 1.0);
                factor (bands[b]->q, bandQ, 1.0);
            }
        }

        static HissAndHum::Spec noiseSpec() noexcept
        {
            return { dbuToVolts (MasteringModel::hissDbu) / voltsPerUnit(), 50.0, 0.0, 0.0 };
        }
    };
} // namespace mastering

myzel::dsp::LineAmpParams MasteringModel::ampParams() noexcept
{
    return { 1.0, loopGain, dbuToVolts (clipDbu) * std::sqrt (2.0), 1.0, slewRate };
}

MasteringModel::MasteringModel()
    : input (ampParams()), output (ampParams()), network (std::make_unique<SwitchedNetworkStage<mastering::NetworkTraits>>())
{
    list = { &input, network.get(), &output };
}

MasteringModel::~MasteringModel() = default;

void MasteringModel::prepare (double, int, int) {}

void MasteringModel::build()
{
    input.reset();
    output.reset();
    network->build();
}

void MasteringModel::beginBuild() noexcept
{
    input.reset();
    output.reset();
    network->beginBuild();
}

void MasteringModel::reset() noexcept
{
    for (auto* s : list)
        s->reset();
}

bool MasteringModel::ready() const noexcept { return network->isReady(); }

void MasteringModel::setSettings (const ModelSettings& s) noexcept { network->settings (s); }

std::complex<double> MasteringModel::networkResponse (double hz) const noexcept { return network->response (hz, false); }

std::complex<double> MasteringModel::networkAnalogResponse (double hz) const noexcept { return network->response (hz, true); }

bool MasteringModel::isSwitching() const noexcept { return network->switching(); }

} // namespace viridian::dsp
