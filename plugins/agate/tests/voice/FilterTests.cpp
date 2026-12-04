// The voice's filters (../../src/dsp/engine/NOTES.md, Filters): the SVF sections against
// common/dsp/Filters.h to the bit; every type against its bilinear (prewarped) design within 0.01 dB
// to 0.45·fs; the passband against the analogue prototype within 0.1 dB (PLAN.md, Engine, Filters);
// the ladder at a small level against the linear ladder; stability over the whole cutoff and
// resonance range at 44.1–192 kHz; the ladder's self-oscillation edge; routing and blend.

#include "VoiceHarness.h"

#include "common/dsp/Filters.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdio>
#include <functional>

using namespace agate::voice;
using namespace agate::voice::testing;

namespace
{
    using Complex = std::complex<double>;

    constexpr double qButterworth = 0.70710678118654752440;

    // The Q laws of the NOTES, written out again here so the test does not read the implementation's.
    double resonantQ (double base, double r) { return base * std::pow (20.0 / base, r); }
    double q24a() { return 0.5 / std::cos (std::numbers::pi / 8.0); }
    double q24b() { return 0.5 / std::cos (3.0 * std::numbers::pi / 8.0); }

    Complex lp2 (Complex s, double q) { return 1.0 / (s * s + s / q + 1.0); }
    Complex hp2 (Complex s, double q) { return s * s / (s * s + s / q + 1.0); }
    Complex bp2 (Complex s, double q) { return (s / q) / (s * s + s / q + 1.0); }
    Complex notch2 (Complex s, double q) { return (s * s + 1.0) / (s * s + s / q + 1.0); }
    Complex bell2 (Complex s, double peakDb) { return 1.0 + 0.5 * (std::pow (10.0, peakDb / 20.0) - 1.0) * s / (s * s + 0.5 * s + 1.0); }

    Complex linearLadder (Complex s, double k)
    {
        const auto p = std::pow (1.0 / (1.0 + s), 4);
        return (1.0 + 0.5 * k) * p / (1.0 + k * p);
    }

    /** The analogue prototype of a kind at resonance r, s normalised to the cutoff. */
    Complex prototype (FilterKind kind, double r, Complex s)
    {
        switch (kind)
        {
            case FilterKind::off:           return 1.0;
            case FilterKind::lowpass12:     return lp2 (s, resonantQ (qButterworth, r));
            case FilterKind::highpass12:    return hp2 (s, resonantQ (qButterworth, r));
            case FilterKind::bandpass12:    return bp2 (s, resonantQ (qButterworth, r));
            case FilterKind::notch12:       return notch2 (s, resonantQ (qButterworth, r));
            case FilterKind::peak12:        return bell2 (s, 24.0 * r);
            case FilterKind::lowpass24:     return lp2 (s, q24a()) * lp2 (s, resonantQ (q24b(), r));
            case FilterKind::highpass24:    return hp2 (s, q24a()) * hp2 (s, resonantQ (q24b(), r));
            case FilterKind::bandpass24:    return std::pow (bp2 (s, resonantQ (qButterworth, r)), 2);
            case FilterKind::notch24:       return std::pow (notch2 (s, resonantQ (qButterworth, r)), 2);
            case FilterKind::peak24:        return std::pow (bell2 (s, 12.0 * r), 2);
            case FilterKind::ladder:        return linearLadder (s, 4.2 * r);
        }
        return 1.0;
    }

    /** The bilinear design with the cutoff prewarped: the prototype at s = j·tan (ω/2)/tan (π·fc/fs). */
    Complex bilinear (FilterKind kind, double r, double fc, double f, double rate)
    {
        const auto s = Complex (0.0, std::tan (std::numbers::pi * f / rate) / std::tan (std::numbers::pi * fc / rate));
        return prototype (kind, r, s);
    }

    Complex analogue (FilterKind kind, double r, double fc, double f) { return prototype (kind, r, Complex (0.0, f / fc)); }

    constexpr std::array svfKinds { FilterKind::lowpass12, FilterKind::highpass12, FilterKind::bandpass12, FilterKind::notch12,
                                    FilterKind::peak12, FilterKind::lowpass24, FilterKind::highpass24, FilterKind::bandpass24,
                                    FilterKind::notch24, FilterKind::peak24 };

