#pragma once

#include "dsp/MachineInfo.h"
#include "support/MachineGates.h"

#include "common/dsp/FloatCompare.h"
#include "common/testing/Gates.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/**
    The quality gates every machine passes (PLAN.md, Measurement and quality gates) as gate rows,
    each limit stated once: MulberryMeasure prints them (runMeasureTool, one table per machine), the
    machines' tests check them (GateCases.h, checkRows). Each machine's gate settings are in
    gateOptions(), with the reasons in its NOTES.md. JUCE-free.
*/
namespace mulberry::gates
{

namespace kit = myzel::testing::gates;
using kit::Row;

struct GateOptions
{
    double timeToleranceSamples = -1.0;     // >= 0: first echo within this many samples (Clean)
    double timeTolerancePercent = 0.1;      // otherwise the mean echo time within this
    bool burstEchoTime = false;             // the echo time from a noise burst, not a click (Delta: a codec from rest loses a click)
    double repeatLossToleranceDb = 0.2;
    double rateSpreadDb = 0.3;              // per-repeat loss at 44.1 ... 192 kHz against 48 kHz
    double flutterTarget = -1.0;            // < 0: no target (reported)
    double flutterTolerance = 0.2;          // relative
    double stillFlutterPercent = 1.0e-4;    // at Wobble 0 (Delta: the codec's grain reads as flutter)
    double trailRiseDb = 0.5;               // a window may rise this much over the first while the trail smears
    double maxPeak = 10.0;                  // +20 dBFS: the record stages at their nominal level (Deviations 30)
    double runawayMinDb = -40.0;
    double runawaySteadyDb = 1.5;
    double pullBackDb = -30.0;
    double holdDriftDb = 0.5;
    double loopDriveDb = 0.05;              // the per-repeat step at Drive 10 against 0
    double aliasDbc = -80.0;                // Drive 0; Drive 5 per circuit: aliasLimitDbc()
    bool aliasesAsDevice = false;           // Bucket, Rack, Delta: matched against their 64x reference in their suites instead
    float paramA = 0.5f, paramB = 0.5f;
    float holdParamA = 0.5f, holdParamB = 0.5f;     // the Hold gate's (the machines' own defaults unless a machine needs otherwise)
    std::optional<float> flutterParamA, flutterParamB;  // the flutter gate's, where they differ from paramA and paramB
    double cpuPatternAddedPercent = 1.5;    // Pattern with 16 steps over Single (PLAN.md, Performance budget)
};

/** Each machine's gate settings; why a machine differs is in its NOTES.md (Measured) and DECISIONS.md. */
inline GateOptions gateOptions (Machine m)
{
    GateOptions o;
    switch (m)
    {
        case Machine::clean:
            // The forward echo: Reverse off (B 0; the shared default 0.5 is half reversed).
            o.timeToleranceSamples = 0.1;
            o.paramB = 0.0f;
            o.holdParamB = 0.0f;
            o.cpuPatternAddedPercent = 2.0;     // every output read both ways part way through Reverse
            break;
        case Machine::rack:
            o.paramA = 1.0f;                    // 16 bits: the click and silence gates see no converter grain
            o.aliasesAsDevice = true;
            break;
        case Machine::bucket:
            // The longest chip without the compander: its broadband detectors make a tone's level
            // depend on the burst, and short chips at 300 ms alias by design.
            o.paramA = 1.0f;
            o.paramB = 0.0f;
            o.aliasesAsDevice = true;
            break;
        case Machine::oilCan:
            o.paramA = 0.0f;                    // one pickup: a brush cluster is a comb by design
            o.paramB = 0.5f;
            o.flutterTarget = 1.0;
            break;
        case Machine::loop:
            // One head and new tape: wear's dropouts and the erase ghost are not predictable per
            // repeat. The flutter target holds at the default Wear (Deviations 50).
            o.paramA = 0.0f;
            o.paramB = 0.0f;
            o.flutterTarget = 0.25;
            o.flutterParamB = 0.5f;
            break;
        case Machine::reel:
            o.flutterTarget = 0.05;
            o.trailRiseDb = 1.0;                // a Pattern trail rises 0.75 dB at the nominal record level (Deviations 37)
            break;
        case Machine::drum:
            o.paramA = character::stepCentre (3, 15);   // head 4 alone, no swell
            o.paramB = 0.0f;
            o.flutterTarget = 0.15;
            break;
        case Machine::delta:
            // From a noise burst: a syllabic codec starting from rest loses a lone click. At
            // Wobble 0 the flutter meter reads the codec's grain (Deviations 44, 45).
            o.paramA = info (m).defaultA;
            o.paramB = info (m).defaultB;
            o.holdParamA = o.paramA;
            o.holdParamB = o.paramB;
            o.burstEchoTime = true;
            o.stillFlutterPercent = 5.0e-4;
            o.aliasesAsDevice = true;
            break;
    }
    return o;
}

inline constexpr double gateRate = 48000.0;
inline constexpr double gateRates[] { 44100.0, 48000.0, 96000.0, 192000.0 };

inline std::string rateName (double rate) { return kit::format ("%g kHz", rate / 1000.0); }

/** A Time jump, Drive jump, Circuit change or Hold seam: its crest against -60 dB or the machine's steady floor + 3 dB, whichever is higher. */
inline Row crestRow (Machine m, const std::string& group, const std::string& item, double jumpDb, double steadyDb, bool steadySounds)
{
    const auto limit = steadySounds ? std::max (-60.0, steadyDb + 3.0) : -std::numeric_limits<double>::infinity();
    return kit::atMost (info (m).key, group, item, jumpDb, limit, "dB",
                        steadySounds ? kit::format ("-60 dB or the steady %.1f dB + 3", steadyDb) : "the steady render is silent");
}

inline Row crestRow (Machine m, const std::string& group, const std::string& item, const GlideResult& r)
{
    return crestRow (m, group, item, r.jumpDb, r.steadyDb, r.steadySounds);
}

/** Clean's first echo within 0.1 sample of Time; the others' mean echo time within 0.1 %; 80, 375 and 1000 ms at every rate. */
inline std::vector<Row> timeRows (Machine m, const GateOptions& o)
{
    std::vector<Row> rows;
    for (const auto fs : gateRates)
        for (const auto ms : { 80.0f, 375.0f, 1000.0f })
        {
            const auto measured = o.burstEchoTime ? echoTimeBurstMs (m, fs, ms, o.paramA, o.paramB) : echoTimeMs (m, fs, ms, o.paramA, o.paramB);
            const auto item = kit::format ("%s, %g ms", rateName (fs).c_str(), ms);
            if (o.timeToleranceSamples >= 0.0)
                rows.push_back (kit::atMost (info (m).key, "Time: first echo", item, std::abs (measured - ms) * fs * 0.001, o.timeToleranceSamples, "smp"));
            else
                rows.push_back (kit::atMost (info (m).key, "Time: mean echo time", item, 100.0 * std::abs (measured - ms) / ms, o.timeTolerancePercent, "%",
                                             o.burstEchoTime ? "from a noise burst" : ""));
        }
    return rows;
}

/** Per-repeat loss per octave band over the first 8 repeats (300 ms, Feedback 70 %, 48 kHz) against the machine's predicted loop loss. */
inline std::vector<Row> lossRows (Machine m, const GateOptions& o)
{
    std::vector<Row> rows;
    for (const auto& r : repeatLosses (m, gateRate, 300.0f, 0.7f, 8, o.paramA, o.paramB))
        rows.push_back (kit::gated (info (m).key, "Per-repeat loss: measured - predicted", kit::format ("%g Hz", r.frequency), r.measuredDb - r.predictedDb,
                                    0.0, -o.repeatLossToleranceDb, o.repeatLossToleranceDb, "dB",
                                    kit::format ("measured %.3f dB per repeat, predicted %.3f", r.measuredDb, r.predictedDb)));
    return rows;
}

/** Per-repeat loss per band at 44.1, 96 and 192 kHz against 48 kHz, over the first 6 repeats. */
inline std::vector<Row> rateRows (Machine m, const GateOptions& o)
{
    std::vector<Row> rows;
    const auto reference = repeatLosses (m, gateRate, 300.0f, 0.7f, 6, o.paramA, o.paramB);
    for (const auto fs : gateRates)
    {
        if (myzel::dsp::isExactly (fs, gateRate))
            continue;
        const auto losses = repeatLosses (m, fs, 300.0f, 0.7f, 6, o.paramA, o.paramB);
        for (size_t i = 0; i < losses.size(); ++i)
            rows.push_back (kit::gated (info (m).key, "Per-repeat loss across rates", kit::format ("%s, %g Hz", rateName (fs).c_str(), losses[i].frequency),
                                        losses[i].measuredDb - reference[i].measuredDb, 0.0, -o.rateSpreadDb, o.rateSpreadDb, "dB", "against 48 kHz"));
    }
    return rows;
}

/**
    Drive loudness: the first echo against Drive 0 for pink noise and the snare-like hit, within
    +-1 dB to Drive 5, widening to driveLoudnessAtTenDb() at 10: on the machine's own circuit, and
    the other two unless `ownCircuitOnly`.
*/
inline std::vector<Row> driveLoudnessRows (Machine m, const GateOptions& o, bool ownCircuitOnly)
{
    std::vector<Row> rows;
    const auto circuits = circuitsFrom (m);
    for (size_t ci = 0; ci < (ownCircuitOnly ? (size_t) 1 : circuits.size()); ++ci)
    {
        const auto c = circuits[ci];
        const auto r = driveLoudness (m, o.paramA, o.paramB, (int) c);
        const auto group = kit::format ("Drive loudness, %s%s", dsp::drive::circuitLabel (c), ci == 0 ? " (own)" : "");
        for (size_t i = 0; i < r.knobs.size(); ++i)
        {
            const auto tolerance = driveLoudnessTolerance (r.knobs[i], driveLoudnessAtTenDb (m, c));
            rows.push_back (kit::gated (info (m).key, group, kit::format ("Drive %g, pink noise", r.knobs[i]), r.pinkDb[i], 0.0, -tolerance, tolerance, "dB",
                                        "against Drive 0, K-weighted"));
            rows.push_back (kit::gated (info (m).key, group, kit::format ("Drive %g, hit", r.knobs[i]), r.hitDb[i], 0.0, -tolerance, tolerance, "dB",
                                        "against Drive 0, RMS"));
        }
    }
    return rows;
}

/** Drive 0 -> 10 in a jump, and Circuit changed mid-echo at Drive 5 and 10, add no click of their own; `report`: the changes at -18 dBFS too. */
inline std::vector<Row> driveClickRows (Machine m, const GateOptions& o, bool report = false)
{
    std::vector<Row> rows;
    rows.push_back (crestRow (m, "Drive clicks", "Drive 0 -> 10 in a jump", driveJump (m, gateRate, o.paramA, o.paramB)));
    for (const auto knob : { 5.0f, 10.0f })
        rows.push_back (crestRow (m, "Drive clicks", kit::format ("Circuit changes at Drive %g", knob), circuitSwitch (m, gateRate, knob, o.paramA, o.paramB)));
    if (report)
    {
        const auto loud = circuitSwitch (m, gateRate, 10.0f, o.paramA, o.paramB, -18.0);
        rows.push_back (kit::reported (info (m).key, "Drive clicks, -18 dBFS", "Circuit changes at Drive 10", loud.jumpDb, "dB",
                                       kit::format ("steady %.1f dB", loud.steadyDb)));
    }
    return rows;
}

/** The loop does not depend on Drive: the per-repeat step at Drive 10 against Drive 0. */
inline std::vector<Row> loopDriveRows (Machine m, const GateOptions& o)
{
    return { kit::gated (info (m).key, "Drive and the loop", "per-repeat step, Drive 10 - Drive 0", loopDriveDependenceDb (m, o.paramA, o.paramB), 0.0,
                         -o.loopDriveDb, o.loopDriveDb, "dB") };
}

/** AES6 weighted peak flutter on 3150 Hz: below the still limit at Wobble 0, within +-20 % of the target at nominal Wobble. */
inline std::vector<Row> flutterRows (Machine m, const GateOptions& o)
{
    const auto a = o.flutterParamA.value_or (o.paramA), b = o.flutterParamB.value_or (o.paramB);
    const auto settings = kit::format ("Param A %.2f, B %.2f", a, b);
    std::vector<Row> rows;
    rows.push_back (kit::atMost (info (m).key, "Flutter", "Wobble 0", flutterPercent (m, gateRate, 0.0f, a, b, 8.0), o.stillFlutterPercent, "%", settings));
    const auto nominal = flutterPercent (m, gateRate, 0.5f, a, b, 24.0);
    if (o.flutterTarget > 0.0)
        rows.push_back (kit::gated (info (m).key, "Flutter", "nominal Wobble", nominal, o.flutterTarget, o.flutterTarget * (1.0 - o.flutterTolerance),
                                    o.flutterTarget * (1.0 + o.flutterTolerance), "%", settings));
    else
        rows.push_back (kit::reported (info (m).key, "Flutter", "nominal Wobble", nominal, "%", settings + ", no target"));
    return rows;
}

/** A 300 -> 450 ms Time jump changes time the machine's way, without a click. */
inline std::vector<Row> glideRows (Machine m, const GateOptions& o)
{
    return { crestRow (m, "Time jump", "300 -> 450 ms", glide (m, gateRate, o.paramA, o.paramB)) };
}

/**
    7 kHz at -1 dBFS, 44.1 kHz, the worst alias: Drive 0, and Drive 5 on the machine's own circuit
    (every circuit unless `ownCircuitOnly`, Drive 10 reported then). Bucket, Rack and Delta alias as
    devices: reported here, matched against their 64x reference in their suites.
*/
inline std::vector<Row> aliasRows (Machine m, const GateOptions& o, bool ownCircuitOnly)
{
    const auto row = [&] (const std::string& group, const std::string& item, double dbc, double limit)
    {
        return o.aliasesAsDevice ? kit::reported (info (m).key, group, item, dbc, "dBc", "aliases as a device: its suite's 64x reference")
                                 : kit::atMost (info (m).key, group, item, dbc, limit, "dBc");
    };
    std::vector<Row> rows { row ("Aliasing, 7 kHz -1 dBFS, 44.1 kHz", "Drive 0", worstAliasDbc (m, o.paramA, o.paramB, 44100.0, 0.0f), o.aliasDbc) };
    const auto circuits = circuitsFrom (m);
    for (size_t ci = 0; ci < (ownCircuitOnly ? (size_t) 1 : circuits.size()); ++ci)
    {
        const auto c = circuits[ci];
        const auto item = kit::format ("%s%s", dsp::drive::circuitLabel (c), ci == 0 ? " (own)" : "");
        auto r = row ("Aliasing at Drive 5", item, worstAliasDbc (m, o.paramA, o.paramB, 44100.0, 5.0f, (int) c), aliasLimitDbc (m, c));
        if (m == Machine::reel && c == dsp::drive::Circuit::desk)
            r.note = "a known miss, open: Deviations 31";
        rows.push_back (std::move (r));
        if (! ownCircuitOnly)
            rows.push_back (kit::reported (info (m).key, "Aliasing at Drive 10", item, worstAliasDbc (m, o.paramA, o.paramB, 44100.0, 10.0f, (int) c), "dBc"));
    }
    return rows;
}

/** THD of the first echo of 1 kHz at Drive 0, reported. */
inline std::vector<Row> thdRows (Machine m, const GateOptions& o)
{
    std::vector<Row> rows;
    for (const auto level : { -24.0, -12.0, -6.0, 0.0 })
        rows.push_back (kit::reported (info (m).key, "THD at 1 kHz, Drive 0", kit::format ("%g dBFS", level), thdPercent (m, level, 0.0f, o.paramA, o.paramB), "%"));
    return rows;
}

/** Feedback 120 %, Drive 10, a 0 dBFS square for `seconds` in every mode: bounded and finite. */
inline std::vector<Row> stressRows (Machine m, const GateOptions& o, double seconds)
{
    std::vector<Row> rows;
    for (int mode = 0; mode < numModes; ++mode)
    {
        const auto r = squareStress (m, gateRate, seconds, o.paramA, o.paramB, static_cast<Mode> (mode));
        rows.push_back (kit::atMost (info (m).key, "120 %, Drive 10, 0 dBFS square", kit::format ("mode %d, %g s: peak", mode, seconds),
                                     r.finite ? toDb (r.peak) : std::numeric_limits<double>::infinity(), toDb (o.maxPeak), "dBFS",
                                     "inf: a NaN or Inf in the output"));
    }
    return rows;
}

/** Above 100 % from a click: a steady self-oscillation within 10 s, and pulling back to 90 % lets it decay. */
inline std::vector<Row> runawayRows (Machine m, const GateOptions& o)
{
    const auto r = runaway (m, gateRate, o.paramA, o.paramB);
    const auto key = info (m).key;
    const auto inf = std::numeric_limits<double>::infinity();
    return { kit::gated (key, "Runaway at 120 %", "level at 8-10 s", r.finite ? r.levelDb : -inf, o.runawayMinDb, o.runawayMinDb, inf, "dBFS",
                         "-inf: a NaN or Inf in the output"),
             kit::gated (key, "Runaway at 120 %", "peak 8-10 s against 6-8 s", r.steadinessDb, 0.0, -o.runawaySteadyDb, o.runawaySteadyDb, "dB"),
             kit::reported (key, "Runaway at 120 %", "RMS 8-10 s against 6-8 s", r.rmsChangeDb, "dB"),
             kit::atMost (key, "Runaway at 120 %", "10 s after pulling back to 90 %", r.afterPullBackDb, o.pullBackDb, "dB", "against the oscillation") };
}

/** Up to 100 % every trail decays, in every mode: twelve seeded corners of the parameters, the trail energy per window after a burst. */
inline std::vector<Row> trailRows (Machine m, const GateOptions& o)
{
    std::vector<Row> rows;
    uint32_t seed = 12345u;
    auto pick = [&seed] (float lo, float hi)
    {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return lo + (hi - lo) * (float) (seed % 1000u) / 999.0f;
    };
    for (int corner = 0; corner < 12; ++corner)
    {
        auto s = machineAt (m, pick (20.0f, 400.0f), 1.0f);
        s.plan.mode = static_cast<Mode> (corner % numModes);
        s.paramA = corner % 3 == 0 ? o.paramA : pick (0.0f, 1.0f);
        s.paramB = corner % 3 == 0 ? o.paramB : pick (0.0f, 1.0f);
        s.drive = pick (0.0f, 10.0f);
        s.diffuse = pick (0.0f, 1.0f);
        s.wobble = pick (0.0f, 1.0f);
        s.plan.crossFeed = pick (0.0f, 1.0f);
        s.plan.groove = pick (0.0f, 0.5f);
        s.plan.steps = 1 + (int) pick (0.0f, 15.0f);
        s.plan.stepLevels.fill (1.0f);
        s.timeMs[1] = pick (20.0f, 400.0f);
        dsp::EchoChain chain;
        chain.prepare (gateRate, 256);
        const auto e = trailEnergies (chain, s, gateRate, 8);

        // The loop is contractive; the diffuser (an allpass) may move energy later in time, so a
        // window can rise a little while the trail smears, never above the first by trailRiseDb.
        double highest = 0.0;
        for (size_t i = 1; i < e.size(); ++i)
            highest = std::max (highest, toDb (e[i] / e[0]));
        const auto setting = kit::format ("mode %d, A %.2f, B %.2f, Drive %.1f, Diffuse %.2f", (int) s.plan.mode, s.paramA, s.paramB, s.drive, s.diffuse);
        rows.push_back (kit::atMost (info (m).key, "Trails at 100 %", kit::format ("corner %d: highest window over the first", corner), highest,
                                     o.trailRiseDb, "dB", setting));
        rows.push_back (kit::atMost (info (m).key, "Trails at 100 %", kit::format ("corner %d: last window over the first", corner),
                                     e.back() <= 0.0 ? -std::numeric_limits<double>::infinity() : toDb (e.back() / e[0]), 0.0, "dB", setting));
    }
    return rows;
}

/** Hold keeps the loop for a minute: every octave band within +-0.5 dB, the seam without a click. */
inline std::vector<Row> holdRows (Machine m, const GateOptions& o)
{
    const auto r = holdDrift (m, gateRate, 60.0, o.holdParamA, o.holdParamB);
    return { kit::atMost (info (m).key, "Hold 60 s", "worst octave-band drift", r.worstBandDriftDb, o.holdDriftDb, "dB"),
             crestRow (m, "Hold 60 s", "seam", r.seamCrestDb, r.steadyCrestDb, r.steadySounds) };
}

/** Noise 0: silence after a click gives exact silence once the trail ends (40 s, 80 % Feedback). */
inline std::vector<Row> silenceRows (Machine m, const GateOptions& o)
{
    dsp::EchoChain chain;
    chain.prepare (gateRate, 256);
    auto s = machineAt (m, 150.0f, 0.8f);
    s.paramA = o.paramA;
    s.paramB = o.paramB;
    s.wobble = 0.5f;
    s.diffuse = 0.4f;
    const auto n = (size_t) (gateRate * 40);
    const auto out = render (chain, s, impulse (n, gateRate, 0.5f), n);
    const auto from = n - (size_t) gateRate;
    return { kit::atMost (info (m).key, "Silence at Noise 0", "the last second's peak", std::max (peak (out.left, from), peak (out.right, from)), 0.0, "",
                          "a click, 80 % Feedback, 40 s") };
}

/** CPU at 48 kHz stereo, A and B 0.5 (Clean: Reverse part way, its dearest): Single against the budget, Pattern with 16 steps added. */
inline std::vector<Row> cpuRows (Machine m, const GateOptions& o)
{
    const auto single = cpuPercent (m);
    return { kit::atMost (info (m).key, "CPU, 48 kHz stereo", "Single", single, info (m).cpuBudgetPercent, "%"),
             kit::reported (info (m).key, "CPU, 48 kHz stereo", "Drive 5 added", cpuPercent (m, Mode::single, 10.0, 0.5f, 0.5f, 5.0f) - single, "%"),
             kit::atMost (info (m).key, "CPU, 48 kHz stereo", "Pattern with 16 steps added", cpuPercent (m, Mode::pattern) - single,
                          o.cpuPatternAddedPercent, "%") };
}

/**
    Every gate of one machine, as MulberryMeasure runs it: `quick` checks Drive's loudness and
    aliasing on the machine's own circuit and leaves out the long gates (stress, runaway, trails,
    Hold, silence, rates). `only`: these groups of gates alone (time, loss, drive, flutter, glide,
    aliasing, thd, stability, hold, rates, cpu).
*/
inline std::vector<Row> machineRows (Machine m, bool quick, int jobs, const std::vector<std::string>& only = {})
{
    const auto o = gateOptions (m);
    const auto wanted = [&] (const char* name) { return only.empty() || std::find (only.begin(), only.end(), name) != only.end(); };
    std::vector<kit::Job> work;
    const auto add = [&] (const char* name, kit::Job job)
    {
        if (wanted (name))
            work.push_back (std::move (job));
    };
    add ("time", [=] { return timeRows (m, o); });
    add ("loss", [=] { return lossRows (m, o); });
    add ("drive", [=] { return driveLoudnessRows (m, o, quick); });
    add ("drive", [=]
    {
        auto rows = driveClickRows (m, o, ! quick);
        for (auto& r : loopDriveRows (m, o))
            rows.push_back (std::move (r));
        return rows;
    });
    add ("flutter", [=] { return flutterRows (m, o); });
    add ("glide", [=] { return glideRows (m, o); });
    add ("aliasing", [=] { return aliasRows (m, o, quick); });
    if (! quick)
    {
        add ("thd", [=] { return thdRows (m, o); });
        add ("stability", [=] { return stressRows (m, o, 60.0); });
        add ("stability", [=] { return runawayRows (m, o); });
        add ("stability", [=] { return trailRows (m, o); });
        add ("stability", [=] { return silenceRows (m, o); });
        add ("hold", [=] { return holdRows (m, o); });
        add ("rates", [=] { return rateRows (m, o); });
    }
    // Last and alone: other jobs would load the core it measures.
    auto rows = kit::runJobs (work, jobs);
    if (wanted ("cpu"))
        for (auto& r : cpuRows (m, o))
            rows.push_back (std::move (r));
    return rows;
}

} // namespace mulberry::gates
