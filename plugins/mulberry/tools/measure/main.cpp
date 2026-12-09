// MulberryMeasure: renders every machine through the real chain and prints the quality gates of
// PLAN.md ("Measurement and quality gates"). Pure DSP, no JUCE.
//
//     MulberryMeasure                 every machine, every gate
//     MulberryMeasure reel loop       only these machines
//     MulberryMeasure --quick         skip the long gates (stress, hold, rates) and the circuits
//                                     other than the machine's own (Drive loudness, aliasing)

#include "dsp/MachineInfo.h"
#include "support/MachineGates.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace mulberry;
using namespace mulberry::gates;

namespace
{
    void line (const char* label, double value, const char* unit, bool pass)
    {
        std::printf ("  %-44s %10.3f %-6s %s\n", label, value, unit, pass ? "ok" : "FAIL");
    }

    float flutterTarget (Machine m)
    {
        switch (m)
        {
            case Machine::reel:   return 0.05f;
            case Machine::loop:   return 0.25f;
            case Machine::oilCan: return 1.0f;
            case Machine::drum:   return 0.15f;
            case Machine::clean:
            case Machine::rack:
            case Machine::bucket:
            case Machine::delta:  break;
        }
        return -1.0f;
    }

    /** Param A / B for the gates (as the machine's tests): Loop and Drum on one head. */
    std::pair<float, float> gateParams (Machine m)
    {
        switch (m)
        {
            case Machine::loop:   return { 0.0f, 0.0f };     // one head, new tape
            case Machine::bucket: return { 1.0f, 0.0f };     // 8192 stages, no compander
            case Machine::oilCan: return { 0.0f, 0.5f };     // one pickup
            case Machine::rack:   return { 1.0f, 0.5f };     // 16 bits: the click gate sees no grain
            case Machine::drum:   return { character::stepCentre (3, 15), 0.0f };   // head 4 alone, no swell
            case Machine::clean:  return { 0.5f, 0.0f };     // Reverse off: the forward echo (its gates: MulberryTests_clean)
            case Machine::delta:  return { info (m).defaultA, info (m).defaultB };   // 256k bits, ADAPT 0.5
            case Machine::reel:   break;
        }
        return { 0.5f, 0.5f };
    }

