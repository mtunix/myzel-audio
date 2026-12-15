#include "support/GateCases.h"

#include "dsp/MachineInfo.h"
#include "dsp/machines/delta/DeltaMachine.h"

#include <cstdlib>
#include <fstream>

using namespace mulberry;
using namespace mulberry::analysis;

namespace
{
    // The gates at the machine's defaults (256k bits, ADAPT 0.5). The echo time from a burst: a
    // syllabic codec starting from rest loses a lone click. At Wobble 0 the flutter meter reads
    // the codec's grain (the clock is steady: see the test below). PLAN.md, Deviations.
    gates::GateOptions deltaGates()
    {
        gates::GateOptions o;
        o.paramA = info (Machine::delta).defaultA;
        o.paramB = info (Machine::delta).defaultB;
        o.holdParamA = o.paramA;
        o.holdParamB = o.paramB;
        o.burstEchoTime = true;
        o.stillFlutterPercent = 5.0e-4;
        return o;
    }

    constexpr double fs = 48000.0;

    /** One line of the core on its own store, as the Python reference runs it. */
    struct Core
    {
        explicit Core (double rate = fs, int capacity = 1 << 16) : held ((size_t) capacity), modes ((size_t) capacity)
        {
            line.prepare (rate, held.data(), modes.data(), capacity);
        }

        std::vector<float> held, modes;
        dsp::delta::Line line;
    };

    /** The Python reference's test signal: Bucket's, five times louder from a third to a half, then silence. */
    std::vector<double> testInput (size_t n)
    {
        std::vector<double> u (n);
        uint32_t state = 77u;
        for (size_t i = 0; i < n; ++i)
        {
            state ^= state << 13; state ^= state >> 17; state ^= state << 5;
            const auto noise = (double) state / 4294967296.0 - 0.5;
            const auto g = i < n / 3 ? 1.0 : (i < n / 2 ? 5.0 : 0.0);
            u[i] = g * (0.5 * std::sin (2.0 * std::numbers::pi * 997.0 * (double) i / fs) + 0.3 * noise);
        }
        return u;
    }

    std::vector<double> runCore (const std::vector<double>& u, double clock, int delay, double adapt, bool frontEnd)
    {
        Core c;
        dsp::OpAmpFrontEnd fe;
        dsp::WhiteNoise noise;
        const auto k = dsp::delta::CodecConstants::make (adapt, 0.0);
        c.line.setClock (clock);
        std::vector<double> y (u.size());
        for (size_t n = 0; n < u.size(); ++n)
        {
            c.line.run (k, noise);
            y[n] = c.line.read (delay);
            c.line.end (frontEnd ? fe.process (u[n], dsp::DeltaMachine::frontEndLimit) : u[n]);
        }
        return y;
    }

    /** A test signal for the codec alone: a tone, a loud burst, noise, a decay into silence. */
    std::vector<double> codecInput (size_t n)
    {
        std::vector<double> x (n);
        uint32_t state = 5u;
        for (size_t i = 0; i < n; ++i)
        {
            state ^= state << 13; state ^= state >> 17; state ^= state << 5;
            const auto noise = (double) state / 4294967296.0 - 0.5;
            const auto t = (double) i / 400000.0;
            const auto env = i < n / 4 ? 0.3 : (i < n / 2 ? 1.5 : std::exp (-(double) (i - n / 2) / 20000.0));
            x[i] = env * (std::sin (2.0 * std::numbers::pi * 700.0 * t) + 0.4 * noise);
        }
        return x;
    }

    double tapCrest (float fromMs, float toMs, float paramA, bool steadyOnly, double& steadyDb)
    {
        auto s = gates::machineAt (Machine::delta, fromMs);
        s.paramA = paramA;
        s.paramB = 0.5f;
        auto moved = s;
        moved.timeMs = { toMs, toMs };
        const auto in = sine (330.0, fs, 3.0, 0.25);
        const auto change = (size_t) (1.5 * fs);
        steadyDb = -300.0;
        for (const auto* steady : { &s, &moved })
        {
            dsp::EchoChain chain;
            chain.prepare (fs, 256);
            const auto out = render (chain, *steady, in, in.size());
            REQUIRE (sounds (out.left, (size_t) (0.5 * fs)));
            steadyDb = std::max (steadyDb, clickCrestDb (out.left, (std::int64_t) (0.5 * fs)));
        }
        if (steadyOnly)
            return steadyDb;
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        const auto out = render (chain, [&] (size_t pos) { return pos >= change ? moved : s; }, in, in.size());
        return clickCrestDb (out.left, (std::int64_t) (0.5 * fs));
    }
}

