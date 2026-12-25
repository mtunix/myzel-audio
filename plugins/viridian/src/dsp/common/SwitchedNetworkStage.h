#pragma once

#include "dsp/chain/Stage.h"
#include "dsp/common/HissAndHum.h"
#include "dsp/models/EqModel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

namespace viridian::dsp
{

/** Volts RMS of a level in dBu. */
inline double dbuToVolts (double dbu) noexcept { return std::sqrt (0.6) * std::pow (10.0, dbu / 20.0); }

/** Input sample 1.0 (0 dBFS) in volts peak on every model: +18 dBu (EBU R68). */
inline double voltsPerUnit() noexcept { return dbuToVolts (18.0) * std::sqrt (2.0); }

/** The network stage's grid: one bounded design step of a switch change or a model change per this many
    samples; it calls a Channel in pieces that never cross it. */
inline constexpr int networkStepSamples = 32;

/**
    A model's EQ network as a stage: noise in, M/S around it, and two pre-allocated sets of networks
    for switch changes. A change (shapes, filters in or out, Alt, EQ In, Stereo, Tolerance on or
    off) builds the idle set, one bounded design step per stepSamples, runs it unheard for
    switchSeconds, then crossfades to it over switchSeconds (console NOTES.md, "Switches").

    Traits is a model's network and its control laws:

        Pots, Switches              its controls; the positions a set of networks is built for (==)
        Channel                     one channel's networks: setChannel, prepare, setPots, beginReset,
                                    resetStep, clear, align, process, processPair, response,
                                    analogResponse (console::CardChannel's contract)
        rate                        where it runs (Stage::Rate)
        numSpread                   the pots Tolerance spreads
        potsFor (EqParams)          the knobs to its pots
        switchesOf (Pots)           the switches among them
        setSwitches (Pots&, Switches)
        glides (Switches, Pots)     whether a set built for the switches may follow these pots
        spread (Pots&, u, amount)   moves the pots by amount * u[0 ... numSpread - 1]
        noiseSpec()                 the hiss and hum at Noise 100 %
        delaySamples                (optional) what process() delays the signal by, whole samples of the
                                    stage's rate: what passes the networks by waits as long

    Real-time safe after prepare(); not thread safe.
*/
template <typename Traits>
class SwitchedNetworkStage final : public Stage
{
public:
    using Pots = typename Traits::Pots;

    static constexpr int stepSamples = networkStepSamples;
    static constexpr double switchSeconds = 0.01;

    /** Pot spread at Tolerance 100 %: +-20 %, carbon pots. */
    static constexpr double maxSpread = 0.2;

    SwitchedNetworkStage()
    {
        // The tolerance spread: fixed per channel and pot, so every render is the same.
        std::uint64_t s = 0x9E3779B97F4A7C15ULL;
        for (auto& channel : spread)
            for (auto& u : channel)
            {
                s ^= s >> 12;
                s ^= s << 25;
                s ^= s >> 27;
                u = (double) ((s * 0x2545F4914F6CDD1DULL) >> 11) / 4503599627370496.0 - 1.0;
            }
    }

    /** What the networks delay the signal by, in the stage's samples. */
    static constexpr int delay = []
    {
        if constexpr (requires { Traits::delaySamples; })
            return Traits::delaySamples;
        return 0;
    }();

    Rate rate() const noexcept override { return Traits::rate; }
    double latencySamples() const noexcept override { return Traits::rate == Rate::oversampled ? 0.5 * delay : (double) delay; }

    void prepare (double stageRate, int maxSamples, int numChannelsIn) override
    {
        numChannels = std::clamp (numChannelsIn, 1, 2);
        for (auto& v : voices)
            for (int c = 0; c < 2; ++c)
            {
                v.networks[(size_t) c].setChannel (c);
                v.networks[(size_t) c].prepare (stageRate);
            }
        for (auto& b : previous)
            b.assign ((size_t) maxSamples, 0.0);
        for (auto& b : late)
            b.assign ((size_t) maxSamples, 0.0);
        clearDelay();
        mid.assign ((size_t) maxSamples, 0.0);
        side.assign ((size_t) maxSamples, 0.0);

        noiseSources[0].prepare (stageRate, Traits::noiseSpec(), 0x51ED2701ULL);
        noiseSources[1].prepare (stageRate, Traits::noiseSpec(), 0x6A09E667ULL);
        fadeLength = std::max (1, (int) std::lround (switchSeconds * stageRate));
        warmTicks = std::max (1, (int) std::ceil (switchSeconds * stageRate / stepSamples));
    }

