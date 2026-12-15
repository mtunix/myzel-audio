#pragma once

#include "dsp/modules/glitch/GlitchModule.h"
#include "dsp/modules/room/RoomModule.h"
#include "dsp/modules/warble/WarbleModule.h"
#include "dsp/modules/warble/WarbleShape.h"
#include "support/MatchGates.h"

#include "common/dsp/FloatCompare.h"
#include "common/testing/Gates.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <string>
#include <vector>

/**
    The chain's quality gates (PLAN.md, Measurement and quality gates) as gate rows, each limit
    stated once: InkcapMeasure prints them (runMeasureTool), the chain suite checks them
    (checkRows). `quick` is the reduced grid the suite runs. JUCE-free.
*/
namespace inkcap::gates
{

namespace kit = myzel::testing::gates;
using kit::Row;
using myzel::dsp::isExactly;
using namespace inkcap::dsp;

struct Options
{
    bool quick = false;
    int jobs = 2;
};

inline constexpr double gateRate = 48000.0;
inline constexpr double allRates[] { 44100.0, 48000.0, 96000.0, 192000.0 };

/** Damage 0 against the aligned dry: to the bit (Settled 61). nullDb reads -300 dB for identical renders. */
inline constexpr double nullLimitDb = -300.0;
inline constexpr double barSeventeenLimitDb = -80.0;
inline constexpr double lfoResidualLimitPercent = 3.0;
inline constexpr double clickLimitDb = -60.0;
inline constexpr double matchLimitDb = 1.0;
inline constexpr double mixCombLimitDb = -1.0;

inline const char* glitchTypeName (int type)
{
    constexpr const char* names[] { "Skip", "Chew", "Stall", "Bend", "Any" };
    return names[std::clamp (type, 0, 4)];
}

inline std::string rateName (double rate) { return kit::format ("%g kHz", rate / 1000.0); }

/** One module on, the others off, at the given macros and type. */
inline dsp::ChainSettings only (Module m, float damage, float chaos, int type)
{
    auto s = everyModule (damage, chaos, 1.0f, type);
    s.glitch.on = m == Module::glitch;
    s.warble.on = m == Module::warble;
    s.crush.on = m == Module::crush;
    s.bits.on = m == Module::bits;
    s.hiss.on = m == Module::hiss;
    s.room.on = m == Module::room;
    return s;
}

inline std::vector<Row> latencyRows (const Options&)
{
    std::vector<Row> rows;
    for (const auto rate : allRates)
    {
        dsp::InkcapChain chain;
        chain.prepare (rate, 512, 2);
        rows.push_back (kit::gated ("latency", "reported latency", rateName (rate), chain.getLatencySamples(), 9.0, 9.0, 9.0, "smp",
                                    "the 2x pair's 3 and Warble's rest of 6"));
    }
    return rows;
}

/**
    Damage 0 against the aligned dry, to the bit: each module alone (every type, Chaos 0 and 1) and
    every module on (every Amount, Glitch type, Chaos, Mix 100 and 37 %), at every rate; quick: the
    second grid at 48 kHz (block size 1 for Skip) and one setting at each other rate.
*/
inline std::vector<Row> nullRows (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto rate : allRates)
    {
        const auto full = ! o.quick || isExactly (rate, gateRate);
        if (! o.quick)
            for (int m = 0; m < numModules; ++m)
                jobs.push_back ([rate, m]
                {
                    std::vector<Row> rows;
                    const auto& info = moduleInfo ((Module) m);
                    for (int type = 0; type < (int) info.types.size(); ++type)
                        for (const auto chaos : { 0.0f, 1.0f })
                            rows.push_back (kit::atMost ("null", rateName (rate) + ", each module alone",
                                                         kit::format ("%s %s, Chaos %g", info.name, info.types[(size_t) type], chaos),
                                                         damageZeroNullDb (only ((Module) m, 0.0f, chaos, type), rate), nullLimitDb, "dB",
                                                         "-300: identical to the aligned dry"));
                    return rows;
                });
        if (! full)
        {
            jobs.push_back ([rate]
            {
                return std::vector<Row> { kit::atMost ("null", rateName (rate) + ", every module on", "Amount 100 %, Any, Chaos 0.5, Mix 100 %",
                                                       damageZeroNullDb (everyModule (0.0f, 0.5f, 1.0f, 4), rate), nullLimitDb, "dB",
                                                       "-300: identical to the aligned dry") };
            });
            continue;
        }
        for (const auto amount : { 0.0f, 0.5f, 1.0f })
            jobs.push_back ([rate, amount]
            {
                std::vector<Row> rows;
                for (int type = 0; type < 5; ++type)
                    for (const auto chaos : { 0.0f, 1.0f })
                        for (const auto mix : { 1.0f, 0.37f })
                        {
                            auto s = everyModule (0.0f, chaos, amount, type);
                            s.mix = mix;
                            const auto block = type == 0 && isExactly (mix, 1.0f) ? 1 : 512;
                            rows.push_back (kit::atMost ("null", rateName (rate) + ", every module on",
                                                         kit::format ("Amount %g %%, %s, Chaos %g, Mix %g %%%s", 100.0 * amount, glitchTypeName (type),
                                                                      chaos, 100.0 * mix, block == 1 ? ", blocks of 1" : ""),
                                                         damageZeroNullDb (s, rate, block), nullLimitDb, "dB", "-300: identical to the aligned dry"));
                        }
                return rows;
            });
    }
    return kit::runJobs (jobs, o.jobs);
}

