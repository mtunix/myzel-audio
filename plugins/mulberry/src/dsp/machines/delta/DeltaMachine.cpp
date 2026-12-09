#include "dsp/machines/delta/DeltaMachine.h"

#include "dsp/MachineInfo.h"

namespace mulberry::dsp
{

namespace delta
{

namespace
{
    // The steady-clock recurrences hold only for the exact clock step they were made for.
    bool sameStep (double a, double b) noexcept { return ! (a < b || a > b); }

    // Largest |p dt| turned by smallExp() instead of an exp.
    constexpr double smallTurn = 0.01;

    // SlotMemory's bit store is used in whole checkpoints.
    static_assert (SlotMemory::bitCapacity % 4 == 0);
}

const ModalFilter<Line::modes>& Line::filter() noexcept
{
    static const auto f = ModalFilter<modes>::butterworth (filterHz);
    return f;
}

void Line::prepare (double sampleRate, float* heldMemory, float* modeMemory, int capacityBits) noexcept
{
    fs = sampleRate;
    T = 1.0 / sampleRate;
    held = heldMemory;
    modeStore = modeMemory;
    size = capacityBits & ~3;
    const auto& f = filter();
    poleSize = 0.0;
    for (size_t i = 0; i < (size_t) modes; ++i)
    {
        pole[i] = f.poles[i];
        residue[i] = f.residues[i];
        gain[i] = -f.residues[i] / f.poles[i];     // a mode's steady state per unit held value
        hostStep[i] = std::exp (f.poles[i] * T);
        poleSize = std::max (poleSize, std::abs (f.poles[i]));
    }
    clockHz = 0.0;
    step = 0.0;
    period = 0.0;
    reset();
}

void Line::reset() noexcept
{
    // The store is not touched: reads only reach bits written since (read() checks the count).
    xi = {};
    mRe = {};
    mIm = {};
    h = 0.0;
    codec.reset();
    phase = 0.0;
    count = 0;
    position = 0;
    phasorStep = -1.0;
    advanceTicks = -1;
    exactNext = true;
}

void Line::setClock (double hz, bool exact) noexcept
{
    const auto s = std::clamp (hz, 1000.0, 4.0e6) / fs;
    if (sameStep (s, step))
        return;
    const auto from = period;
    step = s;
    clockHz = s * fs;
    period = 1.0 / clockHz;
    const auto turn = period - from;
    if (exact || from <= 0.0 || std::abs (turn) * poleSize >= smallTurn)
    {
        for (size_t i = 0; i < (size_t) modes; ++i)
        {
            tick[i] = std::exp (pole[i] * period);
            untick[i] = std::exp (-pole[i] * period);
        }
        exactNext = true;
    }
    else
        for (size_t i = 0; i < (size_t) modes; ++i)
        {
            tick[i] *= smallExp (pole[i] * turn);
            untick[i] *= smallExp (-pole[i] * turn);
        }
}

Line::Period Line::begin() noexcept
{
    Period p;
    const auto start = phase;
    phase += step;
    const auto first = std::floor (start);
    p.n = (int) (std::floor (phase) - first);
    p.n0 = (int) std::floor (step);
    const auto since = start - first;       // ticks from the last tick to the period start, at the last clock

    // The phasor at the period start, measured at this period's clock: e^(p since / f). At a steady
    // clock it is the last one; a small clock move turns it, a large one (or the block's anchor) recomputes.
    const auto steady = sameStep (phasorStep, step);
    const auto turn = since * (period - phasorPeriod);
    p.exact = ! steady && (exactNext || phasorStep < 0.0 || std::abs (turn) * poleSize >= smallTurn);
    for (size_t i = 0; i < (size_t) modes; ++i)
        p.carried[i] = steady ? phasor[i] : (p.exact ? std::exp (pole[i] * (since * period)) : phasor[i] * smallExp (pole[i] * turn));

    // The pre-filter's output terms r xi e^(p t) at the first tick, (1 - since) ticks after the period start.
    if (p.n > 0)
        for (size_t i = 0; i < (size_t) modes; ++i)
            p.c[i] = residue[i] * xi[i] * tick[i] * (std::conj (p.carried[i]) / std::norm (p.carried[i]));
    return p;
}

void Line::finish (const Period& p) noexcept
{
    // The phasor at the period end: T later, less the n ticks.
    if (p.exact || advanceTicks != p.n0 || std::abs ((period - advancePeriod) * (double) p.n0) * poleSize >= smallTurn)
        for (size_t i = 0; i < (size_t) modes; ++i)
            advance[i] = std::exp (pole[i] * (T - (double) p.n0 * period));
    else if (! sameStep (advancePeriod, period))
        for (size_t i = 0; i < (size_t) modes; ++i)
            advance[i] *= smallExp (pole[i] * (-(double) p.n0 * (period - advancePeriod)));
    advanceTicks = p.n0;
    advancePeriod = period;

    if (p.exact)
        for (size_t i = 0; i < (size_t) modes; ++i)
            phasor[i] = std::exp (pole[i] * ((phase - std::floor (phase)) * period));
    else
        for (size_t i = 0; i < (size_t) modes; ++i)
            phasor[i] = p.carried[i] * (p.n == p.n0 ? advance[i] : advance[i] * untick[i]);
    phasorStep = step;
    phasorPeriod = period;
    exactNext = false;

    if (phase > 1.0e9)
        phase -= std::floor (phase);
}

/** A period's ticks for one line, in locals (real arithmetic: std::complex's multiply checks for NaN on every call). */
struct Line::Ticker
{
    Ticker (Line& l, const Factors& c) noexcept
        : line (l),
          c0r (c[0].real()), c0i (c[0].imag()), c1r (c[1].real()), c1i (c[1].imag()),
          t0r (l.tick[0].real()), t0i (l.tick[0].imag()), t1r (l.tick[1].real()), t1i (l.tick[1].imag()),
          g0r (l.gain[0].real()), g0i (l.gain[0].imag()), g1r (l.gain[1].real()), g1i (l.gain[1].imag()),
          m0r (l.mRe[0]), m0i (l.mIm[0]), m1r (l.mRe[1]), m1i (l.mIm[1]),
          v (l.h), dm (l.codec), pos (l.position), held (l.held), modeStore (l.modeStore), size (l.size)
    {
    }