    void settings (const ModelSettings& s) noexcept
    {
        pots = Traits::potsFor (s.eq);
        key = { Traits::switchesOf (pots), s.eqIn, s.tolerance <= 0.0, numChannels == 2 ? s.stereo : StereoMode::stereo };
        tolerance = s.tolerance;
        noise = s.noise;
    }

    /** Designs the networks for the latest settings at once and clears every state. Not real-time safe. */
    void build() noexcept
    {
        beginBuild();
        while (! ready)
            tick();
    }

    /** build(), its designs spread over the following blocks; the stage passes the signal until ready. */
    void beginBuild() noexcept
    {
        clock = 0;
        fadeRemaining = 0;
        building = false;
        warming = 0;
        ready = false;
        active = 0;
        gridPhase = 0;
        start (0);
        for (auto& n : noiseSources)
            n.reset();
    }

    bool isReady() const noexcept { return ready; }

    /** Clears every state and keeps the designs; a running fade completes, a change in progress restarts. */
    void reset() noexcept override
    {
        for (auto& v : voices)
            for (auto& n : v.networks)
                n.clear();
        fadeRemaining = 0;
        building = false;
        warming = 0;
        gridPhase = 0;
        clock = 0;
        clearDelay();
        if (ready)
            align (voices[(size_t) active]);
        for (auto& n : noiseSources)
            n.reset();
    }

    void process (double* const* channels, int numChannelsIn, int n, StageContext&) noexcept override
    {
        const int numCh = std::min (numChannelsIn, numChannels);
        if (noise > 0.0 && numCh == 2)
        {
            // Both channels' generators in one loop: two independent chains the core overlaps.
            for (int i = 0; i < n; ++i)
            {
                const auto l = noiseSources[0].next(), r = noiseSources[1].next();
                channels[0][i] += noise * l;
                channels[1][i] += noise * r;
            }
        }
        else if (noise > 0.0)
            for (int i = 0; i < n; ++i)
                channels[0][i] += noise * noiseSources[0].next();

        // A set being built or warmed keeps the pots of its own design steps and glides on from
        // them when it fades in: only the active set re-designs as the knobs move.
        if (ready)
            setPots (voices[(size_t) active]);

        // Switch changes and design steps on a grid of their own, so the output does not depend
        // on the host's block sizes.
        for (int done = 0; done < n;)
        {
            if (gridPhase == 0)
                tick();
            const int length = std::min (stepSamples - gridPhase, n - done);
            std::array<double*, 2> at { channels[0] + done, numCh > 1 ? channels[1] + done : nullptr };
            render (at.data(), numCh, length);
            gridPhase = (gridPhase + length) % stepSamples;
            clock += length;
            done += length;
        }
    }

    /** The network as it runs now (channel 0 of the active set): realised, or the netlists' H(s). */
    std::complex<double> response (double hz, bool analog) const noexcept
    {
        const auto& v = voices[(size_t) active];
        if (! ready || ! v.key.eqIn)
            return 1.0;
        return analog ? v.networks[0].analogResponse (hz) : v.networks[0].response (hz);
    }

    /** True while a switch change is built, warmed up or crossfaded. */
    bool switching() const noexcept { return fadeRemaining > 0 || building || warming > 0; }

private:
    /** The switch positions and modes a set is built for: changing one crossfades. */
    struct Key
    {
        typename Traits::Switches switches {};
        bool eqIn = true;
        bool linked = true;     // both channels through channel 0's networks (no Tolerance spread)
        StereoMode stereo = StereoMode::stereo;

        bool operator== (const Key&) const = default;
    };

