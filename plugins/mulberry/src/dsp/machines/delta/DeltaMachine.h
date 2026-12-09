#pragma once

#include "common/dsp/ClockedDomain.h"
#include "dsp/common/ClockedLoop.h"
#include "dsp/common/Modulation.h"
#include "dsp/common/OpAmpFrontEnd.h"
#include "dsp/machines/Machine.h"

#include <complex>

namespace mulberry::dsp
{

using myzel::dsp::ModalFilter;

namespace delta
{
    // The codec's constants are per bit: the same at every memory and clock (NOTES.md, The codec).
    inline constexpr double jayantP = 1.5, jayantQ = 0.66;  // one-bit-memory multipliers (Jayant 1970)
    inline constexpr double syllabicBits = 2048.0;          // CVSD syllabic filter time constant
    inline constexpr double leakBits = 8000.0;              // principal integrator leak
    inline constexpr double stepMax = 1.0 / 16.0;           // largest step: slope limit stepMax x clock
    inline constexpr double rail = 2.0;                     // integrator rails (record level)
    inline constexpr double restClear = 1.0e-6;             // with no step at all, the integrator clears below this
    inline constexpr double stepFloorNominal = 1.7e-4;      // the idle step at Noise 50 %
    inline constexpr double sigmaNominal = 1.7e-4;          // comparator input noise (RMS) at Noise 50 %

    /** e^z for a small z: the series to the fourth power, within 1e-12 for |z| < 0.01. */
    inline std::complex<double> smallExp (std::complex<double> z) noexcept
    {
        const auto x = z.real(), y = z.imag();
        // Horner: 1 + z (1 + z/2 (1 + z/3 (1 + z/4))), in real arithmetic.
        auto ar = 1.0 + 0.25 * x, ai = 0.25 * y;
        auto br = 1.0 + (x * ar - y * ai) / 3.0, bi = (x * ai + y * ar) / 3.0;
        ar = 1.0 + 0.5 * (x * br - y * bi);
        ai = 0.5 * (x * bi + y * br);
        return { 1.0 + x * ar - y * ai, x * ai + y * ar };
    }

    /** The codec's constants for an ADAPT and a Noise gain (noiseGain()). */
    struct CodecConstants
    {
        double a = 0.5, oneMinusA = 0.5;
        double betaS = 0.0, charge = 0.0, betaI = 0.0;
        double resolution = 0.0;                // comparator, step registers, Jayant's start
        double stepFloor = 0.0, sigma = 0.0;

        static CodecConstants make (double adapt, double noiseGain) noexcept
        {
            CodecConstants k;
            k.a = std::clamp (adapt, 0.0, 1.0);
            k.oneMinusA = 1.0 - k.a;
            k.betaS = std::exp (-1.0 / syllabicBits);
            k.charge = (1.0 - k.betaS) * stepMax;
            k.betaI = std::exp (-1.0 / leakBits);
            k.resolution = k.charge;
            k.stepFloor = noiseGain * stepFloorNominal;
            k.sigma = noiseGain * sigmaNominal;
            return k;
        }
    };

    /**
        The adaptive delta modulator. The encoder runs the comparator and then apply(); a decoder
        runs apply() on the received bits. apply() reads only the bit and the codec's own state,
        and every underflow guard is inside it, so a decoder reproduces the encoder's integrator
        bit for bit, whatever the clock: decoding at write time is decoding at read time.

        Two step generators share the bits and their currents add (ADAPT a blends them): the
        syllabic one (CVSD: a 3-bit run detector charges a leaky syllabic filter) and the instant
        one (Jayant: x P on a coincidence, x Q otherwise).
    */
    struct Codec
    {
        double y = 0.0, vc = 0.0, vj = 0.0;
        double b1 = 1.0, b2 = -1.0;             // the last two bits: an idle history, no run

        void reset() noexcept { *this = {}; }

        /** The comparator: +1 / -1, a tie continuing the idle pattern (never a run). */
        double compare (double x, const CodecConstants& k) const noexcept
        {
            const auto e = x - y;
            return e > k.resolution ? 1.0 : (e < -k.resolution ? -1.0 : -b1);
        }

        /** One bit: the step generators, the leaky integrator; returns the decoded value. */
        double apply (double b, const CodecConstants& k) noexcept
        {
            // Bits are +-1: equal bits multiply to +1.
            const auto same = b * b1 > 0.0;
            const auto run = same && b1 * b2 > 0.0;
            const auto c = k.betaS * vc + (run ? k.charge : 0.0);
            vc = c < k.resolution ? 0.0 : c;
            const auto grown = std::min (std::max (jayantP * vj, k.resolution), stepMax);
            const auto shrunk = jayantQ * vj;
            vj = same ? grown : (shrunk < k.resolution ? 0.0 : shrunk);
            const auto step = k.stepFloor + k.oneMinusA * vc + k.a * vj;
            const auto v = k.betaI * y + b * step;
            y = std::clamp (step <= 0.0 && std::abs (v) < restClear ? 0.0 : v, -rail, rail);
            b2 = b1;
            b1 = b;
            return y;
        }
    };