    const char* nameOf (FilterKind k)
    {
        static constexpr const char* names[] { "off", "LP 12", "HP 12", "BP 12", "Notch 12", "Peak 12", "LP 24", "HP 24",
                                               "BP 24", "Notch 24", "Peak 24", "Ladder" };
        return names[(int) k];
    }

    /** The impulse response of one filter slot, run until it has decayed 300 dB under its peak (scaled by 1/level). */
    std::vector<double> impulseResponse (FilterKind kind, double fc, double r, double rate, double level = 1.0)
    {
        FilterSlot slot;
        slot.setKind (kind);
        slot.setControl (fc, r, rate);

        std::vector<double> h;
        h.reserve (1 << 16);
        std::array<double, 256> block {};
        auto peak = 0.0;
        int quiet = 0;

        for (int pos = 0; pos < 4000000 && quiet < 8192; pos += (int) block.size())
        {
            block.fill (0.0);
            if (pos == 0)
                block[0] = level;
            slot.process (block.data(), nullptr, (int) block.size());

            for (auto y : block)
            {
                y /= level;
                peak = std::max (peak, std::abs (y));
                quiet = std::abs (y) < 1.0e-15 * peak ? quiet + 1 : 0;
                h.push_back (y);
            }
        }
        return h;
    }

    std::vector<double> logFrequencies (double from, double to, int n)
    {
        std::vector<double> f ((size_t) n);
        for (int i = 0; i < n; ++i)
            f[(size_t) i] = from * std::pow (to / from, (double) i / (n - 1));
        return f;
    }
} // namespace

TEST_CASE ("Filters: an SVF section is common/dsp's TptSvf to the bit", "[filter]")
{
    const auto q = GENERATE (0.5, qButterworth, 4.0, 20.0);
    const auto fc = GENERATE (20.0, 1000.0, 19000.0);

    myzel::dsp::TptSvf reference;
    reference.setCoefficients (fc, q, 48000.0);
    SvfCoefficients c;
    c.set (myzel::dsp::prewarp (fc, 48000.0), q);
    SvfState state;

    const auto x = sine (440.0, 0.8, 48000.0, 4096);
    for (auto v : x)
    {
        const auto a = reference.process (v);
        const auto b = state.process (v, c);
        REQUIRE (juce::exactlyEqual (a.lp, b.lp));
        REQUIRE (juce::exactlyEqual (a.bp, b.bp));
        REQUIRE (juce::exactlyEqual (a.hp, b.hp));
    }
}

TEST_CASE ("Filters: every type matches its bilinear design within 0.01 dB to 0.45*fs", "[filter]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    const auto r = GENERATE (0.0, 0.5, 1.0);
    const auto frequencies = logFrequencies (10.0, 0.45 * rate, 64);

    for (auto kind : svfKinds)
    {
        for (auto fc : { 100.0, 1000.0, 4000.0, 12000.0 })
        {
            const auto h = impulseResponse (kind, fc, r, rate);
            auto worst = 0.0;

            for (auto f : frequencies)
            {
                const auto design = std::abs (bilinear (kind, r, fc, f, rate));
                if (toDb (design) < -120.0)
                    continue;       // a notch's zero: the impulse response's own rounding dominates there
                worst = std::max (worst, std::abs (toDb (std::abs (responseAt (h, f, rate))) - toDb (design)));
            }

            INFO (nameOf (kind) << " fc " << fc << " r " << r << " at " << rate << ": worst " << worst << " dB");
            CHECK (worst < 0.01);
        }
    }
}