    template <bool noisy>
    void tick (const CodecConstants& k, WhiteNoise& noise) noexcept
    {
        auto x = 2.0 * (c0r + c1r);
        {
            const auto r0 = c0r * t0r - c0i * t0i;
            c0i = c0r * t0i + c0i * t0r;
            c0r = r0;
            const auto r1 = c1r * t1r - c1i * t1i;
            c1i = c1r * t1i + c1i * t1r;
            c1r = r1;
        }
        if constexpr (noisy)
            x += k.sigma * (double) noise.next();

        // The output modes across the interval since the last tick, over the value held there.
        {
            const auto d0r = m0r - g0r * v, d0i = m0i - g0i * v;
            const auto d1r = m1r - g1r * v, d1i = m1i - g1i * v;
            m0r = g0r * v + (d0r * t0r - d0i * t0i);
            m0i = g0i * v + (d0r * t0i + d0i * t0r);
            m1r = g1r * v + (d1r * t1r - d1i * t1i);
            m1i = g1i * v + (d1r * t1i + d1i * t1r);
        }

        v = dm.apply (dm.compare (x, k), k);

        held[pos] = (float) v;
        if ((pos & 3) == 0)
        {
            auto* m = modeStore + pos;
            m[0] = (float) m0r;
            m[1] = (float) m0i;
            m[2] = (float) m1r;
            m[3] = (float) m1i;
        }
        if (++pos == size)
            pos = 0;
    }

    void store (int n) noexcept
    {
        line.mRe = { m0r, m1r };
        line.mIm = { m0i, m1i };
        line.h = v;
        line.codec = dm;
        line.position = pos;
        line.count += n;
    }