MULBERRY_MACHINE_GATES (Machine::delta, "Delta", "[delta]", deltaGates())

TEST_CASE ("Delta: the machine core matches the Python reference sample for sample", "[delta]")
{
    // tests/machines/delta/validation/delta_reference.py recomputes this case independently (the
    // hardware order: a bit memory read by a second codec) and compares against the dump
    // (MULBERRY_DUMP_DIR; gate -100 dB). Here: the 997 Hz tone of the first third against the
    // front end's output through the linear chain's response (filters, the decoder's hold).
    constexpr double clock = 250000.0;
    const auto u = testInput (7200);
    const auto y = runCore (u, clock, 2000, 0.3, true);
    REQUIRE (std::isfinite (y.back()));

    if (const auto* dir = std::getenv ("MULBERRY_DUMP_DIR"))
    {
        std::ofstream in (std::string (dir) + "/delta_input.f64", std::ios::binary), out (std::string (dir) + "/delta_output.f64", std::ios::binary);
        in.write (reinterpret_cast<const char*> (u.data()), (std::streamsize) (u.size() * sizeof (double)));
        out.write (reinterpret_cast<const char*> (y.data()), (std::streamsize) (y.size() * sizeof (double)));
    }

    // The echo is 8 ms (384 samples) and the filters' delay late.
    dsp::OpAmpFrontEnd fe;
    std::vector<float> driven (u.size());
    for (size_t n = 0; n < u.size(); ++n)
        driven[n] = (float) fe.process (u[n], dsp::DeltaMachine::frontEndLimit);
    const auto& f = dsp::delta::Line::filter();
    const auto x = std::numbers::pi * 997.0 / clock;
    const auto expected = toneAmplitude (driven, 800 - 386, 1600, 997.0, fs) * std::abs (f.response (997.0) * f.response (997.0)) * std::sin (x) / x;
    std::vector<float> yf (y.begin(), y.end());
    const auto measured = toneAmplitude (yf, 800, 1600, 997.0, fs);
    INFO ("997 Hz: measured " << measured << ", expected " << expected);
    CHECK (std::abs (toDb (measured / expected)) < 0.1);
    // Past the input's end the codec and the filters come to rest: exact silence.
    CHECK (peak (yf, 7000, 7200) == 0.0);
}