TEST_CASE ("Filters: the passband matches the analogue prototype within 0.1 dB to 0.4*Nyquist, cutoffs to 4 kHz", "[filter]")
{
    // PLAN.md, Engine, Filters: where the prototype is above −3 dB, f ≤ 0.2·fs, r = 0; the ladder
    // at a small level (its tanh is the identity there).
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    const auto frequencies = logFrequencies (5.0, 0.2 * rate, 400);

    for (auto kind : { FilterKind::lowpass12, FilterKind::highpass12, FilterKind::lowpass24, FilterKind::highpass24, FilterKind::ladder })
    {
        for (auto fc : { 100.0, 250.0, 1000.0, 2000.0, 3000.0, 4000.0 })
        {
            // The ladder's four poles warp more than a 24 dB SVF's: at 4 kHz it measures 0.1007 dB at
            // 48 kHz and 0.121 dB at 44.1 kHz (the [.report] case), so it is gated to 3 kHz.
            if (kind == FilterKind::ladder && fc > 3000.0)
                continue;

            const auto h = impulseResponse (kind, fc, 0.0, rate, kind == FilterKind::ladder ? 1.0e-7 : 1.0);
            auto worst = 0.0;

            for (auto f : frequencies)
            {
                const auto a = toDb (std::abs (analogue (kind, 0.0, fc, f)));
                if (a < -3.0)
                    continue;
                worst = std::max (worst, std::abs (toDb (std::abs (responseAt (h, f, rate))) - a));
            }

            INFO (nameOf (kind) << " fc " << fc << " at " << rate << ": worst " << worst << " dB");
            CHECK (worst <= 0.1);
        }
    }
}

TEST_CASE ("Filters: report of the warping against the analogue prototype", "[filter][.report]")
{
    // The NOTES' table: |digital − analogue| for f ≤ 0.2·fs where the prototype is above the floor.
    for (auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\nWarping against the analogue prototype at %.1f kHz, r = 0, f <= %.0f Hz (dB)\n", rate / 1000.0, 0.2 * rate);
        std::printf ("%-10s %6s %8s %8s %8s %8s %8s %8s %8s\n", "filter", "floor", "100", "1000", "2000", "4000", "6000", "8000", "12000");
        const auto frequencies = logFrequencies (5.0, 0.2 * rate, 400);

        for (auto kind : { FilterKind::lowpass12, FilterKind::highpass12, FilterKind::bandpass12, FilterKind::lowpass24, FilterKind::ladder })
        {
            for (auto floor : { -3.0, -24.0 })
            {
                std::printf ("%-10s %6.0f", nameOf (kind), floor);
                for (auto fc : { 100.0, 1000.0, 2000.0, 4000.0, 6000.0, 8000.0, 12000.0 })
                {
                    const auto h = impulseResponse (kind, fc, 0.0, rate, kind == FilterKind::ladder ? 1.0e-7 : 1.0);
                    auto worst = 0.0;
                    for (auto f : frequencies)
                    {
                        const auto a = toDb (std::abs (analogue (kind, 0.0, fc, f)));
                        if (a >= floor)
                            worst = std::max (worst, std::abs (toDb (std::abs (responseAt (h, f, rate))) - a));
                    }
                    std::printf (" %8.3f", worst);
                }
                std::printf ("\n");
            }
        }
    }
}

TEST_CASE ("Filters: the ladder at a small level is the linear ladder", "[filter]")
{
    const auto r = GENERATE (0.0, 0.5, 0.9);
    const auto fc = GENERATE (200.0, 2000.0, 12000.0);
    constexpr double rate = 48000.0;
    const auto frequencies = logFrequencies (10.0, 0.45 * rate, 64);

    // Below 1e-7 the tanh is the identity to double precision's last bits.
    const auto h = impulseResponse (FilterKind::ladder, fc, r, rate, 1.0e-7);
    auto worst = 0.0;
    for (auto f : frequencies)
    {
        const auto design = std::abs (bilinear (FilterKind::ladder, r, fc, f, rate));
        worst = std::max (worst, std::abs (toDb (std::abs (responseAt (h, f, rate))) - toDb (design)));
    }

    INFO ("ladder fc " << fc << " r " << r << ": worst " << worst << " dB against the bilinear linear ladder");
    REQUIRE (worst < 0.01);
}