/**
    The same render for block sizes 1 ... 4096 (every Glitch type, 48 kHz; full Damage at the other
    rates), and a render from bar 17 against bar 17 of one from bar 1, after 500 ms, per Glitch type
    with Room's Closet (Settled 38; quick: Skip).
*/
inline std::vector<Row> determinismRows (const Options& o)
{
    std::vector<kit::Job> jobs;
    jobs.push_back ([]
    {
        std::vector<Row> rows;
        for (int type = 0; type < 5; ++type)
            rows.push_back (kit::atMost ("determinism", "block sizes 1 ... 4096", kit::format ("48 kHz, Glitch %s", glitchTypeName (type)),
                                         sameForEveryBlockSize (everyModule (0.85f, 0.6f, 1.0f, type), gateRate) ? 0.0 : 1.0, 0.0, "differ",
                                         "1: a block size renders otherwise than 4096"));
        for (const auto rate : allRates)
            if (! isExactly (rate, gateRate))
                rows.push_back (kit::atMost ("determinism", "block sizes 1 ... 4096", rateName (rate) + ", full Damage, Glitch Any",
                                             sameForEveryBlockSize (everyModule (1.0f, 0.8f, 1.0f, 4), rate, 1.0) ? 0.0 : 1.0, 0.0, "differ",
                                             "1: a block size renders otherwise than 4096"));
        return rows;
    });
    for (int type = 0; type < (o.quick ? 1 : 5); ++type)
        jobs.push_back ([type]
        {
            auto s = everyModule (0.5f, 0.25f, 0.5f, type);
            s.room.type = RoomType::closet;     // 500 ms outlasts only the Closet's tail; Spring and Hall: InkcapTests_room
            return std::vector<Row> { kit::atMost ("determinism", "from bar 17 vs from bar 1, after 500 ms", kit::format ("Glitch %s", glitchTypeName (type)),
                                                   barSeventeenDb (s, gateRate), barSeventeenLimitDb, "dB", "the defaults, Room's Closet") };
        });
    return kit::runJobs (jobs, o.jobs);
}