TEST_CASE ("Delta: aliases and images match a brute-force simulation at 64x, as a device", "[delta]")
{
    // The same chain run directly on a grid at 64x the host rate: the pre-filter's modes stepped
    // on the grid with the host impulses, each clock tick on a grid instant (clocks that divide
    // the grid, so the instants are exact), an encoder writing bits into a bit memory and a
    // second codec decoding them D ticks later, the staircase through the output filter's modes,
    // the host reading every 64th grid sample. Tone, images and aliases within 1 dB where the
    // reference is above -80 dB.
    constexpr int over = 64, delay = 600;
    constexpr size_t length = 24000;
    const auto& f = dsp::delta::Line::filter();
    const auto k = dsp::delta::CodecConstants::make (0.5, 0.0);
    std::vector<double> u (length);
    for (size_t i = 0; i < length; ++i)
        u[i] = 0.25 * std::sin (2.0 * std::numbers::pi * 3000.0 * (double) i / fs);

    for (const auto divider : { 96, 12, 4 })
    {
        const auto clock = fs * over / divider;     // 32, 256 and 768 kHz
        const auto fast = runCore (u, clock, delay, 0.5, false);

        const auto dt = 1.0 / (fs * over);
        std::array<std::complex<double>, 2> xin {}, yout {}, step {}, target {};
        for (size_t i = 0; i < 2; ++i)
            step[i] = std::exp (f.poles[i] * dt);
        dsp::delta::Codec encoder, decoder;
        std::vector<double> bits;
        std::vector<double> slow (length);
        double held = 0.0;
        long long grid = 0;
        for (size_t n = 0; n < length; ++n)
            for (int j = 1; j <= over; ++j)
            {
                for (size_t i = 0; i < 2; ++i)
                {
                    xin[i] *= step[i];
                    // The output mode across the grid step at the value held over it.
                    target[i] = -f.residues[i] / f.poles[i] * held;
                    yout[i] = target[i] + (yout[i] - target[i]) * step[i];
                }
                if (++grid % divider == 0)
                {
                    double x = 0.0;
                    for (size_t i = 0; i < 2; ++i)
                        x += 2.0 * (f.residues[i] * xin[i]).real();
                    const auto b = encoder.compare (x, k);
                    encoder.apply (b, k);
                    bits.push_back (b);
                    if (bits.size() > (size_t) delay)
                        held = decoder.apply (bits[bits.size() - 1 - (size_t) delay], k);
                }
                if (j == over)
                {
                    slow[n] = 2.0 * (yout[0].real() + yout[1].real());
                    for (size_t i = 0; i < 2; ++i)
                        xin[i] += u[n] / fs;
                }
            }

        std::vector<float> a (fast.begin(), fast.end()), b (slow.begin(), slow.end());
        double error = 0.0, energy = 0.0;
        for (size_t i = 4800; i < length; ++i)
        {
            error += (a[i] - b[i]) * (a[i] - b[i]);
            energy += b[i] * b[i];
        }
        INFO (clock / 1000.0 << " kHz clock: error energy " << 10.0 * std::log10 (error / energy + 1.0e-300) << " dB");
        for (const auto hz : { 3000.0, 6000.0, 9000.0, 13000.0, 19000.0 })
        {
            const auto la = toDb (toneAmplitude (a, 4800, 16384, hz, fs));
            const auto lb = toDb (toneAmplitude (b, 4800, 16384, hz, fs));
            INFO (hz << " Hz: machine core " << la << " dB, 64x reference " << lb << " dB");
            if (lb > -80.0)
                CHECK (std::abs (la - lb) < 1.0);
        }
    }
}

TEST_CASE ("Delta: a decoder fed the bits rebuilds the encoder's integrator exactly", "[delta]")
{
    // Decoding at write time is decoding at read time (PLAN.md, Delta): apply() reads only the bit
    // and its own state. With comparator noise and the idle step too (Noise above 0), at every ADAPT.
    const auto x = codecInput (400000);
    for (const auto adapt : { 0.0, 0.3, 0.5, 1.0 })
        for (const auto noise : { 0.0, 1.0 })
        {
            const auto k = dsp::delta::CodecConstants::make (adapt, noise);
            dsp::delta::Codec encoder, decoder;
            dsp::WhiteNoise rng;
            rng.setSeed (9u);
            size_t differ = 0, ties = 0;
            for (const auto v : x)
            {
                const auto in = v + k.sigma * (double) rng.next();
                if (std::abs (in - encoder.y) <= k.resolution)
                    ++ties;
                const auto b = encoder.compare (in, k);
                const auto y = encoder.apply (b, k);
                differ += decoder.apply (b, k) != y ? 1u : 0u;
            }
            INFO ("ADAPT " << adapt << ", noise gain " << noise << ": " << ties << " ties");
            CHECK (differ == 0);
        }
}