    Line& line;
    double c0r, c0i, c1r, c1i;
    const double t0r, t0i, t1r, t1i, g0r, g0i, g1r, g1i;
    double m0r, m0i, m1r, m1i, v;
    Codec dm;
    int pos;
    float* const held;
    float* const modeStore;
    const int size;
};

namespace
{
    template <bool noisy, typename Ticker>
    void tickPair (Ticker& a, int na, Ticker& b, int nb, const CodecConstants& k, WhiteNoise& noiseA, WhiteNoise& noiseB) noexcept
    {
        const auto both = std::min (na, nb);
        for (int t = 0; t < both; ++t)
        {
            a.template tick<noisy> (k, noiseA);
            b.template tick<noisy> (k, noiseB);
        }
        for (int t = both; t < na; ++t)
            a.template tick<noisy> (k, noiseA);
        for (int t = both; t < nb; ++t)
            b.template tick<noisy> (k, noiseB);
    }
}

void Line::run (const CodecConstants& k, WhiteNoise& noise) noexcept
{
    const auto p = begin();
    if (p.n > 0)
    {
        Ticker t (*this, p.c);
        if (k.sigma > 0.0)
            for (int i = 0; i < p.n; ++i)
                t.tick<true> (k, noise);
        else
            for (int i = 0; i < p.n; ++i)
                t.tick<false> (k, noise);
        t.store (p.n);
    }
    finish (p);
}

void Line::runPair (Line& a, Line& b, const CodecConstants& k, WhiteNoise& noiseA, WhiteNoise& noiseB) noexcept
{
    const auto pa = a.begin(), pb = b.begin();
    {
        Ticker ta (a, pa.c), tb (b, pb.c);
        if (k.sigma > 0.0)
            tickPair<true> (ta, pa.n, tb, pb.n, k, noiseA, noiseB);
        else
            tickPair<false> (ta, pa.n, tb, pb.n, k, noiseA, noiseB);
        ta.store (pa.n);
        tb.store (pb.n);
    }
    a.finish (pa);
    b.finish (pb);
}

double Line::read (int bitsBack) const noexcept
{
    return readWith (bitsBack, tick, phasor);
}

void Line::keepEarlierClock() noexcept
{
    earlierTick = tick;
    // Exact every 64 points, a step's product in between.
    Factors stepTurn;
    for (size_t i = 0; i < (size_t) modes; ++i)
        stepTurn[i] = std::exp (pole[i] * (period / (double) earlierSteps));
    for (int j = 0; j <= earlierSteps; ++j)
        for (size_t i = 0; i < (size_t) modes; ++i)
            earlierTurn[(size_t) j][i] = j % 64 == 0 ? std::exp (pole[i] * ((double) j / (double) earlierSteps * period))
                                                     : earlierTurn[(size_t) j - 1][i] * stepTurn[i];
}

double Line::readEarlier (int bitsBack, double ticksAfter) const noexcept
{
    // Linear between the table's points: within 6e-6 at the lowest clock (16 kHz), 3e-9 at 700 kHz.
    const auto u = std::clamp (ticksAfter, 0.0, 1.0) * (double) earlierSteps;
    const auto j = std::min ((int) u, earlierSteps - 1);
    const auto f = u - (double) j;
    const auto& a = earlierTurn[(size_t) j];
    const auto& b = earlierTurn[(size_t) j + 1];
    Factors toInstant;
    for (size_t i = 0; i < (size_t) modes; ++i)
        toInstant[i] = { a[i].real() + f * (b[i].real() - a[i].real()), a[i].imag() + f * (b[i].imag() - a[i].imag()) };
    return readWith (bitsBack, earlierTick, toInstant);
}

double Line::readWith (int bitsBack, const Factors& stepTick, const Factors& toInstant) const noexcept
{
    if ((long long) bitsBack >= count)
        return 0.0;
    auto i = position - 1 - bitsBack;
    if (i < 0)
        i += size;

    // From the checkpoint at or before the bit, step the modes over the bits in between.
    const auto c = i & ~3;
    const auto* m = modeStore + c;
    double m0r = m[0], m0i = m[1], m1r = m[2], m1i = m[3];
    const auto t0r = stepTick[0].real(), t0i = stepTick[0].imag(), t1r = stepTick[1].real(), t1i = stepTick[1].imag();
    const auto g0r = gain[0].real(), g0i = gain[0].imag(), g1r = gain[1].real(), g1i = gain[1].imag();
    for (auto j = c; j < i; ++j)
    {
        const auto v = (double) held[j];
        const auto d0r = m0r - g0r * v, d0i = m0i - g0i * v;
        const auto d1r = m1r - g1r * v, d1i = m1i - g1i * v;
        m0r = g0r * v + (d0r * t0r - d0i * t0i);
        m0i = g0i * v + (d0r * t0i + d0i * t0r);
        m1r = g1r * v + (d1r * t1r - d1i * t1i);
        m1i = g1i * v + (d1r * t1i + d1i * t1r);
    }

    // The bit's value held from its instant to the host instant (the newest tick's delta later).
    const auto v = (double) held[i];
    const auto p0r = toInstant[0].real(), p0i = toInstant[0].imag(), p1r = toInstant[1].real(), p1i = toInstant[1].imag();
    const auto d0r = m0r - g0r * v, d0i = m0i - g0i * v;
    const auto d1r = m1r - g1r * v, d1i = m1i - g1i * v;
    return 2.0 * (g0r * v + (d0r * p0r - d0i * p0i) + g1r * v + (d1r * p1r - d1i * p1i));
}

void Line::end (double u) noexcept
{
    for (size_t i = 0; i < (size_t) modes; ++i)
        xi[i] = hostStep[i] * xi[i] + u * T;
}

void Line::flush() noexcept
{
    // The filters' modes only: the codec's guards are per tick, so a decoder depends on the bits alone.
    for (auto& v : xi)
        if (std::abs (v.real()) < 1.0e-30 && std::abs (v.imag()) < 1.0e-30)
            v = {};
    for (size_t i = 0; i < (size_t) modes; ++i)
        if (std::abs (mRe[i]) < 1.0e-30 && std::abs (mIm[i]) < 1.0e-30)
            mRe[i] = mIm[i] = 0.0;
}

} // namespace delta

double DeltaMachine::filterDelay() noexcept
{
    static const auto d = filterPairDelay (delta::Line::filter());
    return d;
}

double DeltaMachine::clockFor (double timeSeconds, int bits) noexcept
{
    // The echo is the bits, the decoder's half-tick hold and the filters: bits / f + 0.5 / f + delay = Time.
    const auto t = std::max (timeSeconds - filterDelay(), 1.0e-4);
    return std::min (((double) bits + codecDelayTicks) / t, maxClock);
}

namespace
{
    bool sameValue (double a, double b) noexcept { return ! (a < b || a > b); }