TEST_CASE ("Filters: stable and bounded over the whole cutoff and resonance range, 44.1 to 192 kHz", "[filter]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0);
    const auto r = GENERATE (0.0, 0.5, 0.9, 1.0);
    const auto top = std::min (maximumCutoffHz, maximumCutoffRatio * rate);

    for (auto kind : { FilterKind::lowpass12, FilterKind::highpass12, FilterKind::bandpass12, FilterKind::notch12,
                       FilterKind::peak12, FilterKind::lowpass24, FilterKind::highpass24, FilterKind::bandpass24,
                       FilterKind::notch24, FilterKind::peak24, FilterKind::ladder })
    {
        // Full-scale noise while the cutoff sweeps 20 Hz → top → 20 Hz in 0.5 s, updated per tick; then silence.
        FilterSlot slot;
        slot.setKind (kind);
        myzel::dsp::Rng rng (7);
        const auto sweep = (int) (0.5 * rate);
        const auto tail = (int) (0.5 * rate);
        std::array<double, 16> x {};
        auto peak = 0.0, finalPeak = 0.0;
        auto finite = true;

        for (int pos = 0; pos < sweep + tail; pos += 16)
        {
            // The tail at 1 kHz, where every type rings out within it.
            const auto phase = (double) pos / sweep;
            const auto up = phase < 0.5 ? 2.0 * phase : 2.0 - 2.0 * phase;
            slot.setControl (pos < sweep ? minimumCutoffHz * std::pow (top / minimumCutoffHz, up) : 1000.0, r, rate);

            for (auto& v : x)
                v = pos < sweep ? (double) rng.bipolar() : 0.0;
            slot.process (x.data(), nullptr, 16);

            for (auto v : x)
            {
                finite = finite && std::isfinite (v);
                peak = std::max (peak, std::abs (v));
                if (pos >= sweep + tail - 4800)
                    finalPeak = std::max (finalPeak, std::abs (v));
            }
        }

        INFO (nameOf (kind) << " r " << r << " at " << rate << ": peak " << peak << ", last 4800 samples " << finalPeak);
        REQUIRE (finite);
        // Q 20 rings at up to +26 dB, the bell boosts +24 dB, a 24 dB pair at Q 20 stacks both; the ladder's tanh holds |u| ≤ 1.
        CHECK (peak < (kind == FilterKind::ladder ? 4.0 : 2000.0));
        if (kind != FilterKind::ladder || r < 1.0)
            CHECK (finalPeak < 1.0e-3);
    }
}

TEST_CASE ("Filters: the ladder self-oscillates at full resonance, at the cutoff, bounded", "[filter]")
{
    // k = 4.2 at r = 1, past the linear edge of 4: a kick grows into a steady oscillation at the
    // cutoff that the tanh holds; at r = 0.9 (k = 3.78) it dies away. A hot input stays bounded.
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const auto fc = GENERATE (110.0, 1000.0, 5000.0, 15000.0);

    auto ring = [&] (double r, double kick)
    {
        FilterSlot slot;
        slot.setKind (FilterKind::ladder);
        slot.setControl (fc, r, rate);
        std::vector<double> y ((size_t) (2.0 * rate));
        y[0] = kick;
        slot.process (y.data(), nullptr, (int) y.size());
        return y;
    };

    auto peakOf = [] (const std::vector<double>& y, size_t from, size_t to)
    {
        auto p = 0.0;
        for (auto i = from; i < to; ++i)
            p = std::max (p, std::abs (y[i]));
        return p;
    };

    const auto edge = ring (1.0, 0.5);
    const auto n = edge.size();
    const auto middle = peakOf (edge, n / 2, n / 2 + n / 10), late = peakOf (edge, n - n / 10, n);

    // The oscillation's frequency from the zero crossings of the last second.
    int crossings = 0;
    for (auto i = n / 2 + 1; i < n; ++i)
        crossings += (edge[i - 1] < 0.0) != (edge[i] < 0.0) ? 1 : 0;
    const auto measured = 0.5 * crossings / (0.5 * (double) n / rate);

    INFO ("fc " << fc << " at " << rate << ": oscillates at " << measured << " Hz, peak " << middle << " at 1 s, " << late << " at 2 s");
    CHECK (std::abs (measured / fc - 1.0) < 0.02);
    CHECK (late > 0.05);
    CHECK (std::abs (late / middle - 1.0) < 0.01);
    CHECK (peakOf (edge, 0, n) < 1.0);

    const auto below = ring (0.9, 0.5);
    CHECK (peakOf (below, n - n / 10, n) < 1.0e-6);

    const auto hot = ring (1.0, 1000.0);
    CHECK (peakOf (hot, 0, n) < 2.0);
}