/** Chaos 0: Glitch's event list repeats with its pattern's period; Warble's tone swings as a sine at the LFO rate. */
inline std::vector<Row> periodicRows (const Options&)
{
    std::vector<Row> rows;
    int irregular = 0;
    for (int type = 0; type < 5; ++type)
        for (const auto damage : { 0.3f, 0.7f, 1.0f })
        {
            GlitchSettings g { true, 1.0f, (GlitchType) type, defaultGlitchRate, 0.5f, 0.5f };
            const auto p = glitch::patternFor (g, damage, 0.0f);
            const auto period = glitch::periodFor (p.density) * (type == (int) GlitchType::any ? 4 : 1);
            for (int64_t k = 0; k < 2000; ++k)
            {
                const auto a = glitch::eventAt (0x4393'0A3Du, p, k), b = glitch::eventAt (0x4393'0A3Du, p, k + period);
                irregular += a.has_value() == b.has_value() && (! a || (a->type == b->type && a->repeats == b->repeats)) ? 0 : 1;
            }
        }
    rows.push_back (kit::atMost ("periodic", "Glitch", "slots that differ one period later", irregular, 0.0, "slots",
                                 "every type at Damage 30, 70, 100 %, 2000 slots"));

    for (int type = 0; type < 3; ++type)
    {
        WarbleModule w;
        w.prepare ({ gateRate, 512, 2 });
        WarbleSettings s { true, 1.0f, (WarbleType) type, 0.5f, false, 0.0f };
        const auto lfo = warble::freeHz ((WarbleType) type, 0.5f);
        const auto x = analysis::sine (1000.0, gateRate, std::max (4.0, 5.0 / lfo), 0.5);
        const auto out = testing::renderModule (w, s, testing::Macros { 1.0f, 0.0f }, { x, x }, 512, gateRate);
        const auto track = analysis::frequencyTrack (out.left, gateRate, (size_t) (0.5 * gateRate));

        // What a pure sine at the LFO rate does not explain, relative to its swing.
        const auto [swing, residual] = analysis::fitSine (track, lfo, gateRate);
        rows.push_back (kit::atMost ("periodic", "Warble", kit::format ("%s: residual beside a pure LFO", moduleInfo (Module::warble).types[(size_t) type]),
                                     100.0 * residual / std::max (swing, 1.0e-9), lfoResidualLimitPercent, "%", "a 1 kHz tone's frequency track"));
    }
    return rows;
}

/**
    The 3rd-difference crest on a 330 Hz sine: Glitch's event edges per type, and Bypass, Mix,
    Output, Warble on/off and type, seed and Damage changing with Glitch, Hiss and Bits off
    (Settled 35 and 44: their events, noise and steps are the sound).
*/
inline std::vector<Row> clickRows (const Options& o)
{
    const auto x = analysis::sine (330.0, gateRate, 4.0, 0.5);
    const Stereo in { x, x };
    const auto window = (std::int64_t) (0.1 * gateRate);
    std::vector<kit::Job> jobs;
    for (int type = 0; type < 5; ++type)
        jobs.push_back ([&in, window, type]
        {
            auto worst = -300.0;
            for (const auto length : { 0.0f, 1.0f })
            {
                auto s = only (Module::glitch, 0.8f, 0.3f, type);
                s.glitch.length = length;
                worst = std::max (worst, analysis::clickCrestDb (render (s, in, 256, gateRate).left, window));
            }
            return std::vector<Row> { kit::atMost ("clicks", "Glitch event edges", glitchTypeName (type), worst, clickLimitDb, "dB",
                                                   "Damage 80 %, Chaos 30 %, Length 0 and 100 %") };
        });
    jobs.push_back ([&in, window]
    {
        auto s = everyModule (0.7f, 0.3f);
        s.glitch.on = false;
        s.hiss.on = false;
        s.bits.on = false;
        const auto out = render (s, in, 256, gateRate, {}, [] (int64_t start, dsp::ChainSettings& c)
        {
            const auto t = (double) start / gateRate;
            c.bypass = t > 0.5 && t < 1.0;
            c.mix = t < 1.5 ? 1.0f : 0.4f;
            c.outputDb = t < 2.0 ? 0.0f : -9.0f;
            c.warble.on = ! (t > 2.5 && t < 3.0);
            c.warble.type = t < 3.2 ? WarbleType::wow : WarbleType::flutter;
            c.seed = t < 3.5 ? 1u : 2u;
            c.damage = t < 3.7 ? 0.7f : 0.0f;
        });
        return std::vector<Row> { kit::atMost ("clicks", "the chain", "Bypass, Mix, Output, Warble on/off and type, seed, Damage",
                                               analysis::clickCrestDb (out.left, window), clickLimitDb, "dB", "Glitch, Hiss and Bits off") };
    });
    return kit::runJobs (jobs, o.jobs);
}