TEST_CASE ("Delta: ADAPT's ends are a textbook CVSD and Jayant's ADM", "[delta]")
{
    // Each written out on its own, against the codec at ADAPT 0 and 1, on the same comparator input.
    const auto x = codecInput (200000);
    const auto k0 = dsp::delta::CodecConstants::make (0.0, 0.0);
    const auto k1 = dsp::delta::CodecConstants::make (1.0, 0.0);
    const auto theta = k0.resolution;
    {
        dsp::delta::Codec c;
        double y = 0.0, v = 0.0, b1 = 1.0, b2 = -1.0;
        size_t differ = 0;
        for (const auto in : x)
        {
            const auto e = in - y;
            const auto b = e > theta ? 1.0 : (e < -theta ? -1.0 : -b1);
            // CVSD: a run of three equal bits charges the syllabic filter.
            v = k0.betaS * v + (b == b1 && b1 == b2 ? k0.charge : 0.0);
            if (v < theta)
                v = 0.0;
            y = std::clamp (v == 0.0 && std::abs (k0.betaI * y + b * v) < dsp::delta::restClear ? 0.0 : k0.betaI * y + b * v,
                            -dsp::delta::rail, dsp::delta::rail);
            b2 = b1;
            b1 = b;
            differ += c.apply (c.compare (in, k0), k0) != y ? 1u : 0u;
        }
        CHECK (differ == 0);
    }
    {
        dsp::delta::Codec c;
        double y = 0.0, v = 0.0, b1 = 1.0;
        size_t differ = 0;
        for (const auto in : x)
        {
            const auto e = in - y;
            const auto b = e > theta ? 1.0 : (e < -theta ? -1.0 : -b1);
            // Jayant: the step times P on a coincidence, times Q otherwise.
            v = b == b1 ? std::clamp (dsp::delta::jayantP * v, theta, dsp::delta::stepMax) : dsp::delta::jayantQ * v;
            if (v < theta)
                v = 0.0;
            y = std::clamp (v == 0.0 && std::abs (k1.betaI * y + b * v) < dsp::delta::restClear ? 0.0 : k1.betaI * y + b * v,
                            -dsp::delta::rail, dsp::delta::rail);
            b1 = b;
            differ += c.apply (c.compare (in, k1), k1) != y ? 1u : 0u;
        }
        CHECK (differ == 0);
    }

    // The knob's ends are exactly the two codecs, as the read-out says.
    CHECK (character::adapt (0.004f) == 0.0f);
    CHECK (character::adapt (0.996f) == 1.0f);
    CHECK (character::adapt (0.5f) == 0.5f);
}

TEST_CASE ("Delta: Memory steps, the clock and its cap", "[delta]")
{
    CHECK (character::memoryBits (0.0f) == 65536);
    CHECK (character::memoryBits (0.3f) == 131072);
    CHECK (character::memoryBits (info (Machine::delta).defaultA) == 262144);
    CHECK (character::memoryBits (1.0f) == 524288);

    // Clock = (bits + the hold's half tick) / (Time - filters): 256k at 375 ms about 699 kHz.
    const auto tau = dsp::DeltaMachine::filterDelay();
    INFO ("filters' delay " << tau * 1.0e6 << " us");
    CHECK (std::abs (tau - 46.21e-6) < 0.05e-6);
    CHECK (std::abs (dsp::DeltaMachine::clockFor (0.375, 262144) - 262144.5 / (0.375 - tau)) < 1.0e-6);
    CHECK (dsp::DeltaMachine::clockFor (4.0, 65536) > 16000.0);
    CHECK (dsp::DeltaMachine::clockFor (4.0, 65536) < 16500.0);

    // Capped at 2 MHz: the shortest full-memory times 32.8 / 65.5 / 131 / 262 ms.
    for (const auto& [bits, shortestMs] : { std::pair { 65536, 32.8 }, std::pair { 131072, 65.6 },
                                            std::pair { 262144, 131.1 }, std::pair { 524288, 262.2 } })
    {
        const auto t = (bits + 0.5) / dsp::DeltaMachine::maxClock + tau;
        INFO (bits << " bits: shortest full time " << t * 1000.0 << " ms");
        CHECK (std::abs (t * 1000.0 - shortestMs) < 0.1);
        CHECK (dsp::DeltaMachine::clockFor (0.9 * t, bits) == dsp::DeltaMachine::maxClock);
        CHECK (dsp::DeltaMachine::clockFor (1.1 * t, bits) < dsp::DeltaMachine::maxClock);
    }

    // The loop's normalisation: images at low clocks, the codec trim everywhere.
    CHECK (std::abs (analysis::toDb (dsp::DeltaMachine::loopExcess (16000.0)) - (3.91 + dsp::delta::codecTrimDb (16000.0))) < 0.1);
    CHECK (std::abs (analysis::toDb (dsp::DeltaMachine::loopExcess (700000.0)) - dsp::delta::codecTrimDb (700000.0)) < 0.001);

    // Long times on a short memory are darker (the hold at a low clock and the images' share).
    dsp::DeltaMachine m;
    dsp::MachineSettings s;
    const auto at = [&] (float a, float ms, double hz)
    {
        s.paramA = a;
        s.timeMs = { ms, ms };
        return toDb (m.predictedPassGain (hz, s));
    };
    CHECK (at (0.0f, 4000.0f, 8000.0) < at (1.0f, 300.0f, 8000.0) - 3.0);
    CHECK (std::abs (at (1.0f, 300.0f, 1000.0)) < 0.2);

    // The read-outs.
    dsp::SlotMemory memory;
    memory.allocate (fs);
    CHECK (memory.audio[0].size() >= (size_t) dsp::SlotMemory::bitCapacity);
    CHECK (memory.positionOffset[1].size() >= (size_t) dsp::SlotMemory::bitCapacity);
}

