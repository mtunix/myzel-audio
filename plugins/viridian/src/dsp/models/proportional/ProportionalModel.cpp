#include "dsp/models/proportional/ProportionalModel.h"

#include "dsp/common/Network.h"
#include "dsp/models/proportional/ProportionalTopology.h"

#include <algorithm>
#include <cmath>

namespace viridian::dsp
{

namespace proportional
{
    /** One band's switches and what Tolerance adds to its parts (-1 ... 1 of the trims' travel). */
    struct BandPots
    {
        int freq = 3, gain = 5;
        double freqTrim = 0.0, gainTrim = 0.0;
        bool peak = true;
    };

    struct Pots
    {
        bool filtersIn = false;
        std::array<BandPots, 4> bands {};       // low, low-mid, high-mid, high
    };

    struct Switches
    {
        bool filtersIn = false, lowPeak = false, highPeak = false;

        bool operator== (const Switches&) const = default;
    };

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
        using T = ProportionalTopology;

        static Network<T>::Controls controlsFor (const Pots& p) noexcept
        {
            Network<T>::Controls c {};
            c[T::filtersIn] = p.filtersIn ? 1.0 : 0.0;
            c[T::lowPeak] = p.bands[0].peak ? 1.0 : 0.0;
            c[T::highPeak] = p.bands[3].peak ? 1.0 : 0.0;
            for (size_t b = 0; b < 4; ++b)
            {
                const auto first = (size_t) T::lowFreq + 4 * b;
                c[first] = p.bands[b].freq;
                c[first + 1] = p.bands[b].gain;
                c[first + 2] = 0.5 + 0.5 * p.bands[b].freqTrim;
                c[first + 3] = 0.5 + 0.5 * p.bands[b].gainTrim;
            }
            return c;
        }

        Network<T> network;
        int channel = 0;
    };

    struct NetworkTraits
    {
        using Pots = proportional::Pots;
        using Switches = proportional::Switches;
        using Channel = proportional::Channel;

        static constexpr Stage::Rate rate = Stage::Rate::host;
        static constexpr int numSpread = 8;

        static Pots potsFor (const EqParams& eq) noexcept
        {
            Pots p;
            p.filtersIn = eq.alt;
            constexpr Control freqs[] { Control::lowFreq, Control::lmFreq, Control::hmFreq, Control::highFreq };
            constexpr Control gains[] { Control::lowGain, Control::lmGain, Control::hmGain, Control::highGain };
            for (size_t b = 0; b < 4; ++b)
            {
                p.bands[b].freq = std::max (0, eq[freqs[b]].detent);
                p.bands[b].gain = std::max (0, eq[gains[b]].detent);
            }
            p.bands[0].peak = eq[Control::lowShape].value >= 0.5f;
            p.bands[3].peak = eq[Control::highShape].value >= 0.5f;
            return p;
        }

        static Switches switchesOf (const Pots& p) noexcept { return { p.filtersIn, p.bands[0].peak, p.bands[3].peak }; }

        static void setSwitches (Pots& p, const Switches& s) noexcept
        {
            p.filtersIn = s.filtersIn;
            p.bands[0].peak = s.lowPeak;
            p.bands[3].peak = s.highPeak;
        }

        static bool glides (const Switches&, const Pots&) noexcept { return true; }

        /** Fixed parts, not pots: the coils and capacitors within half the spread, the ladder's resistors too. */
        static void spread (Pots& p, const double* u, double amount) noexcept
        {
            for (auto& b : p.bands)
            {
                b.freqTrim = 0.5 * amount / ProportionalTopology::trimRange * *u++;
                b.gainTrim = 0.5 * amount / ProportionalTopology::trimRange * *u++;
            }
        }

        static HissAndHum::Spec noiseSpec() noexcept
        {
            return { dbuToVolts (ProportionalModel::hissDbu) / voltsPerUnit(), 50.0, 0.0, 0.0 };
        }
    };
} // namespace proportional

myzel::dsp::LineAmpParams ProportionalModel::ampParams() noexcept
{
    // In volts at the output: the op-amp's +-16 V rails through the transformer's step-up.
    return { 1.0, loopGain, dbuToVolts (clipDbu) * std::sqrt (2.0), 1.0, slewRate };
}

myzel::dsp::TransformerParams ProportionalModel::transformerParams() noexcept
{
    myzel::dsp::TransformerParams p {};
    p.core = { 1.1e6, 20.0, 5.0, 0.7, 2.0e-6 };
    p.R1 = 40.0;
    p.Cc = 0.0;
    p.Lleak = 1.2e-3;
    p.R2 = 35.0;
    p.Cw = 1.0e-9;
    p.RL = 10.0e3;
    p.saturationFlux = 0.25;
    p.smallSignalInductance = 10.0;
    return p;
}

ProportionalModel::ProportionalModel()
    : input (ampParams()), output (ampParams()), iron (transformerParams()),
      network (std::make_unique<SwitchedNetworkStage<proportional::NetworkTraits>>())
{
    list = { &input, network.get(), &output, &iron };
}

ProportionalModel::~ProportionalModel() = default;

void ProportionalModel::prepare (double, int, int) {}

void ProportionalModel::build()
{
    input.reset();
    output.reset();
    iron.reset();
    network->build();
}

void ProportionalModel::beginBuild() noexcept
{
    input.reset();
    output.reset();
    iron.reset();
    network->beginBuild();
}

void ProportionalModel::reset() noexcept
{
    for (auto* s : list)
        s->reset();
}

bool ProportionalModel::ready() const noexcept { return network->isReady(); }

void ProportionalModel::setSettings (const ModelSettings& s) noexcept { network->settings (s); }

std::complex<double> ProportionalModel::networkResponse (double hz) const noexcept { return network->response (hz, false); }

std::complex<double> ProportionalModel::networkAnalogResponse (double hz) const noexcept { return network->response (hz, true); }

std::complex<double> ProportionalModel::ironResponse (double hz) const noexcept { return iron.response (hz); }

bool ProportionalModel::isSwitching() const noexcept { return network->switching(); }

} // namespace viridian::dsp