    // E(f) over log f, from below the lowest clock (64k at 4 s, 16.4 kHz) to the cap.
    constexpr double tableLowHz = 8000.0;
    constexpr int tablePoints = 1024;

    const std::array<double, tablePoints>& excessTable() noexcept
    {
        static const auto table = []
        {
            std::array<double, tablePoints> t {};
            const auto octaves = std::log2 (DeltaMachine::maxClock / tableLowHz);
            for (int i = 0; i < tablePoints; ++i)
                t[(size_t) i] = DeltaMachine::computeLoopExcess (tableLowHz * std::exp2 (octaves * i / (tablePoints - 1)));
            return t;
        }();
        return table;
    }
}

double DeltaMachine::computeLoopExcess (double clock) noexcept
{
    return imageExcess (delta::Line::filter(), clock) * std::pow (10.0, delta::codecTrimDb (clock) / 20.0);
}

double DeltaMachine::loopExcess (double clock) noexcept
{
    const auto& t = excessTable();
    const auto x = std::clamp (std::log2 (clock / tableLowHz) / std::log2 (maxClock / tableLowHz), 0.0, 1.0) * (tablePoints - 1);
    const auto i = std::min ((int) x, tablePoints - 2);
    const auto f = x - (double) i;
    return t[(size_t) i] + f * (t[(size_t) i + 1] - t[(size_t) i]);
}

void DeltaMachine::prepare (double sampleRate, SlotMemory& memory)
{
    fs = sampleRate;
    // The function statics are made here, not first on the audio thread.
    delta::Line::filter();
    filterDelay();
    excessTable();
    for (size_t l = 0; l < 2; ++l)
    {
        auto& line = lines[l];
        line.core.prepare (fs, memory.audio[l].data(), memory.positionOffset[l].data(), SlotMemory::bitCapacity);
        line.drift.setSeed (randomSeed * 3301u + 7u * (uint32_t) (l + 1));
        line.noise.setSeed (randomSeed * 9871u + 13u * (uint32_t) (l + 1));
    }
    reset();
}

void DeltaMachine::reset() noexcept
{
    for (size_t l = 0; l < 2; ++l)
    {
        auto& line = lines[l];
        line.core.reset();
        line.frontEnd.reset();
        line.noise.reset();
        line.clock = 0.0;
        line.timeMs = 0.0f;
        line.gain = 1.0;
        line.drift.reset();
        line.lfoPhase = l == 0 ? 0.0 : 0.31;
        line.modulation = 0.0;
        line.now = line.from = {};
        line.fade = 1.0f;
        line.bits = 0;
        line.refillStart = -1;
    }
    adapt = 0.5;
    dualMix = 0.0;
    codecAdapt = codecNoise = -1.0;
    snapNext = true;
}

double DeltaMachine::tapPosition (const Taps& t, const ReadList::Entry& e, double leadSeconds, double feedbackSeconds, double& loopSeconds) noexcept
{
    // A tap is a fixed bit: the clock moves the time, not the taps (as Bucket's stages). Output
    // reads already take the Drive stage's lead off their offset, which the shortened span gives
    // back; feedback reads keep the lead's share (as the span's own) and step back over the diffuser.
    const auto fraction = (double) e.read.fraction;
    loopSeconds = e.feedback ? fraction * leadSeconds + feedbackSeconds : 0.0;
    const auto offset = (double) e.read.offsetMs * 0.001 + (e.feedback ? 0.0 : leadSeconds);
    return fraction * t.span + offset * t.clock - codecDelayTicks;
}

int DeltaMachine::toBits (double position) noexcept
{
    return (int) std::clamp (std::lround (position), 1L, (long) SlotMemory::bitCapacity - 8);
}

void DeltaMachine::process (LoopContext& loop, const std::array<ReadList, 2>& reads,
                            const MachineSettings& s, int n) noexcept
{
    const auto bits = character::memoryBits (s.paramA);
    const auto adaptTarget = (double) character::adapt (s.paramB);
    adapt = snapNext ? adaptTarget : adapt + (adaptTarget - adapt) * (1.0 - std::exp (-(double) n / ((double) adaptGlideMs * 0.001 * fs)));
    if (std::abs (adapt - adaptTarget) < 1.0e-4)
        adapt = adaptTarget;
    const auto noiseLevel = (double) noiseGain (s.noise);
    if (! sameValue (adapt, codecAdapt) || ! sameValue (noiseLevel, codecNoise))
    {
        codec = delta::CodecConstants::make (adapt, noiseLevel);
        codecAdapt = adapt;
        codecNoise = noiseLevel;
    }

    const auto dualStep = (double) n / (0.1 * fs);
    dualMix = snapNext ? (s.twoTransports ? 1.0 : 0.0) : std::clamp (dualMix + (s.twoTransports ? dualStep : -dualStep), 0.0, 1.0);

    // Clock: follows Time (glide), wobbles with a sine LFO (and a little drift).
    const auto scale = maps::wobbleScale (s.wobble);
    const auto shape = shapeGains (s.wobbleShape, driftShare);
    const auto rate = wobbleHz * std::clamp (s.wobbleRate, 0.1f, 8.0f);
    const auto depth = (double) scale * wobbleDeviation;
    const auto glide = 1.0 - std::exp (-(double) n / (clockGlideMs * 0.001 * fs));
    const auto lead = s.outputLeadSamples / fs;
    const auto first = snapNext;

    std::array<double, 2> modulation {};
    std::array<double, 2> clockFrom {}, clockRatio {};
    for (size_t l = 0; l < 2; ++l)
    {
        auto& line = lines[l];
        const auto timeS = (double) std::clamp (s.timeMs[l], maps::minTimeMs, maps::maxTimeMs) * 0.001;
        const auto target = clockFor (timeS - lead, bits);
        const auto memoryChanged = ! first && bits != line.bits;
        line.bits = bits;
        // A Memory change steps the clock: the refill below keeps the echo at Time, without a glide.
        const auto snap = first || memoryChanged;
        clockFrom[l] = snap ? target : line.clock;
        line.clock = snap ? target : line.clock * std::pow (target / line.clock, glide);
        clockRatio[l] = std::pow (line.clock / clockFrom[l], 1.0 / n);
        // Below a memory's shortest time the clock is capped and fewer bits are used.
        line.timeMs = line.clock < maxClock * 0.999 ? (float) ((((double) bits + codecDelayTicks) / line.clock + filterDelay() + lead) * 1000.0)
                                                    : (float) (timeS * 1000.0);
        line.lfoPhase += (double) rate * n / fs;
        line.lfoPhase -= std::floor (line.lfoPhase);
        line.drift.setRate (rate * 1.7f, fs);
        const auto sine = std::sin (2.0 * std::numbers::pi * line.lfoPhase);
        modulation[l] = depth * ((1.0 - driftShare) * shape.periodic * sine + driftShare * shape.random * (double) line.drift.advance (n));

        // Taps from the target clock. The span is the memory itself until the clock caps: there a
        // Time change moves the taps, and the two positions crossfade, as Rack's jumps.
        const Taps taps { (timeS - lead - filterDelay()) * target, target, line.clock };
        if (first)
        {
            line.now = line.from = taps;
            line.fade = 1.0f;
        }
        else if (memoryChanged)
        {
            line.from = line.now;
            line.now = taps;
            line.fade = 1.0f;
            line.refillStart = line.core.written();
            line.core.keepEarlierClock();
        }
        else if (line.refillStart >= 0)
            line.now = taps;
        else if (line.fade >= 1.0f)
        {
            if (std::abs (taps.span - line.now.span) > 0.5)
            {
                line.from = line.now;
                line.fade = 0.0f;
            }
            line.now = taps;
        }

        // The loop's normalisation follows the clock as it glides.
        line.gain = 1.0 / loopExcess (line.clock);
    }
    modulation[1] = modulation[0] + dualMix * (modulation[1] - modulation[0]);
    std::array<double, 2> modFrom {}, modStep {};
    for (size_t l = 0; l < 2; ++l)
    {
        modFrom[l] = first ? modulation[l] : lines[l].modulation;
        modStep[l] = (modulation[l] - modFrom[l]) / n;
        lines[l].modulation = modulation[l];
    }
    snapNext = false;

    // Taps as positions in bits; a feedback tap's loop delays (s) are converted at the gliding clock per sample.
    const auto feedbackSeconds = s.feedbackOffsetSamples / fs;
    std::array<std::array<double, ReadList::maxReads>, 2> tapBase {}, tapLoop {};
    std::array<std::array<int, ReadList::maxReads>, 2> tapNow {}, tapFrom {};
    std::array<int, 2> longestTap {};
    for (size_t l = 0; l < 2; ++l)
        for (int i = 0; i < reads[l].count; ++i)
        {
            const auto& e = reads[l].entries[(size_t) i];
            const auto ii = (size_t) i;
            double loopFrom = 0.0;
            tapBase[l][ii] = tapPosition (lines[l].now, e, lead, feedbackSeconds, tapLoop[l][ii]);
            tapNow[l][ii] = toBits (tapBase[l][ii] + tapLoop[l][ii] * lines[l].now.loopClock);
            tapFrom[l][ii] = toBits (tapPosition (lines[l].from, e, lead, feedbackSeconds, loopFrom) + loopFrom * lines[l].from.loopClock);
            longestTap[l] = std::max (longestTap[l], tapNow[l][ii]);
        }

    const auto fadeStep = 1.0f / std::max (1.0f, crossfadeMs * 0.001f * (float) fs);
    std::array<double, 2> gliding = clockFrom;

    std::array<bool, 2> moving {};
    for (size_t l = 0; l < 2; ++l)
        moving[l] = std::abs (clockRatio[l] - 1.0) > 1.0e-12;

    for (int k = 0; k < n; ++k)
    {
        std::array<float, numBuses> sum {};

        // The clock glides and wobbles per sample, so the clock instants never step; exact once a block.
        for (size_t l = 0; l < 2; ++l)
        {
            gliding[l] *= clockRatio[l];
            if (k == 0 || moving[l] || std::abs (modStep[l]) > 0.0)
                lines[l].core.setClock (gliding[l] * (1.0 + modFrom[l] + modStep[l] * (k + 1)), k == 0);
        }
        delta::Line::runPair (lines[0].core, lines[1].core, codec, lines[0].noise, lines[1].noise);

        for (size_t l = 0; l < 2; ++l)
        {
            auto& line = lines[l];
            const auto& list = reads[l];

            auto gNew = line.gain, gOld = 0.0;
            if (line.fade < 1.0f)
            {
                line.fade = std::min (1.0f, line.fade + fadeStep);
                const auto e = (double) (line.fade * line.fade * (3.0f - 2.0f * line.fade));
                gNew *= std::sin (e * 0.5 * std::numbers::pi);
                gOld = line.gain * std::cos (e * 0.5 * std::numbers::pi);
            }

            // After a Memory change, w new bits cover w / f_new of Time; the rest is old bits, read
            // at their own rate, y = D_old (1 - w / D_new) behind the change, until the new bits fill the tap.
            const auto refillBits = line.refillStart >= 0 ? line.core.written() - line.refillStart : -1LL;
            const auto refilled = refillBits >= 0 ? (double) refillBits + line.core.sinceTick() : -1.0;

            std::array<double, numBuses> value {};
            for (int i = 0; i < list.count; ++i)
            {
                const auto& e = list.entries[(size_t) i];
                const auto g = (double) planGain (e, k);
                if (g <= 0.0)
                    continue;
                const auto ii = (size_t) i;
                const auto d = moving[l] && e.feedback ? toBits (tapBase[l][ii] + tapLoop[l][ii] * gliding[l]) : tapNow[l][ii];
                double v;
                if (refilled >= 0.0 && refilled < (double) d)
                {
                    const auto y = (double) tapFrom[l][ii] * (1.0 - refilled / (double) d);
                    const auto whole = std::ceil (y);
                    v = line.core.readEarlier ((int) (refillBits + (long long) whole), whole - y);
                }
                else
                    v = line.core.read (d);
                v *= gNew;
                if (gOld > 0.0)
                    v += line.core.read (tapFrom[l][ii]) * gOld;
                v *= g;
                const auto weights = weightsAt (e, k);
                for (size_t b = 0; b < (size_t) numBuses; ++b)
                    value[b] += v * weights[b];
            }
            for (size_t b = 0; b < (size_t) numBuses; ++b)
                sum[b] += (float) value[b];
        }

        float rec0, rec1;
        loop.step (k, sum[feedback0], sum[feedback1], sum[outLeft], sum[outRight], rec0, rec1);
        const std::array<float, 2> rec { rec0, rec1 };

        for (size_t l = 0; l < 2; ++l)
            lines[l].core.end (lines[l].frontEnd.process ((double) rec[l], frontEndLimit));
    }

    for (size_t l = 0; l < 2; ++l)
    {
        auto& line = lines[l];
        if (line.refillStart >= 0 && line.core.written() - line.refillStart >= (long long) longestTap[l])
            line.refillStart = -1;
        line.core.flush();
    }
}

double DeltaMachine::predictedPassGain (double hz, const MachineSettings& s) const noexcept
{
    // A steady tone: both filters, the decoder's hold (sinc), the loop's normalisation.
    const auto bits = character::memoryBits (s.paramA);
    const auto timeS = (double) std::clamp (s.timeMs[0], maps::minTimeMs, maps::maxTimeMs) * 0.001;
    const auto clock = clockFor (timeS - s.outputLeadSamples / fs, bits);
    const auto x = std::numbers::pi * hz / clock;
    const auto hold = x > 1.0e-9 ? std::sin (x) / x : 1.0;
    const auto& f = delta::Line::filter();
    return std::abs (f.response (hz) * f.response (hz)) * std::abs (hold) / loopExcess (clock);
}

float DeltaMachine::currentTimeMs (int line) const noexcept
{
    return lines[(size_t) std::clamp (line, 0, 1)].timeMs;
}

} // namespace mulberry::dsp