TEST_CASE ("Delta: a moving clock's series match the exact tick factors", "[delta]")
{
    // Wobble and glides turn the tick factors by small-argument series, exact once a block; here
    // the same core with every factor exact, under a fast wobble and a glide, on the default memory.
    const auto u = testInput (24000);
    const auto k = dsp::delta::CodecConstants::make (0.5, 0.0);
    std::array<std::vector<double>, 2> y;
    for (const auto exact : { false, true })
    {
        Core c (fs, 1 << 19);
        dsp::WhiteNoise noise;
        auto& out = y[exact ? 1 : 0];
        out.resize (u.size());
        for (size_t n = 0; n < u.size(); ++n)
        {
            const auto t = (double) n / fs;
            const auto glide = 700000.0 * std::exp (std::log (0.6) * std::clamp ((t - 0.1) / 0.15, 0.0, 1.0));
            c.line.setClock (glide * (1.0 + 0.006 * std::sin (2.0 * std::numbers::pi * 4.8 * t)), exact || n % 512 == 0);
            c.line.run (k, noise);
            out[n] = c.line.read (4000);
            c.line.end (u[n]);
        }
    }
    double error = 0.0, energy = 0.0;
    for (size_t n = 0; n < u.size(); ++n)
    {
        error += (y[0][n] - y[1][n]) * (y[0][n] - y[1][n]);
        energy += y[1][n] * y[1][n];
    }
    INFO ("series against exact: error energy " << 10.0 * std::log10 (error / energy + 1.0e-300) << " dB");
    CHECK (energy > 0.0);
    CHECK (error <= energy * 1.0e-12);
}

TEST_CASE ("Delta: the tabulated loop normalisation matches the computed one", "[delta]")
{
    double worst = 0.0;
    for (int i = 0; i <= 400; ++i)
    {
        const auto clock = 16000.0 * std::pow (dsp::DeltaMachine::maxClock / 16000.0, i / 400.0) * (1.0 + 0.0013 * (i % 7));
        worst = std::max (worst, std::abs (toDb (dsp::DeltaMachine::loopExcess (clock) / dsp::DeltaMachine::computeLoopExcess (clock))));
    }
    INFO ("worst " << worst << " dB");
    CHECK (worst < 0.002);
}

TEST_CASE ("Delta: silence in gives exact silence out at Noise 0, at every ADAPT", "[delta]")
{
    // The codec idles by its smallest step only with Noise up; at 0 its guards bring it to rest.
    for (const auto& [a, b] : { std::pair { 0.625f, 0.0f }, std::pair { 0.625f, 0.25f }, std::pair { 0.625f, 0.75f },
                                std::pair { 0.625f, 1.0f }, std::pair { 0.0f, 0.0f }, std::pair { 1.0f, 0.5f } })
    {
        INFO ("A " << a << ", B " << b);
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        auto s = gates::machineAt (Machine::delta, 150.0f, 0.8f);
        s.paramA = a;
        s.paramB = b;
        s.wobble = 0.5f;
        const auto n = (size_t) (fs * 20);
        const auto out = render (chain, s, impulse (n, fs, 0.5f), n);
        size_t lastNonZero = 0;
        for (size_t i = 0; i < n; ++i)
            if (out.left[i] != 0.0f || out.right[i] != 0.0f)
                lastNonZero = i;
        INFO ("exact zeros from " << (double) lastNonZero / fs << " s");
        CHECK (peak (out.left, n - (size_t) fs) == 0.0);
        CHECK (peak (out.right, n - (size_t) fs) == 0.0);
    }
}