    struct Voice
    {
        Key key;
        double tolerance = 0.0;
        std::array<typename Traits::Channel, 2> networks;
    };

    /** The pots on the switches and the spread a voice is built for. */
    Pots voicePots (const Voice& v, int c) const noexcept
    {
        auto p = pots;
        if (v.tolerance > 0.0)
            Traits::spread (p, spread[(size_t) c].data(), maxSpread * v.tolerance);
        Traits::setSwitches (p, v.key.switches);
        return p;
    }

    /** Starts building a voice for the current key, one bounded step per tick(). */
    void start (int index) noexcept
    {
        target = index;
        voices[(size_t) index].key = key;
        voices[(size_t) index].tolerance = tolerance;
        stepChannel = 0;
        networkStarted = false;
    }

    /** One bounded design step of the voice being built; true when the voice is complete. */
    bool advance() noexcept
    {
        auto& v = voices[(size_t) target];
        // A voice off EQ In runs no network; a linked one runs channel 0's for both.
        if (! v.key.eqIn)
            return true;
        auto& network = v.networks[(size_t) stepChannel];
        if (! networkStarted)
            network.beginReset (voicePots (v, stepChannel));
        networkStarted = ! network.resetStep();
        if (networkStarted)
            return false;
        return ++stepChannel >= (v.key.linked ? 1 : numChannels);
    }

    /** Every stepSamples: builds the first voice, or takes a switch change one step further. */
    void tick() noexcept
    {
        if (! ready)
        {
            if (advance())
            {
                ready = true;
                align (voices[(size_t) active]);
                setPots (voices[(size_t) active]);
            }
            return;
        }
        if (building || warming > 0)
        {
            if (key == voices[(size_t) active].key)
            {
                building = false;       // changed back before the new voice was heard
                warming = 0;
                return;
            }
            if (! (key == voices[(size_t) target].key))
            {
                start (target);
                building = true;
                warming = 0;
            }
            if (building)
            {
                if (advance())
                    warmUp();
                return;
            }
            if (--warming == 0)
                fadeIn();
            return;
        }
        // A switch change waits for a running crossfade to finish.
        if (fadeRemaining == 0 && ! (key == voices[(size_t) active].key))
        {
            start (1 - active);
            building = true;
            if (advance())
                warmUp();
        }
    }

    /** The new networks start from rest: they run unheard on the input first, so the transient of
        starting (the bands ringing up) has died away before they are heard. */
    void warmUp() noexcept
    {
        building = false;
        warming = warmTicks;
        align (voices[(size_t) target]);
    }

    /** A voice's networks onto the stage's clock, as they start to run (Network::align()). */
    void align (Voice& v) noexcept
    {
        for (auto& n : v.networks)
            n.align (clock);
    }

    void fadeIn() noexcept
    {
        building = false;
        warming = 0;
        active = target;
        fadeRemaining = fadeLength;
        setPots (voices[(size_t) active]);
    }

    void render (double* const* channels, int numCh, int n) noexcept
    {
        if constexpr (delay > 0)
        {
            for (int c = 0; c < numCh; ++c)
            {
                auto at = delayAt;
                for (int i = 0; i < n; ++i)
                {
                    late[(size_t) c][(size_t) i] = std::exchange (held[(size_t) c][(size_t) at], channels[c][i]);
                    at = at + 1 == delay ? 0 : at + 1;
                }
            }
            delayAt = (delayAt + n) % delay;
        }
        if (! ready)
        {
            passLate (channels, numCh, n);
            return;
        }
        auto& now = voices[(size_t) active];
        std::array<double*, 2> copy { previous[0].data(), previous[1].data() };
        if (warming > 0)
        {
            for (int c = 0; c < numCh; ++c)
                std::copy (channels[c], channels[c] + n, copy[(size_t) c]);
            run (voices[(size_t) target], copy.data(), numCh, n);
        }
        if (fadeRemaining > 0)
        {
            // The fading set keeps the pots it had: the current ones may follow another set's laws.
            auto& old = voices[(size_t) (1 - active)];
            for (int c = 0; c < numCh; ++c)
                std::copy (channels[c], channels[c] + n, copy[(size_t) c]);
            run (old, copy.data(), numCh, n);
            run (now, channels, numCh, n);
            for (int i = 0; i < n; ++i)
            {
                // A raised cosine: no slope where the fade starts or ends.
                const auto t = 1.0 - (double) std::max (0, fadeRemaining - i) / (double) fadeLength;
                const auto p = 0.5 - 0.5 * std::cos (std::numbers::pi * t);
                for (int c = 0; c < numCh; ++c)
                    channels[c][i] = copy[(size_t) c][i] + p * (channels[c][i] - copy[(size_t) c][i]);
            }
            fadeRemaining = std::max (0, fadeRemaining - n);
            return;
        }
        run (now, channels, numCh, n);
    }