    void measure (Machine m, bool quick)
    {
        const auto& info = mulberry::info (m);
        const auto [a, b] = gateParams (m);
        std::printf ("\n%s (Param A %.2f, Param B %.2f)\n", info.name, a, b);

        // Time
        double worstTime = 0.0;
        for (const auto fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (const auto ms : { 80.0f, 375.0f, 1000.0f })
            {
                // Delta from a burst: a codec starting from rest loses a lone click (PLAN.md, Deviations).
                const auto measured = m == Machine::delta ? echoTimeBurstMs (m, fs, ms, a, b) : echoTimeMs (m, fs, ms, a, b);
                const auto error = m == Machine::clean ? std::abs (measured - ms) * fs * 0.001         // samples
                                                       : 100.0 * std::abs (measured - ms) / ms;         // percent
                worstTime = std::max (worstTime, error);
            }
        if (m == Machine::clean)
            line ("first echo vs Time, worst (samples)", worstTime, "smp", worstTime <= 0.1);
        else
            line ("mean echo time vs Time, worst (%)", worstTime, "%", worstTime <= 0.1);

        // Per-repeat loss
        double worstLoss = 0.0;
        for (const auto& r : repeatLosses (m, 48000.0, 300.0f, 0.7f, 8, a, b))
        {
            std::printf ("    %6.0f Hz  measured %7.3f dB/repeat, predicted %7.3f\n", r.frequency, r.measuredDb, r.predictedDb);
            worstLoss = std::max (worstLoss, std::abs (r.measuredDb - r.predictedDb));
        }
        line ("per-repeat loss vs prediction, worst", worstLoss, "dB", worstLoss <= 0.2);

        // Drive loudness (pink noise and the snare-like hit, against Drive 0), the machine's circuit first
        const auto circuits = circuitsFrom (m);
        const auto circuitCount = quick ? (size_t) 1 : circuits.size();
        for (size_t ci = 0; ci < circuitCount; ++ci)
        {
            const auto c = circuits[ci];
            const auto r = driveLoudness (m, a, b, (int) c);
            double worstPink = 0.0, worstHit = 0.0;
            bool pass = true;
            std::printf ("    Drive loudness on %s%s, pink / hit (dB):", dsp::drive::circuitLabel (c), ci == 0 ? " (own)" : "");
            for (size_t i = 0; i < r.knobs.size(); ++i)
            {
                std::printf ("  %.1f: %+.2f / %+.2f", r.knobs[i], r.pinkDb[i], r.hitDb[i]);
                worstPink = std::max (worstPink, std::abs (r.pinkDb[i]));
                worstHit = std::max (worstHit, std::abs (r.hitDb[i]));
                const auto tolerance = driveLoudnessTolerance (r.knobs[i], driveLoudnessAtTenDb (m, c));
                pass = pass && std::abs (r.pinkDb[i]) <= tolerance && std::abs (r.hitDb[i]) <= tolerance;
            }
            std::printf ("\n");
            const auto label = [c] (const char* what) { return std::string ("Drive loudness, ") + dsp::drive::circuitLabel (c) + ": " + what; };
            line (label ("pink, worst over 0..10").c_str(), worstPink, "dB", pass);
            line (label ("hit, worst over 0..10").c_str(), worstHit, "dB", pass);
        }
        {
            const auto j = driveJump (m, 48000.0, a, b);
            line ("Drive 0 -> 10 jump, 3rd-difference crest", j.jumpDb, "dB", j.excessDb() <= 0.0);
            for (const auto knob : { 5.0f, 10.0f })
            {
                const auto sw = circuitSwitch (m, 48000.0, knob, a, b);
                const auto label = std::string ("Circuit changes at Drive ") + (knob < 7.5f ? "5" : "10") + ", crest";
                line (label.c_str(), sw.jumpDb, "dB", sw.excessDb() <= 0.0);
                line ("  (steady and gain-step reference)", sw.steadyDb, "dB", true);
            }
            const auto loud = circuitSwitch (m, 48000.0, 10.0f, a, b, -18.0);
            line ("Circuit changes at Drive 10, -18 dBFS (report)", loud.jumpDb, "dB", true);
            line ("  (steady, report)", loud.steadyDb, "dB", true);
            const auto d = loopDriveDependenceDb (m, a, b);
            line ("per-repeat step, Drive 10 vs 0", d, "dB", std::abs (d) <= 0.05);
        }

        // Flutter
        // Flutter at the machine's defaults (Loop, Drum: one head; Bucket: 8192 stages).
        const auto fa = m == Machine::loop ? 0.0f : (m == Machine::bucket ? 1.0f : (m == Machine::drum || m == Machine::delta ? a : 0.5f));
        const auto fb = m == Machine::clean ? b : 0.5f;
        const auto f0 = flutterPercent (m, 48000.0, 0.0f, fa, fb, 8.0);
        const auto f1 = flutterPercent (m, 48000.0, 0.5f, fa, fb, 24.0);
        const auto target = flutterTarget (m);
        // Delta's codec grain reads as flutter on a steady clock (MulberryTests_delta, PLAN.md Deviations).
        line ("AES6 weighted flutter at Wobble 0", f0, "%", f0 < (m == Machine::delta ? 5.0e-4 : 1.0e-4));
        line ("AES6 weighted flutter at nominal Wobble", f1, "%", target < 0.0 || std::abs (f1 - target) <= 0.2 * target);

        // THD of the first echo, 1 kHz (report)
        std::printf ("    THD at 1 kHz, Drive 0:");
        for (const auto level : { -24.0, -12.0, -6.0, 0.0 })
            std::printf ("  %.0f dBFS %.3f %%", level, thdPercent (m, level, 0.0f, a, b));
        std::printf ("\n");

        // Glide
        const auto g = glide (m, 48000.0, a, b);
        line ("300 -> 450 ms jump, 3rd-difference crest", g.jumpDb, "dB", g.excessDb() <= 0.0);
        line ("  (the machine's steady crest, for reference)", g.steadyDb, "dB", true);

        // Aliasing
        const auto device = m == Machine::bucket || m == Machine::rack || m == Machine::delta;   // alias as devices (separate gate)
        const auto aliasNominal = worstAliasDbc (m, a, b, 44100.0, 0.0f);
        line ("7 kHz -1 dBFS, Drive 0, 44.1 kHz: worst alias", aliasNominal, "dBc", device || aliasNominal <= -80.0);
        for (size_t ci = 0; ci < circuitCount; ++ci)
        {
            const auto c = circuits[ci];
            const auto label = [c] (const char* what) { return std::string ("7 kHz -1 dBFS, ") + what + ", " + dsp::drive::circuitLabel (c); };
            const auto alias = worstAliasDbc (m, a, b, 44100.0, 5.0f, (int) c);
            line (label ("Drive 5: worst alias").c_str(), alias, "dBc", device || alias <= aliasLimitDbc (m, c));
            const auto aliasMax = worstAliasDbc (m, a, b, 44100.0, 10.0f, (int) c);
            line (label ("Drive 10 (report)").c_str(), aliasMax, "dBc", true);
        }

        if (! quick)
        {
            const auto stress = squareStress (m, 48000.0, 60.0, a, b);
            line ("120 %, 0 dBFS square 60 s: peak", toDb (stress.peak), "dBFS", stress.finite && stress.peak <= 10.0);

            const auto run = runaway (m, 48000.0, a, b);
            line ("runaway from a click: level after 10 s", run.levelDb, "dBFS", run.finite && run.levelDb > -40.0);
            line ("runaway: peak 8-10 s vs 6-8 s", run.steadinessDb, "dB", std::abs (run.steadinessDb) < 1.5);
            line ("runaway: RMS 8-10 s vs 6-8 s (report)", run.rmsChangeDb, "dB", true);
            line ("runaway: 10 s after pulling back to 90 %", run.afterPullBackDb, "dB", run.afterPullBackDb < -30.0);

            const auto hold = holdDrift (m, 48000.0, 60.0, m == Machine::delta ? a : 0.5f, m == Machine::clean ? b : 0.5f);
            line ("Hold 60 s: worst octave-band drift", hold.worstBandDriftDb, "dB", hold.worstBandDriftDb <= 0.5);
            line ("Hold 60 s: seam 3rd-difference crest", hold.seamCrestDb, "dB", hold.seamExcessDb() <= 0.0);

            double spread = 0.0;
            std::vector<RepeatLoss> reference;
            for (const auto fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
            {
                const auto losses = repeatLosses (m, fs, 300.0f, 0.7f, 6, a, b);
                if (reference.empty())
                    reference = losses;
                for (size_t i = 0; i < losses.size(); ++i)
                    spread = std::max (spread, std::abs (losses[i].measuredDb - reference[i].measuredDb));
            }
            line ("per-repeat loss across 44.1..192 kHz, worst", spread, "dB", spread <= 0.3);
        }

        // CPU at Param A / B 0.5: on Clean that is Reverse part way, its dearest setting (every output read both ways).
        const auto cpu = cpuPercent (m);
        line ("CPU, 48 kHz stereo, Single", cpu, "%", cpu <= info.cpuBudgetPercent);
        const auto cpuDriven = cpuPercent (m, Mode::single, 10.0, 0.5f, 0.5f, 5.0f);
        line ("CPU, Single at Drive 5 (stage added)", cpuDriven - cpu, "%", true);
        const auto cpuPattern = cpuPercent (m, Mode::pattern);
        // Clean part way through Reverse has its own Pattern allowance (PLAN.md, Performance budget).
        const auto patternAllowance = m == Machine::clean ? 2.0 : 1.5;
        line ("CPU, Pattern with 16 steps (added)", cpuPattern - cpu, "%", cpuPattern - cpu <= patternAllowance);
    }
}

int main (int argc, char** argv)
{
    bool quick = false;
    std::vector<Machine> chosen;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--quick") == 0)
        {
            quick = true;
            continue;
        }
        for (const auto& m : machineInfos)
            if (std::strcmp (argv[i], m.key) == 0)
                chosen.push_back (m.machine);
    }

    if (chosen.empty())
        for (const auto& m : machineInfos)
            chosen.push_back (m.machine);

    for (const auto m : chosen)
        measure (m, quick);

    return 0;
}
