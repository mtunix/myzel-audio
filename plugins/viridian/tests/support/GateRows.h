#pragma once

#include "support/ChainGates.h"

#include "common/dsp/FloatCompare.h"
#include "common/testing/Gates.h"

#include <string>
#include <vector>

/**
    The Console's quality gates (PLAN.md, Measurement and quality gates) as gate rows, each limit
    stated once: ViridianMeasure prints them (runMeasureTool), GateTests.cpp checks them
    (checkRows), each on its own grid. The measurements are ChainGates.h's.
*/
namespace viridian::gates
{

namespace kit = myzel::testing::gates;
using kit::Row;

inline constexpr double displayLimitDb = 0.05;      // the drawn curve against the measured response
inline constexpr double networkLimitDb = 0.1;       // the measured response against the netlists' H(s); flat against the netlists' flat (Settled 12)
inline constexpr double driveLevelLimitDb = 0.1;    // the small-signal level over Drive -12 ... +24 dB
inline constexpr double clickLimitDb = -60.0;       // the 3rd-difference crest of every change
inline constexpr double aliasLimitDbc = -80.0;      // Settled 16, Provisional 4, 6 and 11
inline constexpr double callbackShare = 0.75;       // of the period, the longest callback around a change (Settled 19)

inline const char* cardName (bool alt) { return alt ? "later card" : "early card"; }
inline std::string rateName (double fs) { return kit::format ("%g kHz", fs / 1000.0); }

inline constexpr Control consoleSweptKnobs[] { Control::hpfFreq, Control::lowFreq, Control::lowGain, Control::lmFreq, Control::lmGain, Control::lmQ,
                                               Control::hmFreq,  Control::hmGain,  Control::hmQ,     Control::highFreq, Control::highGain, Control::lpfFreq };

inline std::string controlName (Control c) { return kit::format ("control %d", (int) c); }

//==============================================================================
using CurvesPerRate = std::array<Curve, std::size (rates)>;

/** Each setting through the chain at every rate (a chain per rate and job, reused over its settings), on `jobs` threads. */
inline std::vector<CurvesPerRate> consoleCurves (const std::vector<dsp::ChainSettings>& settings, int jobs)
{
    std::vector<CurvesPerRate> curves (settings.size());
    const auto hz = curveHz();
    const auto chunks = std::min<size_t> (settings.size(), (size_t) std::max (1, jobs) * 4);
    std::vector<kit::Job> work;
    for (size_t c = 0; c < chunks; ++c)
        work.push_back ([&, c]
        {
            for (size_t k = 0; k < std::size (rates); ++k)
            {
                dsp::EqChain chain;
                chain.prepare (rates[k], 512, 2, settings[c]);
                const auto amps = ampsOnlyResponse (chain, rates[k], hz);
                for (size_t i = c; i < settings.size(); i += chunks)
                    curves[i][k] = consoleCurve (chain, settings[i], rates[k], hz, amps);
            }
            return std::vector<Row> {};
        });
    kit::runJobs (work, jobs);
    return curves;
}

/** Display = audio within 0.05 dB, and the measured response against the netlists' H(s) within 0.1 dB, 20 Hz ... 20 kHz, per setting and rate. */
inline std::vector<Row> curveRows (const std::vector<NamedSettings>& settings, const std::vector<CurvesPerRate>& curves)
{
    const auto hz = curveHz();
    std::vector<Row> rows;
    for (size_t k = 0; k < std::size (rates); ++k)
        for (size_t i = 0; i < settings.size(); ++i)
        {
            const auto& c = curves[i][k];
            rows.push_back (kit::atMost ("curves", rateName (rates[k]) + ": display = audio", settings[i].name, worstDb (c.display, c.measured, hz),
                                         displayLimitDb, "dB"));
            rows.push_back (kit::atMost ("curves", rateName (rates[k]) + ": measured against the netlists' H(s)", settings[i].name,
                                         worstDb (c.analog, c.measured, hz), networkLimitDb, "dB", "ngspice: tools/measure/compare.py"));
        }
    return rows;
}

/** A few settings per card, among them the later card's high-pass joined to its bands: the curves gate's reduced grid. */
inline std::vector<NamedSettings> sampleCurveSettings()
{
    std::vector<NamedSettings> picked;
    for (const bool alt : { false, true })
        for (auto& s : consoleGrid (alt, 3))
            for (const auto* name : { ": Init", ": HPF 70 %", ": HPF 100 %", ": LPF 0 %", ": HMF boost, Q 100 %, freq 100 %", ": HF shelf boost, freq 0 %",
                                      ": LF bell cut, freq 0 %", ": every band at work, LF shelf, HF bell", ": random 2" })
                if (s.name.ends_with (name))
                    picked.push_back (s);
    return picked;
}

/** The curves gate on the reduced grid (18 settings) or both cards' whole grids (consoleGrid()). */
inline std::vector<Row> curveRows (bool quick, int jobs)
{
    std::vector<NamedSettings> grid;
    if (quick)
        grid = sampleCurveSettings();
    else
        for (const bool alt : { false, true })
            for (auto& s : consoleGrid (alt))
                grid.push_back (std::move (s));
    std::vector<dsp::ChainSettings> settings;
    for (const auto& g : grid)
        settings.push_back (g.settings);
    return curveRows (grid, consoleCurves (settings, jobs));
}

//==============================================================================
/** Flat (Init, EQ In) against the netlists' own flat on both cards at every rate (Settled 12: the drawn card lifts by itself); the lift over the amps reported. */
inline std::vector<Row> flatRows()
{
    std::vector<Row> rows;
    for (const bool alt : { false, true })
        for (const auto fs : rates)
        {
            const auto f = flatness (consoleFlat (alt), fs);
            rows.push_back (kit::atMost ("flat", cardName (alt), rateName (fs) + ": against the netlists' flat", f.fromNetwork, networkLimitDb, "dB"));
            rows.push_back (kit::reported ("flat", cardName (alt), rateName (fs) + ": the circuit's lift over the amps alone", f.fromAmps, "dB"));
        }
    return rows;
}

/**
    Drive: the small-signal level over -12 ... +24 dB within 0.1 dB (44.1 and 192 kHz; 96 kHz too
    unless quick), Drive jumping -12 <-> +24 dB and Output -24 <-> +24 dB every 50 ms without a
    click (44.1 and 96 kHz), on both cards.
*/
inline std::vector<Row> driveRows (bool quick)
{
    std::vector<Row> rows;
    for (const bool alt : { false, true })
    {
        const auto working = consoleWorking (alt);
        for (const auto fs : quick ? std::vector { 44100.0, 192000.0 } : std::vector { 44100.0, 96000.0, 192000.0 })
            rows.push_back (kit::atMost ("drive", cardName (alt), rateName (fs) + ": small-signal level over Drive, worst from Drive 0",
                                         driveDeviationDb (working, fs), driveLevelLimitDb, "dB", "every band at work, 1 kHz at -60 dBFS"));
        for (const auto fs : { 44100.0, 96000.0 })
        {
            rows.push_back (kit::atMost ("drive", cardName (alt), rateName (fs) + ": Drive jumping -12 <-> +24 dB, crest", driveJumpCrestDb (working, fs),
                                         clickLimitDb, "dB", "the amps linear (-40 dBFS)"));
            rows.push_back (kit::atMost ("drive", cardName (alt), rateName (fs) + ": Output jumping -24 <-> +24 dB, crest", outputJumpCrestDb (working, fs),
                                         clickLimitDb, "dB"));
        }
    }
    return rows;
}

/** THD (H2 ... H9) in dB re the fundamental, 96 kHz, Init, at 50 Hz, 1 kHz and 10 kHz against level and Drive: reported. */
inline std::vector<Row> thdRows()
{
    std::vector<Row> rows;
    for (const bool alt : { false, true })
    {
        const auto flat = consoleFlat (alt);
        for (const auto drive : { 0.0f, 12.0f, 24.0f })
            for (const auto level : { -40.0, -20.0, -12.0, -6.0, -1.0 })
            {
                if (drive > 0.0f && level > -12.0)
                    continue;
                for (const auto hz : { 50.0, 1000.0, 10000.0 })
                    rows.push_back (kit::reported ("thd", kit::format ("%s, Drive %+g dB", cardName (alt), drive), kit::format ("%g dBFS, %g Hz", level, hz),
                                                   thdDb (flat, hz, level, drive), "dB"));
            }
    }
    return rows;
}

//==============================================================================
/** Each render below -80 dBc (against the tone at the stage that clips it, or the input); grouped by card and tone. */
inline std::vector<Row> aliasRows (const std::vector<AliasCase>& cases, int jobs, AliasReference reference = AliasReference::clippingStage)
{
    const auto results = aliasDbc (cases, jobs, reference);
    std::vector<Row> rows;
    for (size_t k = 0; k < cases.size(); ++k)
    {
        const auto card = cases[k].settings.alt ? "later card" : "early card";
        rows.push_back (kit::atMost ("aliasing", kit::format ("%s, %g Hz", card, cases[k].toneHz), kit::format ("%s, Drive %+g dB", cases[k].name.c_str(), cases[k].driveDb),
                                     results[k], aliasLimitDbc, reference == AliasReference::input ? "dB" : "dBc",
                                     reference == AliasReference::input ? "re the input tone" : "re the tone at the clipping stage"));
    }
    return rows;
}

/**
    7 kHz at -1 dBFS, 44.1 kHz, at every Drive -12 ... +24 dB in 3 dB steps, Init and every band at
    work; unless quick also the full grid (aliasGrid(), 14 170 renders), the tone scan
    (aliasToneScan(), 524) and input near Nyquist (aliasNyquistScan(), 390, re the input).
*/
inline std::vector<Row> aliasRows (bool quick, int jobs)
{
    std::vector<AliasCase> cases;
    for (const bool alt : { false, true })
        for (float drive = -12.0f; drive <= 24.0f; drive += 3.0f)
        {
            cases.push_back ({ std::string (cardName (alt)) + ", Init", consoleFlat (alt), drive, 7000.0 });
            cases.push_back ({ std::string (cardName (alt)) + ", every band at work", consoleWorking (alt), drive, 7000.0 });
        }
    if (quick)
        return aliasRows (cases, jobs);
    for (auto& c : aliasGrid())
        cases.push_back (std::move (c));
    for (auto& c : aliasToneScan())
        cases.push_back (std::move (c));
    auto rows = aliasRows (cases, jobs);
    for (auto& r : aliasRows (aliasNyquistScan(), jobs, AliasReference::input))
    {
        r.group += ", input near Nyquist";
        rows.push_back (std::move (r));
    }
    return rows;
}

//==============================================================================
/** One knob swept end to end and back from every band at work, each card. */
inline std::vector<Row> sweepRows (bool alt, double fs, const std::vector<Control>& controls)
{
    std::vector<Row> rows;
    for (const auto c : controls)
        rows.push_back (kit::atMost ("automation", kit::format ("%s, %s: one knob swept", cardName (alt), rateName (fs).c_str()), controlName (c),
                                     sweepCrestDb (consoleWorking (alt), c, fs), clickLimitDb, "dB"));
    return rows;
}

/** Every knob jumped in one block between both ends of its travel and the middle (travelPoints()); its overshoot reported unless quick. */
inline std::vector<Row> knobJumpRows (bool alt, double fs, bool overshoot = false)
{
    std::vector<Row> rows;
    const auto group = kit::format ("%s, %s: one knob jumped", cardName (alt), rateName (fs).c_str());
    for (const auto c : consoleSweptKnobs)
        for (const auto from : travelPoints (c))
            for (const auto to : travelPoints (c))
            {
                if (std::abs (from - to) < 0.01f)
                    continue;
                const auto item = kit::format ("%s from %.2f to %.2f", controlName (c).c_str(), from, to);
                rows.push_back (kit::atMost ("automation", group, item, jumpCrestDb (consoleWorking (alt), c, from, to, fs), clickLimitDb, "dB"));
                if (overshoot)
                    rows.push_back (kit::reported ("automation", group + ", overshoot", item, jumpOvershootDb (consoleWorking (alt), c, from, to, fs), "dB",
                                                   "the largest peak in 30 ms over the steady one"));
            }
    return rows;
}

/** Each knob group of a base (consoleGroups()) swept together; `firstOnly`: its first group. */
inline std::vector<Row> groupSweepRows (bool alt, int base, double fs, bool firstOnly = false)
{
    const auto b = consoleBases (alt)[(size_t) base];
    std::vector<Row> rows;
    for (const auto& [name, g] : consoleGroups (b))
    {
        rows.push_back (kit::atMost ("automation", kit::format ("%s, %s: knobs swept together", cardName (alt), rateName (fs).c_str()), b.name + ", " + name,
                                     groupSweepCrestDb (b.settings, g, fs), clickLimitDb, "dB"));
        if (firstOnly)
            break;
    }
    return rows;
}

/** Each knob group of a base jumped together between its travel points, at the tone's worst phase; `firstOnly`: its first group. */
inline std::vector<Row> groupJumpRows (bool alt, int base, double fs, bool firstOnly = false)
{
    const auto b = consoleBases (alt)[(size_t) base];
    std::vector<Row> rows;
    for (const auto& [name, g] : consoleGroups (b))
    {
        rows.push_back (kit::atMost ("automation", kit::format ("%s, %s: knobs jumped together", cardName (alt), rateName (fs).c_str()), b.name + ", " + name,
                                     groupJumpsCrestDb (b.settings, g, fs), clickLimitDb, "dB"));
        if (firstOnly)
            break;
    }
    return rows;
}

/** Every knob jumped at once between `pairs` seeded random settings from a base (seeds: randomJumpPairs()), at the tone's worst phase. */
inline Row randomJumpRow (bool alt, int base, double fs, int pairs, int threads, unsigned seeds)
{
    const auto b = consoleBases (alt)[(size_t) base];
    const auto [crest, pair] = randomJumpsCrestDb (b, fs, pairs, threads, seeds);
    return kit::atMost ("automation", kit::format ("%s, %s: every knob jumped between random settings", cardName (alt), rateName (fs).c_str()), b.name, crest,
                        clickLimitDb, "dB", kit::format ("worst pair %d of %d, seeds %u", pair, pairs, seeds));
}

/** `pairs` whole settings' changes from one card (presetJumpPairs()), read against the tone's level around each click; their overshoot reported when `overshoot`. */
inline std::vector<Row> presetJumpRows (bool alt, double fs, int pairs, int threads, unsigned seeds, bool overshoot = false)
{
    const auto group = kit::format ("%s, %s: whole settings", cardName (alt), rateName (fs).c_str());
    const auto presets = presetJumpPairs (alt, pairs, seeds);
    const auto [crest, pair] = jumpPairsCrestDb (presets, fs, threads, true);
    std::vector<Row> rows { kit::atMost ("automation", group, "every parameter jumped as a preset change does", crest, clickLimitDb, "dB",
                                         kit::format ("worst pair %d of %d, seeds %u", pair, pairs, seeds)) };
    if (overshoot)
    {
        const auto [over, overPair] = jumpPairsOvershootDb (presets, fs, threads);
        rows.push_back (kit::reported ("automation", group + ", overshoot", "the largest level after a preset change over the steady ones", over, "dB",
                                       kit::format ("pair %d", overPair)));
    }
    return rows;
}

/** `pairs` pairs of whole settings from one card A/B-toggled every 50 and every 200 ms, read against the tone's level around each click. */
inline std::vector<Row> toggleRows (bool alt, double fs, int pairs, int threads, unsigned seeds)
{
    const auto toggles = presetJumpPairs (alt, pairs, seeds);
    std::vector<Row> rows;
    for (const auto period : { 0.05, 0.2 })
    {
        const auto [toggled, togglePair] = togglePairsCrestDb (toggles, fs, period, threads, true);
        rows.push_back (kit::atMost ("automation", kit::format ("%s, %s: whole settings", cardName (alt), rateName (fs).c_str()),
                                     kit::format ("A/B toggled every %g ms", 1000.0 * period), toggled, clickLimitDb, "dB",
                                     kit::format ("worst pair %d of %d, seeds %u", togglePair, pairs, seeds)));
    }
    return rows;
}

/** Alt crossfades the cards, both ways, at 44.1 and 48 kHz in blocks of 32 and 256. */
inline std::vector<Row> altRows()
{
    std::vector<Row> rows;
    for (const auto fs : { 44100.0, 48000.0 })
        for (const bool from : { false, true })
            for (const int block : { 32, 256 })
            {
                const auto at = (size_t) (0.5 * fs);
                dsp::EqChain chain;
                chain.prepare (fs, block, 2, consoleWorking (from));
                const auto out = render (
                    chain,
                    [&] (size_t pos)
                    {
                        auto s = consoleWorking (from);
                        s.alt = pos >= at ? ! from : from;
                        return s;
                    },
                    sine (330.0, fs, 1.0, 0.25), block);
                const auto crest = std::max (clickCrestDb (out.left, (std::int64_t) (0.05 * fs)), clickCrestDb (out.right, (std::int64_t) (0.05 * fs)));
                rows.push_back (kit::atMost ("automation", "Alt: the other card",
                                             kit::format ("%s to %s, %s, blocks of %d", cardName (from), cardName (! from), rateName (fs).c_str(), block), crest,
                                             clickLimitDb, "dB"));
            }
    return rows;
}

/** The shape keys, a filter Off, EQ In, Stereo, and a change to and from every other model, from every band at work, 44.1 kHz. */
inline std::vector<Row> switchRows (bool alt)
{
    const auto working = consoleWorking (alt);
    const auto at = (size_t) (0.5 * 44100.0);
    const auto stepCrest = [&] (const std::function<void (dsp::ChainSettings&)>& change, bool after = true)
    {
        return automationCrestDb (
            [&] (size_t pos)
            {
                auto s = working;
                if ((pos >= at) == after)
                    change (s);
                return s;
            },
            44100.0, 1.0);
    };
    const auto group = std::string (cardName (alt)) + ": switches";
    std::vector<Row> rows;
    const std::pair<const char*, std::function<void (dsp::ChainSettings&)>> steps[] {
        { "LF shape", [] (dsp::ChainSettings& s) { s.positions[(size_t) Control::lowShape] = 1.0f - s.positions[(size_t) Control::lowShape]; } },
        { "HF shape", [] (dsp::ChainSettings& s) { s.positions[(size_t) Control::highShape] = 1.0f - s.positions[(size_t) Control::highShape]; } },
        { "high-pass Off", [] (dsp::ChainSettings& s) { s.positions[(size_t) Control::hpfFreq] = 0.0f; } },
        { "low-pass Off", [] (dsp::ChainSettings& s) { s.positions[(size_t) Control::lpfFreq] = 1.0f; } },
        { "EQ In off", [] (dsp::ChainSettings& s) { s.eqIn = false; } },
        { "Stereo to Side", [] (dsp::ChainSettings& s) { s.stereo = StereoMode::side; } },
    };
    for (const auto& [name, change] : steps)
        rows.push_back (kit::atMost ("automation", group, name, stepCrest (change), clickLimitDb, "dB"));
    for (int m = 0; m < numModels; ++m)
        if (m != (int) Model::console)
            for (const bool to : { true, false })
                rows.push_back (kit::atMost ("automation", group, kit::format ("model %s %s", to ? "to" : "from", info (static_cast<Model> (m)).name),
                                             stepCrest ([m] (dsp::ChainSettings& s) { s.model = static_cast<Model> (m); }, to), clickLimitDb, "dB"));
    return rows;
}

/**
    Automation on both cards: every knob swept (44.1 kHz) and jumped, each base's knob groups, random
    every-knob jumps, preset changes and A/B toggles, Alt, the switches and model changes. Quick: 44.1
    kHz, each base's first group, three pairs; else every rate, 1000 random pairs per base, 1000
    preset changes and 500 toggled pairs from measureSeeds on `jobs` threads.
*/
inline std::vector<Row> automationRows (bool quick, int jobs)
{
    std::vector<kit::Job> work;
    const auto fsList = quick ? std::vector { 44100.0 } : std::vector<double> (std::begin (rates), std::end (rates));
    for (const bool alt : { false, true })
    {
        work.push_back ([alt] { return sweepRows (alt, 44100.0, { std::begin (consoleSweptKnobs), std::end (consoleSweptKnobs) }); });
        for (const auto fs : fsList)
        {
            work.push_back ([alt, fs, quick] { return knobJumpRows (alt, fs, ! quick); });
            for (int b = 0; b < (int) consoleBases (alt).size(); ++b)
            {
                work.push_back ([alt, b, fs, quick] { return groupSweepRows (alt, b, fs, quick); });
                work.push_back ([alt, b, fs, quick] { return groupJumpRows (alt, b, fs, quick); });
            }
        }
        work.push_back ([alt] { return switchRows (alt); });
    }
    work.push_back ([] { return altRows(); });
    auto rows = kit::runJobs (work, jobs);

    // These spread their own pairs over the threads.
    for (const bool alt : { false, true })
        for (const auto fs : fsList)
        {
            for (int b = 0; b < (int) consoleBases (alt).size(); ++b)
                rows.push_back (randomJumpRow (alt, b, fs, quick ? 3 : 1000, jobs, measureSeeds));
            for (auto& r : presetJumpRows (alt, fs, quick ? 3 : 1000, jobs, measureSeeds, ! quick))
                rows.push_back (std::move (r));
            for (auto& r : toggleRows (alt, fs, quick ? 3 : 500, jobs, measureSeeds))
                rows.push_back (std::move (r));
        }
    return rows;
}

/** Tolerance 0: L and R bit-identical for identical input (Drive +18 dB). Noise 0: silence in, exact silence out (Drive +24 dB). */
inline std::vector<Row> identityRows()
{
    std::vector<Row> rows;
    for (const bool alt : { false, true })
    {
        {
            auto s = consoleWorking (alt);
            s.driveDb = 18.0f;
            dsp::EqChain chain;
            chain.prepare (48000.0, 512, 2, s);
            std::mt19937 rng (5);
            std::uniform_real_distribution<float> dist (-0.25f, 0.25f);
            auto x = Stereo::silence (48000);
            for (auto& v : x.left)
                v = dist (rng);
            x.right = x.left;
            const auto out = render (chain, s, x);
            long differ = 0;
            for (size_t i = 0; i < out.size(); ++i)
                differ += myzel::dsp::isExactly (out.left[i], out.right[i]) ? 0 : 1;
            rows.push_back (kit::atMost ("identity", cardName (alt), "Tolerance 0: samples where L and R differ", (double) differ, 0.0, "samples",
                                         "identical noise in, Drive +18 dB"));
        }
        {
            auto s = consoleWorking (alt);
            s.driveDb = 24.0f;
            dsp::EqChain chain;
            chain.prepare (48000.0, 512, 2, s);
            const auto out = render (chain, s, Stereo::silence (96000));
            long sounding = 0;
            for (size_t i = 0; i < out.size(); ++i)
                sounding += myzel::dsp::isExactly (out.left[i], 0.0f) && myzel::dsp::isExactly (out.right[i], 0.0f) ? 0 : 1;
            rows.push_back (kit::atMost ("identity", cardName (alt), "Noise 0: samples not 0 for silence in", (double) sounding, 0.0, "samples", "Drive +24 dB"));
        }
    }
    return rows;
}

//==============================================================================
/**
    CPU at 48 kHz stereo (PLAN.md, Performance budget; Settled 22, Provisional 10), medians of seven
    runs: the worst cases with the controls at rest up to the amps' rails at Drive 0 against the
    budget, driven into them against the ceiling (consoleCpuCases()); a model crossfade against the
    two budgets' sum; the cost at -6 dBFS, at Drive +6 dB and while four frequencies move reported.
*/
inline std::vector<Row> cpuRows (bool alt)
{
    const auto& console = info (Model::console);
    const auto group = std::string (cardName (alt)) + ", 48 kHz stereo";
    std::vector<Row> rows;
    for (const auto& c : consoleCpuCases (alt))
        rows.push_back (kit::atMost ("cpu", group, c.name + (c.intoRails ? " (ceiling)" : ""),
                                     medianOf (7, [&] { return cpuPercent (c.settings, false, 3.0, c.input); }),
                                     c.intoRails ? console.cpuDriveCeilingPercent : console.cpuBudgetPercent, "%"));
    auto s = consoleWorking (alt);
    s.noise = s.tolerance = 1.0f;
    for (int m = 0; m < numModels; ++m)
        if (m != (int) Model::console)
        {
            const auto other = static_cast<Model> (m);
            rows.push_back (kit::atMost ("cpu", group, kit::format ("while a change to %s and back runs both", info (other).name),
                                         medianOf (7, [&] { return modelChangeCpuPercent (s, other, 3.0); }),
                                         console.cpuBudgetPercent + info (other).cpuBudgetPercent, "%", "the two budgets' sum"));
        }
    rows.push_back (kit::reported ("cpu", group, "every band at work, noise peaking at -6 dBFS", medianOf (7, [&] { return cpuPercent (s, false, 3.0, (float) fromDb (-6.0)); }),
                                   "%"));
    auto driven = s;
    driven.driveDb = 6.0f;
    rows.push_back (kit::reported ("cpu", group, "every band at work, Drive +6 dB", medianOf (7, [&] { return cpuPercent (driven, false, 3.0); }), "%"));
    rows.push_back (kit::reported ("cpu", group, "four band frequencies moving", cpuPercent (s, true, 3.0), "%"));
    return rows;
}

/**
    Settled 19: the longest callback around every switch and model change (at Drive 0 and +24 dB),
    and the first one after prepare() and after reset(), best of five runs, within three quarters of
    the period at 96 kHz in blocks of 32 and 48 kHz in blocks of 64 (192 kHz in blocks of 64
    reported); and while every knob moves and a switch changes every 50 ms.
*/
inline std::vector<Row> callbackRows()
{
    std::vector<Row> rows;
    for (const auto& [fs, block, isGated] : { std::tuple { 96000.0, 32, true }, std::tuple { 48000.0, 64, true }, std::tuple { 192000.0, 64, false } })
    {
        const auto period = 1000.0 * block / fs;
        const auto group = kit::format ("%s, blocks of %d (period %.3f ms)", rateName (fs).c_str(), block, period);
        const auto row = [&] (const std::string& item, double ms)
        {
            return isGated ? kit::atMost ("callback", group, item, ms, callbackShare * period, "ms") : kit::reported ("callback", group, item, ms, "ms");
        };
        // At Drive +24 dB the amps' 8x clip runs on every sample (OpAmpClip).
        for (const auto drive : { 0.0f, 24.0f })
            for (auto c : consoleChanges())
            {
                c.before.driveDb = c.after.driveDb = drive;
                rows.push_back (row (c.name + (drive > 0.0f ? ", Drive +24 dB" : ""), worstCallbackMs (c.before, c.after, fs, block)));
            }
        auto with = [] (dsp::ChainSettings s, float tolerance, Model model)
        {
            s.tolerance = tolerance;
            s.model = model;
            return s;
        };
        for (const auto& [name, s] : { std::pair { "early card", consoleWorking (false) }, std::pair { "early card, Tolerance 50 %", with (consoleWorking (false), 0.5f, Model::console) },
                                       std::pair { "later card", consoleWorking (true) }, std::pair { "later card, Tolerance 50 %", with (consoleWorking (true), 0.5f, Model::console) },
                                       std::pair { "Inductor (a placeholder)", with (consoleWorking (true), 0.0f, Model::inductor) } })
        {
            const auto [prepared, reset] = firstCallbackMs (s, fs, block);
            rows.push_back (row (std::string ("first callback after prepare, ") + name, prepared));
            rows.push_back (row (std::string ("first callback after reset, ") + name, reset));
        }
        if (! isGated)
            continue;
        for (const bool alt : { false, true })
            for (const auto tolerance : { 0.0f, 0.5f })
                for (const auto drive : { 0.0f, 24.0f })
                {
                    auto s = consoleWorking (alt);
                    s.tolerance = tolerance;
                    s.driveDb = drive;
                    rows.push_back (row (kit::format ("every knob moving, switches changing, %s, Tolerance %d %%, Drive %+g dB", cardName (alt), (int) (100.0f * tolerance), drive),
                                         automatedCallbackMs (s, fs, block)));
                }
    }
    return rows;
}

} // namespace viridian::gates