    /**
        The current pots, on the switches the voice was built for. Pots under other laws leave it
        as it is, and so does a Tolerance on the other side of 0 (the voice keeps its spread while
        it fades out).
    */
    void setPots (Voice& v) noexcept
    {
        if (! v.key.eqIn || ! Traits::glides (v.key.switches, pots) || v.key.linked != (tolerance <= 0.0))
            return;
        v.tolerance = tolerance;
        for (int c = 0; c < (v.key.linked ? 1 : numChannels); ++c)
            v.networks[(size_t) c].setPots (voicePots (v, c));
    }

    void run (Voice& v, double* const* ch, int numCh, int n) noexcept
    {
        if (! v.key.eqIn)
        {
            passLate (ch, numCh, n);
            return;
        }
        auto& left = v.networks[0];
        if (numCh == 1 || v.key.stereo == StereoMode::stereo)
        {
            if (numCh == 2 && ! v.key.linked)
                left.processPair (v.networks[1], ch[0], ch[1], n);
            else
                left.process (ch, numCh, n);
            return;
        }
        // Mid or Side: only that half goes through the network; the amps stay L/R.
        for (int i = 0; i < n; ++i)
        {
            mid[(size_t) i] = 0.5 * (ch[0][i] + ch[1][i]);
            side[(size_t) i] = 0.5 * (ch[0][i] - ch[1][i]);
        }
        double* half[] { v.key.stereo == StereoMode::mid ? mid.data() : side.data() };
        left.process (half, 1, n);
        if constexpr (delay > 0)
        {
            const auto sign = v.key.stereo == StereoMode::mid ? -0.5 : 0.5;
            auto& other = v.key.stereo == StereoMode::mid ? side : mid;
            for (int i = 0; i < n; ++i)
                other[(size_t) i] = 0.5 * late[0][(size_t) i] + sign * late[1][(size_t) i];
        }
        for (int i = 0; i < n; ++i)
        {
            ch[0][i] = mid[(size_t) i] + side[(size_t) i];
            ch[1][i] = mid[(size_t) i] - side[(size_t) i];
        }
    }

    /** What the networks do not touch, as late as what they do. */
    void passLate (double* const* ch, int numCh, int n) const noexcept
    {
        if constexpr (delay > 0)
            for (int c = 0; c < numCh; ++c)
                std::copy_n (late[(size_t) c].data(), n, ch[c]);
    }

    void clearDelay() noexcept
    {
        held = {};
        delayAt = 0;
    }

    std::array<Voice, 2> voices;
    int active = 0, numChannels = 2, fadeLength = 1, fadeRemaining = 0, warmTicks = 1, warming = 0;
    int target = 0, stepChannel = 0, gridPhase = 0;
    std::int64_t clock = 0;     // samples since the first build or the last reset
    bool ready = false, building = false, networkStarted = false;
    Pots pots;
    Key key;
    double tolerance = 0.0, noise = 0.0;
    std::array<std::array<double, (size_t) Traits::numSpread>, 2> spread {};
    std::array<HissAndHum, 2> noiseSources;
    std::array<std::vector<double>, 2> previous, late;
    std::array<std::array<double, (size_t) std::max (1, delay)>, 2> held {};
    int delayAt = 0;
    std::vector<double> mid, side;
};

} // namespace viridian::dsp