/** Hiss off, every other module on, the longest Hall and Spring: exact silence after the input stops, no subnormal on the way. */
inline std::vector<Row> silenceRows (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto type : { RoomType::hall, RoomType::spring })
        jobs.push_back ([type]
        {
            auto s = everyModule (1.0f, 0.5f, 1.0f, 0);
            s.hiss.on = false;
            s.room.type = type;
            s.room.size = 1.0f;
            const auto burst = (size_t) (0.5 * gateRate);
            auto in = analysis::programme (gateRate, 0.5 + RoomModule::maxTailSeconds * 2.0, 31);
            std::fill (in.left.begin() + (std::ptrdiff_t) burst, in.left.end(), 0.0f);
            std::fill (in.right.begin() + (std::ptrdiff_t) burst, in.right.end(), 0.0f);
            const auto out = render (s, in, 512, gateRate);

            auto lastSound = burst;
            auto subnormals = 0;
            for (size_t k = burst; k < out.size(); ++k)
            {
                if (std::abs (out.left[k]) > 0.0f || std::abs (out.right[k]) > 0.0f)
                    lastSound = k;
                subnormals += std::fpclassify (out.left[k]) == FP_SUBNORMAL || std::fpclassify (out.right[k]) == FP_SUBNORMAL;
            }
            const auto name = type == RoomType::hall ? "Hall" : "Spring";
            const auto limit = (double) (out.size() - 2 - burst) / gateRate;
            return std::vector<Row> {
                kit::atMost ("silence", name, "last sound after the input stops", (double) (lastSound - burst) / gateRate, limit, "s",
                             "silent before the render ends"),
                kit::atMost ("silence", name, "subnormal samples", subnormals, 0.0, "samples"),
            };
        });
    return kit::runJobs (jobs, o.jobs);
}

/** Glitch's events land on the grid to the sample at 60-200 BPM, with swing, at four Rates. */
inline std::vector<Row> tempoRows (const Options&)
{
    struct Log final : GlitchModule::EventLog
    {
        std::vector<std::pair<int64_t, int64_t>> starts;    // slot, sample
        void fired (const glitch::Event& e, int64_t sample, bool) override { starts.emplace_back (e.slot, sample); }
    };

    int64_t worst = 0;
    size_t events = 0;
    for (const auto bpm : { 60.0, 97.0, 140.0, 200.0 })
        for (const auto swing : { 0.5f, 0.62f, 0.75f })
            for (const auto rate : { 0, 4, 7, 11 })
            {
                GlitchModule module;
                module.prepare ({ gateRate, 333, 2 });
                Log log;
                module.setEventLog (&log);
                GlitchSettings g { true, 1.0f, GlitchType::skip, rate, 0.5f, swing };
                const testing::Transport t { true, 5.37, bpm };
                const auto in = analysis::programme (gateRate, 4.0, 3);
                testing::renderModule (module, g, testing::Macros { 1.0f, 1.0f }, in, 333, gateRate, t);

                const Grid grid { glitchRates[(size_t) rate].beats, swing };
                for (const auto& [slot, sample] : log.starts)
                {
                    // On the grid: the first sample at or after the slot's start (within Grid::epsilon).
                    const auto exact = (grid.slotStart (slot) - Grid::epsilon - 5.37) * 60.0 / bpm * gateRate;
                    worst = std::max (worst, std::abs (sample - (int64_t) std::ceil (exact)));
                    ++events;
                }
            }
    return { kit::atMost ("tempo", "Glitch events", "worst start vs the grid", (double) worst, 0.0, "smp", "60-200 BPM, swing 50-75 %, Rates 0, 4, 7, 11"),
             kit::gated ("tempo", "Glitch events", "events measured", (double) events, 101.0, 101.0, std::numeric_limits<double>::infinity(), "events",
                         "more than 100") };
}

/**
    Match: pink noise at -18 dBFS, loudness out against in with Match on, Amount 100 %, each module
    alone at its controls' defaults: every module and type at Damage 25 ... 100 %; quick: Crush,
    Bits, Hiss and Room at 30, 65 and 100 %, Glitch's Chew and Stall at 100 %.
*/
inline std::vector<Row> matchRows (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (int m = 0; m < numModules; ++m)
    {
        const auto module = (Module) m;
        const auto& info = moduleInfo (module);
        for (int type = 0; type < (int) info.types.size(); ++type)
        {
            std::vector<float> damages;
            if (! o.quick)
                damages = { 0.25f, 0.5f, 0.75f, 1.0f };
            else if (module == Module::glitch)
                damages = type == (int) GlitchType::chew || type == (int) GlitchType::stall ? std::vector { 1.0f } : std::vector<float> {};
            else if (module != Module::warble)
                damages = { 0.3f, 0.65f, 1.0f };
            for (const auto damage : damages)
                jobs.push_back ([module, type, damage]
                {
                    const auto c = defaultControls (module);
                    const auto& i = moduleInfo (module);
                    return std::vector<Row> { kit::gated ("match", i.name, kit::format ("%s, Damage %g %%", i.types[(size_t) type], 100.0 * damage),
                                                          gainDb (alone (module, type, c.a, c.b, 1.0f, damage, true)), 0.0, -matchLimitDb, matchLimitDb,
                                                          "dB", "loudness out - in, the controls' defaults") };
                });
        }
    }
    return kit::runJobs (jobs, o.jobs);
}