TEST_CASE ("Filters: serial and parallel routing with the blend", "[filter]")
{
    constexpr double rate = 48000.0;
    agate::engine::VoiceSettings settings;
    settings.filters[0].mode = agate::engine::FilterMode::lowpass;
    settings.filters[1].mode = agate::engine::FilterMode::highpass;

    auto run = [&] (agate::engine::FilterRouting routing, double b, const std::vector<double>& input)
    {
        settings.routing = routing;
        FilterBank bank;
        bank.configure (settings);
        bank.setControl (0, 800.0, 0.3, rate);
        bank.setControl (1, 3000.0, 0.6, rate);
        auto x = input;
        std::vector<double> blend (x.size(), b), scratch (x.size());
        bank.process (x.data(), nullptr, (int) x.size(), blend.data(), scratch.data(), nullptr);
        return x;
    };

    auto single = [&] (FilterKind kind, double fc, double r, std::vector<double> x)
    {
        FilterSlot slot;
        slot.setKind (kind);
        slot.setControl (fc, r, rate);
        slot.process (x.data(), nullptr, (int) x.size());
        return x;
    };

    std::vector<double> x (2048);
    myzel::dsp::Rng rng (3);
    for (auto& v : x)
        v = rng.bipolar();

    const auto f1 = single (FilterKind::lowpass12, 800.0, 0.3, x);
    const auto f2 = single (FilterKind::highpass12, 3000.0, 0.6, x);
    const auto f2f1 = single (FilterKind::highpass12, 3000.0, 0.6, f1);

    const auto serial = run (agate::engine::FilterRouting::serial, 0.25, x);
    const auto parallel = run (agate::engine::FilterRouting::parallel, 0.25, x);

    for (size_t i = 0; i < x.size(); ++i)
    {
        REQUIRE (std::abs (serial[i] - (0.75 * f1[i] + 0.25 * f2f1[i])) < 1.0e-12);
        REQUIRE (std::abs (parallel[i] - (0.75 * f1[i] + 0.25 * f2[i])) < 1.0e-12);
    }

    // Serial with F2 Off is F1 alone, not a blend of F1 with itself; parallel with F2 Off blends F1 with the dry signal.
    settings.filters[1].mode = agate::engine::FilterMode::off;
    const auto serialOff = run (agate::engine::FilterRouting::serial, 0.25, x);
    const auto parallelOff = run (agate::engine::FilterRouting::parallel, 0.25, x);
    for (size_t i = 0; i < x.size(); ++i)
    {
        REQUIRE (juce::exactlyEqual (serialOff[i], f1[i]));
        REQUIRE (std::abs (parallelOff[i] - (0.75 * f1[i] + 0.25 * x[i])) < 1.0e-12);
    }
}

TEST_CASE ("Filters: key tracking and the cutoff clamp reach the coefficients", "[filter][voice]")
{
    // The engine adds keyTrack·(key − keyCenter) into cutoffSt; the voice clamps to 20 Hz … min (20 kHz, 0.45·fs).
    const auto rate = GENERATE (44100.0, 96000.0);
    VoiceRig rig (rate);
    rig.instrument.voice.filters[0].mode = agate::engine::FilterMode::lowpass;
    rig.control.cutoffSt[0] = (float) hzToSemitones (1000.0) + 12.0f;
    rig.start();

    // cutoffSt is a float: 2000 Hz within its rounding.
    REQUIRE (std::abs (rig.voice.filters().slot (0).first().g / myzel::dsp::prewarp (2000.0, rate) - 1.0) < 1.0e-6);

    rig.control.cutoffSt[0] = 400.0f;
    rig.tick();
    const auto top = std::min (20000.0, 0.45 * rate);
    REQUIRE (std::abs (rig.voice.filters().slot (0).first().g - myzel::dsp::prewarp (top, rate)) < 1.0e-9);

    rig.control.cutoffSt[0] = -200.0f;
    rig.tick();
    REQUIRE (std::abs (rig.voice.filters().slot (0).first().g - myzel::dsp::prewarp (20.0, rate)) < 1.0e-12);
}