    /**
        One line of the machine core: the pre-filter sampled at the clock instants (Holters &
        Parker, from its modes), the codec, and the output filter's modes stepped over the decoded
        staircase and kept per bit, so a read D bits back is the output filter D ticks after that
        bit's instant (NOTES.md, Signal flow). The store is two floats per bit in borrowed memory:
        the decoded value for every bit, the output modes every fourth bit.

        Per host period: setClock(), run() (the period's ticks), read() for each tap, end() with
        the period's input sample. A clock that moves a little per period (wobble, a glide) turns
        the tick factors by small-argument series instead of exps; setClock (hz, true) computes
        them exactly (the machine does once per block).
    */
    class Line
    {
    public:
        using Factors = std::array<std::complex<double>, 2>;

        static constexpr int modes = 2;
        static constexpr double filterHz = 18000.0;     // pre- and output filter, 4-pole Butterworth each
        static constexpr int earlierSteps = 1024;       // the table for reads at an earlier clock

        /** The store's capacity is used in whole checkpoints (multiples of four bits). */
        void prepare (double sampleRate, float* heldMemory, float* modeMemory, int capacityBits) noexcept;
        void reset() noexcept;

        /** Clock for the coming host period (Hz). */
        void setClock (double hz, bool exact = false) noexcept;

        /** The ticks of the coming host period: sample, encode, decode, store. */
        void run (const CodecConstants& k, WhiteNoise& noise) noexcept;

        /** Two lines' run() at once, their ticks interleaved so the two codecs' serial chains overlap. */
        static void runPair (Line& a, Line& b, const CodecConstants& k, WhiteNoise& noiseA, WhiteNoise& noiseB) noexcept;

        /** The output filter at the host instant, D bits behind the newest bit; 0 before it was written. */
        double read (int bitsBack) const noexcept;

        /** Keeps the current clock for readEarlier(), before the clock steps. */
        void keepEarlierClock() noexcept;

        /** A bit written at the kept clock, evaluated `ticksAfter` (0 ... 1) of its ticks past it. */
        double readEarlier (int bitsBack, double ticksAfter) const noexcept;

        /** Ends the host period with its input sample (an impulse of area u T at the period end). */
        void end (double u) noexcept;

        void flush() noexcept;

        long long written() const noexcept { return count; }
        double sinceTick() const noexcept { return phase - std::floor (phase); }    // ticks from the newest to the host instant
        double clock() const noexcept { return clockHz; }
        int capacity() const noexcept { return size; }

        static const ModalFilter<modes>& filter() noexcept;

    private:
        double readWith (int bitsBack, const Factors& stepTick, const Factors& toInstant) const noexcept;

        struct Ticker;

        /** A period's start: its ticks, and the pre-filter's terms at the first one. */
        struct Period
        {
            int n = 0, n0 = 0;
            bool exact = false;
            Factors carried {}, c {};
        };

        Period begin() noexcept;
        void finish (const Period& p) noexcept;

        double fs = 48000.0, T = 1.0 / 48000.0;
        float* held = nullptr;
        float* modeStore = nullptr;
        int size = 0;

        Factors pole {}, residue {}, gain {}, hostStep {};
        double poleSize = 0.0;                  // the largest |p|: bounds the series' arguments
        Factors tick {}, untick {};             // e^(+-p / f): one tick
        Factors phasor {};                      // e^(p delta): the newest tick to the host instant
        Factors advance {};                     // e^(p (T - n0 / f)): phasor's step over a period with n0 ticks

        double clockHz = 0.0, step = 0.0, period = 0.0;     // period = 1 / clockHz
        double phasorStep = -1.0, phasorPeriod = 0.0;       // the clock the phasor was computed at
        double advancePeriod = 0.0;
        int advanceTicks = -1;
        bool exactNext = true;

        Factors earlierTick {};
        std::array<Factors, earlierSteps + 1> earlierTurn {};     // e^(p u / f_earlier), u on a grid over one tick

        std::array<std::complex<double>, modes> xi {};          // pre-filter modes at the period start
        std::array<double, modes> mRe {}, mIm {};               // output modes at the newest tick
        double h = 0.0;                                         // decoded value held since the newest tick
        Codec codec;
        double phase = 0.0;
        long long count = 0;
        int position = 0;
    };