/**
    Mix at 50 % against the in-phase sum of wet and dry, 100 Hz ... 0.4 fs, each of Crush and Bits
    alone at a light and a middle Damage, at 44.1 and 48 kHz, 41 tones; quick: one Damage per type,
    48 kHz, 25 tones. Phone from 1 kHz: its 300 Hz low cut leads the dry below its band.
*/
inline std::vector<Row> mixRows (const Options& o)
{
    struct Case
    {
        Module module;
        int type;
        float damage;
    };
    std::vector<Case> cases;
    if (o.quick)
        cases = { { Module::crush, 0, 0.05f }, { Module::crush, 1, 0.5f }, { Module::crush, 2, 0.05f }, { Module::crush, 3, 0.05f },
                  { Module::bits, 0, 0.1f },   { Module::bits, 1, 0.4f },  { Module::bits, 2, 0.1f } };
    else
    {
        for (int type = 0; type < 4; ++type)
            for (const auto damage : { 0.05f, 0.5f })
                cases.push_back ({ Module::crush, type, damage });
        for (int type = 0; type < 3; ++type)
            for (const auto damage : { 0.1f, 0.4f })
                cases.push_back ({ Module::bits, type, damage });
    }

    std::vector<kit::Job> jobs;
    for (const auto rate : o.quick ? std::vector { gateRate } : std::vector { 44100.0, gateRate })
        for (const auto& c : cases)
            jobs.push_back ([rate, c, steps = o.quick ? 24 : 40]
            {
                auto s = only (c.module, c.damage, 0.0f, c.type);
                if (c.module == Module::crush)
                    s.crush.drive = 0.0f;
                else
                    s.bits = { true, 1.0f, (BitsType) c.type, 0.5f, 1.0f, 0.0f };
                const auto phone = c.module == Module::bits && c.type == 2;
                const auto& info = moduleInfo (c.module);
                return std::vector<Row> { kit::gated ("mix", rateName (rate), kit::format ("%s %s, Damage %g %%", info.name, info.types[(size_t) c.type], 100.0 * c.damage),
                                                      mixCombDb (s, rate, phone ? 1000.0 : 100.0, steps), 0.0, mixCombLimitDb, std::numeric_limits<double>::infinity(),
                                                      "dB", phone ? "1 kHz ... 0.4 fs, the worst tone" : "100 Hz ... 0.4 fs, the worst tone") };
            });
    return kit::runJobs (jobs, o.jobs);
}

/** CPU at 48 kHz, stereo, one core (PLAN.md, Performance budget; Settled 56): the median of three 10 s renders. */
inline std::vector<Row> cpuRows (const Options&)
{
    dsp::ChainSettings idle;
    idle.glitch.on = idle.warble.on = idle.crush.on = idle.bits.on = idle.hiss.on = idle.room.on = false;
    auto defaults = everyModule (1.0f, 0.5f, 1.0f, 0);
    defaults.room.type = RoomType::room;
    return { kit::atMost ("cpu", "48 kHz stereo", "idle (every module off)", cpuPercent (idle, gateRate), 0.2, "%"),
             kit::atMost ("cpu", "48 kHz stereo", "every module at full Damage, the default types", cpuPercent (defaults, gateRate), 3.0, "%"),
             kit::atMost ("cpu", "48 kHz stereo", "every module at full Damage, each at its heaviest", cpuPercent (heaviest(), gateRate), 4.0, "%"),
             kit::atMost ("cpu", "48 kHz stereo", "Crush alone, Tape (its heaviest), full Damage", cpuPercent (heaviest ((int) Module::crush), gateRate), 1.5,
                          "%") };
}

} // namespace inkcap::gates