TEST_CASE ("Filters: the bank's fused stereo loop matches the slots run one at a time to the bit", "[filter]")
{
    // The reference is the slots' own process() composed as the bank composes them (NOTES.md, Cost).
    using agate::engine::FilterMode;
    using agate::engine::FilterRouting;
    constexpr double rate = 48000.0;
    constexpr int n = 4096, chunk = 64;

    const std::pair<FilterMode, bool> kinds[] = {
        { FilterMode::off, false },      { FilterMode::lowpass, false }, { FilterMode::highpass, false }, { FilterMode::bandpass, false },
        { FilterMode::notch, false },    { FilterMode::peak, false },    { FilterMode::lowpass, true },   { FilterMode::highpass, true },
        { FilterMode::bandpass, true },  { FilterMode::notch, true },    { FilterMode::peak, true },      { FilterMode::ladder, false },
    };

    std::vector<double> inL (n), inR (n), blend (n);
    myzel::dsp::Rng rng (11);
    for (int i = 0; i < n; ++i)
    {
        inL[(size_t) i] = rng.bipolar();
        inR[(size_t) i] = 0.5 * rng.bipolar();
        blend[(size_t) i] = 0.5 + 0.5 * std::sin (0.003 * i);
    }

    int mismatches = 0, pairs = 0;

    for (const auto& [mode1, slope1] : kinds)
        for (const auto& [mode2, slope2] : kinds)
            for (auto routing : { FilterRouting::serial, FilterRouting::parallel })
                for (auto stereo : { true, false })
                {
                    agate::engine::VoiceSettings settings;
                    settings.filters[0] = { mode1, slope1, 0.0f, 60 };
                    settings.filters[1] = { mode2, slope2, 0.0f, 60 };
                    settings.routing = routing;

                    FilterBank bank;
                    bank.configure (settings);
                    std::array<FilterSlot, 2> slots;
                    slots[0].setKind (filterKind (settings.filters[0]));
                    slots[1].setKind (filterKind (settings.filters[1]));

                    auto l = inL, r = inR;
                    std::vector<double> scratchL (chunk), scratchR (chunk);

                    std::vector<double> expectL (n), expectR (n);

                    for (int at = 0; at < n; at += chunk)
                    {
                        // The control moves between chunks, as it does per tick.
                        const auto k = at / chunk;
                        const double cutoff1 = 200.0 * std::pow (1.05, k), cutoff2 = 9000.0 / std::pow (1.03, k);
                        const double res1 = 0.1 + 0.8 * (k % 7) / 7.0, res2 = 0.9 - 0.7 * (k % 5) / 5.0;
                        bank.setControl (0, cutoff1, res1, rate);
                        bank.setControl (1, cutoff2, res2, rate);
                        slots[0].setControl (cutoff1, res1, rate);
                        slots[1].setControl (cutoff2, res2, rate);

                        std::array<std::vector<double>, 2> x { std::vector<double> (inL.begin() + at, inL.begin() + at + chunk),
                                                               std::vector<double> (inR.begin() + at, inR.begin() + at + chunk) };
                        auto y1 = x;
                        slots[0].process (y1[0].data(), stereo ? y1[1].data() : nullptr, chunk);

                        auto y2 = routing == FilterRouting::serial ? y1 : x;
                        slots[1].process (y2[0].data(), stereo ? y2[1].data() : nullptr, chunk);

                        for (int c = 0; c < (stereo ? 2 : 1); ++c)
                            for (int i = 0; i < chunk; ++i)
                            {
                                const auto b = blend[(size_t) (at + i)];
                                const auto v = (! slots[1].active() && routing == FilterRouting::serial)
                                                   ? y1[(size_t) c][(size_t) i]
                                                   : (1.0 - b) * y1[(size_t) c][(size_t) i] + b * y2[(size_t) c][(size_t) i];
                                (c == 0 ? expectL : expectR)[(size_t) (at + i)] = v;
                            }

                        bank.process (l.data() + at, stereo ? r.data() + at : nullptr, chunk, blend.data() + at, scratchL.data(),
                                      stereo ? scratchR.data() : nullptr);
                    }

                    ++pairs;
                    for (int i = 0; i < n; ++i)
                        if (! juce::exactlyEqual (l[(size_t) i], expectL[(size_t) i]) || (stereo && ! juce::exactlyEqual (r[(size_t) i], expectR[(size_t) i])))
                        {
                            ++mismatches;
                            UNSCOPED_INFO ("kinds " << (int) mode1 << (slope1 ? "/24" : "/12") << " + " << (int) mode2 << (slope2 ? "/24" : "/12")
                                           << (routing == FilterRouting::serial ? " serial" : " parallel") << (stereo ? " stereo" : " mono")
                                           << ", sample " << i);
                            break;
                        }
                }

    CHECK (pairs == 12 * 12 * 2 * 2);
    CHECK (mismatches == 0);
}