    /**
        The codec's broadband trim on the loop's normalisation (dB): re-encoding adds grain on every
        pass, the more the lower the clock (the second term covers 50 - 100 kHz, NOTES.md).
    */
    inline double codecTrimDb (double clock) noexcept
    {
        const auto r = clock / 400000.0, low = clock / 100000.0;
        return 0.5 / (1.0 + r * r) + 0.05 + 0.75 / (1.0 + low * low * low * low);
    }
}

/**
    Delta: an adaptive delta modulation delay (ADM / CVSD around a bit memory), as the 1980s
    "ADM" rack units: an op-amp front end, an 18 kHz pre-filter, a 1-bit encoder at the clock, a
    bit memory of fixed size, the decoder and an 18 kHz output filter. Every repeat is encoded
    again, so grain and slope overload build down the trail.

    The clock is memory bits / Time (less the filters' and the codec's delay), capped at 2 MHz;
    longer times clock lower: grainier (about 9 dB per halving) and slope-limited sooner. A Time
    change moves the clock (a pitch glide); taps are fixed bits. A Memory change steps the clock and
    the taps read the old bits at their own rate until the new ones fill Time. Wobble is a sine
    LFO on the clock plus drift.

    Param A (Memory): 64k / 128k / 256k / 512k bits. Param B (Adapt): syllabic (CVSD) ... instant
    (Jayant). See NOTES.md.
*/
class DeltaMachine final : public EchoMachine
{
public:
    explicit DeltaMachine (uint32_t seed = 1) : randomSeed (seed) {}

    static constexpr double maxClock = 2.0e6;
    static constexpr double codecDelayTicks = 0.5;      // the decoder's zero-order hold
    static constexpr double frontEndLimit = 2.0;        // op-amp rails (record level), Rack's
    static constexpr double clockGlideMs = 60.0;
    static constexpr float crossfadeMs = 10.0f;         // taps that jump below a memory's shortest time
    static constexpr float adaptGlideMs = 20.0f;
    static constexpr float wobbleHz = 0.6f;             // x Wobble Rate
    static constexpr double wobbleDeviation = 0.0015;   // peak clock deviation at nominal Wobble
    static constexpr float driftShare = 0.2f;

    void prepare (double sampleRate, SlotMemory& memory) override;
    void reset() noexcept override;
    void process (LoopContext& loop, const std::array<ReadList, 2>& reads,
                  const MachineSettings& settings, int numSamples) noexcept override;
    double predictedPassGain (double hz, const MachineSettings& settings) const noexcept override;
    float currentTimeMs (int line) const noexcept override;

    /** Low-frequency group delay of the pre- and output filter together (s). */
    static double filterDelay() noexcept;

    /** The clock for a time (already less the Drive stage's lead) on a memory, capped. */
    static double clockFor (double timeSeconds, int bits) noexcept;

    /** The loop's normalisation at a clock: image excess times the codec trim (tabulated over log f). */
    static double loopExcess (double clock) noexcept;

    /** The same, computed: 22 us a call. */
    static double computeLoopExcess (double clock) noexcept;

private:
    /**
        Where the taps are: bits per Time (less the lead and the filters) at the target clock, and
        the clock that converts the loop's other delays (the Drive stage's lead, the diffuser) into
        feedback bits: the gliding one, so a Time change moves them with the clock, not at once.
    */
    struct Taps
    {
        double span = 0.0, clock = 1.0, loopClock = 1.0;
    };

    struct Line
    {
        delta::Line core;
        OpAmpFrontEnd frontEnd;
        WhiteNoise noise;
        double clock = 0.0;                 // gliding, before wobble
        float timeMs = 0.0f;
        double gain = 1.0;
        myzel::dsp::SmoothRandom drift;
        double lfoPhase = 0.0, modulation = 0.0;
        Taps now, from;
        float fade = 1.0f;
        int bits = 0;
        long long refillStart = -1;         // the newest bit when Memory changed; < 0: no refill
    };

    /** A tap's position in bits, less the loop's delays (`loopSeconds`, feedback taps only) that the caller converts. */
    static double tapPosition (const Taps& t, const ReadList::Entry& e, double leadSeconds, double feedbackSeconds, double& loopSeconds) noexcept;
    static int toBits (double position) noexcept;

    uint32_t randomSeed;
    double fs = 48000.0;
    std::array<Line, 2> lines;
    double adapt = 0.5;
    double dualMix = 0.0;
    delta::CodecConstants codec;
    double codecAdapt = -1.0, codecNoise = -1.0;
    bool snapNext = true;
};

} // namespace mulberry::dsp