TEST_CASE ("Delta: at Wobble 0 the flutter meter reads only the codec's grain", "[delta]")
{
    // The flutter gate's 3150 Hz tone through the core alone at the machine's steady clock: the
    // machine's reading at Wobble 0 is that grain, not a moving clock.
    const auto bits = character::memoryBits (info (Machine::delta).defaultA);
    Core c (fs, bits + 4096);
    dsp::OpAmpFrontEnd fe;
    dsp::WhiteNoise noise;
    const auto k = dsp::delta::CodecConstants::make (0.5, 0.0);
    c.line.setClock (dsp::DeltaMachine::clockFor (0.3, bits));
    const auto in = sine (3150.0, fs, 8.0, 0.05);
    std::vector<float> out (in.size());
    for (size_t n = 0; n < in.size(); ++n)
    {
        c.line.run (k, noise);
        out[n] = (float) c.line.read (bits);
        c.line.end (fe.process ((double) in.left[n], dsp::DeltaMachine::frontEndLimit));
    }
    const auto grain = FlutterMeter::weightedPercent (out, (size_t) (1.3 * fs), out.size(), fs);
    const auto machine = gates::flutterPercent (Machine::delta, fs, 0.0f, info (Machine::delta).defaultA, 0.5f, 8.0);
    INFO ("flutter at Wobble 0: machine " << machine << " %, the core at a fixed clock " << grain << " %");
    CHECK (machine < 1.5 * grain);
}

TEST_CASE ("Delta: Noise is the idle step and the comparator's noise, at its nominal level", "[delta]")
{
    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    auto s = gates::machineAt (Machine::delta, 375.0f);
    s.paramA = info (Machine::delta).defaultA;
    s.paramB = 0.5f;
    s.noise = 0.5f;
    const auto n = (size_t) (fs * 3);
    const auto out = render (chain, s, Stereo::silence (n, fs), n);
    const auto level = toDb (rms (out.left, (size_t) fs, n));
    INFO ("floor at Noise 50 %: " << level << " dBFS RMS");
    CHECK (level > -88.0);
    CHECK (level < -80.0);
}

TEST_CASE ("Delta: Clear restarts the codec without touching the memory", "[delta]")
{
    // After a runaway, reset() (Clear's restart) leaves the old bits in the slot's memory; what
    // follows is bit-identical to a fresh machine's.
    auto s = gates::machineAt (Machine::delta, 250.0f, 1.2f);
    s.paramA = info (Machine::delta).defaultA;
    s.paramB = 0.5f;
    const auto n = (size_t) (2.0 * fs);
    const auto in = sine (440.0, fs, 2.0, 0.3);

    dsp::EchoChain fresh;
    fresh.prepare (fs, 256);
    const auto a = render (fresh, s, in, n);

    dsp::EchoChain used;
    used.prepare (fs, 256);
    render (used, s, impulse (n, fs, 0.5f, 10), n);
    used.reset();
    const auto b = render (used, s, in, n);
    CHECK (a.left == b.left);
    CHECK (a.right == b.right);
}

TEST_CASE ("Delta: taps that move do not click (below a memory's shortest time, a Memory change)", "[delta]")
{
    // At the clock cap a Time change moves the taps (512k: 50 -> 80 ms): they crossfade over 10 ms.
    // A Memory change steps the clock and refills the taps at Time, so the echo neither glides
    // nor jumps. The glide gate: -60 dB or the machine's own steady crest + 3 dB.
    double steady = 0.0;
    const auto capped = tapCrest (50.0f, 80.0f, 1.0f, false, steady);
    INFO ("512k, 50 -> 80 ms: " << capped << " dB through the jump, " << steady << " dB steady");
    CHECK (capped <= std::max (-60.0, steady + 3.0));

    for (const auto ms : { 300.0f, 1000.0f })
        for (const auto& [from, to] : { std::pair { 0.625f, 1.0f }, std::pair { 1.0f, 0.625f }, std::pair { 0.0f, 1.0f }, std::pair { 1.0f, 0.0f } })
        {
            auto s = gates::machineAt (Machine::delta, ms);
            s.paramA = from;
            s.paramB = 0.5f;
            auto changed = s;
            changed.paramA = to;
            const auto in = sine (330.0, fs, 4.0, 0.25);
            dsp::EchoChain chain;
            chain.prepare (fs, 256);
            const auto out = render (chain, [&] (size_t pos) { return pos >= (size_t) (1.5 * fs) ? changed : s; }, in, in.size());
            const auto crest = clickCrestDb (out.left, (std::int64_t) (0.5 * fs));
            double steadyMemory = -300.0;
            for (const auto* settings : { &s, &changed })
            {
                dsp::EchoChain c;
                c.prepare (fs, 256);
                const auto still = render (c, *settings, in, in.size());
                REQUIRE (sounds (still.left, (size_t) (0.5 * fs)));
                steadyMemory = std::max (steadyMemory, clickCrestDb (still.left, (std::int64_t) (0.5 * fs)));
            }
            INFO (character::memoryBits (from) / 1024 << "k -> " << character::memoryBits (to) / 1024 << "k at " << ms << " ms: "
                                                << crest << " dB, " << steadyMemory << " dB steady");
            CHECK (crest <= std::max (-60.0, steadyMemory + 3.0));
        }
}

TEST_CASE ("Delta: a Time glide with the loop running does not click", "[delta]")
{
    // The glide gate at Feedback 50 %: the feedback taps' share of the loop's other delays (the
    // Drive stage's lead, the diffuser) follows the gliding clock, so they do not jump with Time.
    const auto r = gates::glide (Machine::delta, fs, info (Machine::delta).defaultA, info (Machine::delta).defaultB, 0.5f);
    INFO ("3rd-difference crest " << r.jumpDb << " dB through the jump, " << r.steadyDb << " dB steady");
    CHECK (r.excessDb() <= 0.0);
}

TEST_CASE ("Delta: at 100 % a trail decays at the lowest clocks too (64k, long Times)", "[delta][stability]")
{
    // The prototype's worst case for the codec trim: 64k at 1 and 4 s (66 and 16 kHz), where
    // re-encoding adds the most grain per pass; the stability gate's criterion, loud and quiet.
    for (const auto ms : { 1000.0f, 4000.0f })
        for (const auto b : { 0.0f, 0.5f })
            for (const auto level : { 0.5f, 0.02f })
            {
                auto s = gates::machineAt (Machine::delta, ms, 1.0f);
                s.paramA = 0.0f;
                s.paramB = b;
                dsp::EchoChain chain;
                chain.prepare (fs, 256);
                const auto e = gates::trailEnergies (chain, s, fs, 8, level);
                double highest = -300.0;
                for (size_t i = 1; i < e.size(); ++i)
                    highest = std::max (highest, toDb (e[i] / e[0]));
                INFO ("64k, " << ms << " ms, ADAPT " << character::adapt (b) << ", burst " << level << ": highest window "
                              << highest << " dB over the first, last " << toDb (e.back() / e[0]) << " dB");
                CHECK (highest <= gates::GateOptions {}.trailRiseDb);
                CHECK ((e.back() < e[0] || e.back() <= 0.0));
            }
}

TEST_CASE ("Delta: CPU at the clock cap", "[delta][.perf]")
{
    // Time short enough that 256k and 512k run at 2 MHz (every bit at the cap's rate).
    for (const auto a : { 0.625f, 1.0f })
    {
        const auto at = [a] (Mode mode)
        {
            const auto fsPerf = 48000.0;
            dsp::EchoChain chain;
            chain.prepare (fsPerf, 512);
            auto s = gates::machineAt (Machine::delta, 100.0f, 0.5f);
            s.wobble = 0.5f;
            s.wetOnly = false;
            s.paramA = a;
            s.paramB = 0.5f;
            s.plan.mode = mode;
            s.plan.steps = 16;
            s.plan.stepLevels.fill (1.0f);
            const auto noise = pinkNoise ((size_t) fsPerf, 7);
            std::vector<float> l (512), r (512);
            const auto blocks = (size_t) (10.0 * fsPerf / 512.0);
            dsp::ChainMeters meters;
            const auto start = std::chrono::steady_clock::now();
            for (size_t b = 0; b < blocks; ++b)
            {
                for (size_t i = 0; i < 512; ++i)
                    l[i] = r[i] = 0.25f * noise[(b * 512 + i) % noise.size()];
                chain.process (l.data(), r.data(), 512, s, meters);
            }
            const auto elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
            return 100.0 * elapsed / ((double) blocks * 512.0 / fsPerf);
        };
        const auto single = at (Mode::single);
        const auto pattern = at (Mode::pattern);
        WARN ("Delta at 2 MHz, " << character::memoryBits (a) / 1024 << "k, 100 ms: " << single << " % (Single), +"
                                 << pattern - single << " % (Pattern, 16 steps)");
        // Delta's upper bound (PLAN.md, Performance budget).
        CHECK (single <= 4.0);
    }
}
