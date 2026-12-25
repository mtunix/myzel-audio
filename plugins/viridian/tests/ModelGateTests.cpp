// The gates every model must hold whatever its circuit, on Mastering, Proportional, Inductor and
// Passive through the real chain (the Console's own, larger grids are GateTests.cpp's). Figures of
// all five: ModelReportTests.cpp.

#include "support/ModelGates.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

using namespace viridian;
using namespace viridian::gates;

namespace
{
    constexpr Model newer[] { Model::mastering, Model::proportional, Model::inductor, Model::passive };

    struct Card
    {
        Model model;
        bool alt;
    };

    std::vector<Card> cards()
    {
        std::vector<Card> out;
        for (const auto m : newer)
        {
            out.push_back ({ m, false });
            if (info (m).alt.active)
                out.push_back ({ m, true });
        }
        return out;
    }

    Stereo programme (double fs, double seconds, float peak = 0.25f)
    {
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> dist (-peak, peak);
        auto s = Stereo::silence ((size_t) (seconds * fs));
        for (size_t i = 0; i < s.size(); ++i)
        {
            s.left[i] = dist (rng);
            s.right[i] = dist (rng);
        }
        return s;
    }
}

TEST_CASE ("Models: what is heard is what is drawn, and is the circuit's H(s)", "[models][curves]")
{
    const auto card = GENERATE (from_range (cards()));
    const auto fs = GENERATE (44100.0, 96000.0);
    auto grid = modelGrid (card.model, card.alt, 4);
    // Every fifth setting beside the extremes: ModelReportTests.cpp runs them all.
    std::vector<NamedSettings> reduced (grid.begin(), grid.begin() + 3);
    for (size_t i = 3; i < grid.size(); i += 5)
        reduced.push_back (grid[i]);
    const auto w = modelCurves (card.model, card.alt, fs, reduced, 1.0);
    INFO (info (card.model).name << (card.alt ? " (Alt)" : "") << " at " << fs << ": drawn " << w.display << " dB (" << w.displayAt << "), circuit "
                                 << w.circuit << " dB (" << w.circuitAt << "), whole plugin against the editor's curve " << w.whole << " dB (" << w.wholeAt << ")");
    CHECK (w.finite);
    CHECK (w.points >= 30 * (int) reduced.size());
    CHECK (w.whole <= 0.03);
    CHECK (w.display <= displayLimitDb);
    CHECK (w.circuit <= (card.model == Model::mastering ? 0.05 : networkLimitDb));
}

TEST_CASE ("Models: Drive keeps the level", "[models][drive]")
{
    const auto card = GENERATE (from_range (cards()));
    INFO (info (card.model).name);
    CHECK (driveDeviationDb (modelFlat (card.model, card.alt), 48000.0) <= driveLevelLimitDb);
}

TEST_CASE ("Models: no audible aliasing, at any Drive", "[models][alias]")
{
    const auto card = GENERATE (from_range (cards()));
    // Flat, every gain up and every gain down: a boost behind the first clip is the hardest case.
    auto settings = modelGrid (card.model, card.alt, 0);
    settings.resize (3);
    settings.push_back ({ "working", modelWorking (card.model, card.alt) });
    auto top = modelFlat (card.model, card.alt);
    for (const auto c : { Control::lmFreq, Control::lmGain, Control::hmFreq, Control::hmGain, Control::highGain })
        top.positions[(size_t) c] = 1.0f;
    settings.push_back ({ "the upper bands at the top of their travel", top });

    std::vector<AliasCase> cases;
    for (const auto& [name, s] : settings)
        for (const auto drive : { 0.0f, 12.0f, 24.0f })
            for (const auto tone : { 3000.0, 7000.0, 15000.0 })
                cases.push_back ({ name, s, drive, tone });
    const auto worst = aliasDbc (cases, 2);
    for (size_t i = 0; i < cases.size(); ++i)
    {
        INFO (info (card.model).name << (card.alt ? " (Alt), " : ", ") << cases[i].name << ", Drive " << cases[i].driveDb << ", " << cases[i].toneHz << " Hz: " << worst[i] << " dBc");
        CHECK (worst[i] <= aliasLimitDbc);
    }
}

TEST_CASE ("Models: no control clicks, swept or jumped", "[models][automation]")
{
    const auto card = GENERATE (from_range (cards()));
    const auto base = modelWorking (card.model, card.alt);
    for (int i = 0; i < numControls; ++i)
    {
        const auto c = static_cast<Control> (i);
        if (! isActive (card.model, card.alt, c))
            continue;
        INFO (info (card.model).name << (card.alt ? " (Alt)" : "") << ", control " << i);
        CHECK (sweepCrestDb (base, c, 44100.0) <= clickLimitDb);
        CHECK (jumpCrestDb (base, c, 0.0f, 1.0f, 44100.0) <= clickLimitDb);
        CHECK (jumpCrestDb (base, c, 1.0f, 0.0f, 44100.0) <= clickLimitDb);
    }
}

TEST_CASE ("Models: presets, switches, Drive and Output change without a click", "[models][automation]")
{
    const auto card = GENERATE (from_range (cards()));
    INFO (info (card.model).name << (card.alt ? " (Alt)" : ""));
    const auto base = modelWorking (card.model, card.alt);
    auto knobs = randomJumpPairs ({ "", base }, 40), presets = presetJumpPairs (card.alt, 40);
    for (auto* pairs : { &knobs, &presets })
        for (auto& [a, b] : *pairs)
            for (auto* s : { &a, &b })
            {
                s->model = card.model;
                s->alt = s->alt && info (card.model).alt.active;
            }
    CHECK (jumpPairsCrestDb (knobs, 44100.0, 2, true).first <= clickLimitDb);
    CHECK (jumpPairsCrestDb (presets, 44100.0, 2, true).first <= clickLimitDb);
    CHECK (togglePairsCrestDb (presets, 44100.0, 0.05, 2, true).first <= clickLimitDb);
    CHECK (driveJumpCrestDb (base, 44100.0) <= clickLimitDb);
    CHECK (outputJumpCrestDb (base, 44100.0) <= clickLimitDb);

    const std::pair<const char*, void (*) (dsp::ChainSettings&)> steps[] {
        { "EQ In", [] (dsp::ChainSettings& s) { s.eqIn = false; } },
        { "Mid", [] (dsp::ChainSettings& s) { s.stereo = StereoMode::mid; } },
        { "Side", [] (dsp::ChainSettings& s) { s.stereo = StereoMode::side; } },
        { "Alt", [] (dsp::ChainSettings& s) { s.alt = info (s.model).alt.active != s.alt; } },
        { "high-pass Off", [] (dsp::ChainSettings& s) { s.positions[(size_t) Control::hpfFreq] = 0.0f; } },
        { "low-pass Off", [] (dsp::ChainSettings& s) { s.positions[(size_t) Control::lpfFreq] = 1.0f; } },
    };
    for (const auto& [name, change] : steps)
    {
        INFO (name);
        CHECK (automationCrestDb (
                   [&, apply = change] (size_t pos)
                   {
                       auto s = base;
                       if (pos >= 22050)
                           apply (s);
                       return s;
                   },
                   44100.0, 1.0)
               <= clickLimitDb);
    }
}

TEST_CASE ("Models: a frequency stands where its legend says, a gain reaches its own", "[models][legend]")
{
    const auto card = GENERATE (from_range (cards()));
    dsp::EqChain chain;
    chain.prepare (96000.0, 512, 2, modelFlat (card.model, card.alt));
    // Tight adds the band-pass to every setting; its bands are the ones without it.
    if (card.model == Model::proportional && card.alt)
        return;

    struct Extreme
    {
        double hz = 0.0, db = 0.0;
    };
    const auto extreme = [&] (const dsp::ChainSettings& s)
    {
        chain.rebuild (s);
        Extreme e;
        for (double hz = 20.0; hz < 40000.0; hz *= 1.005)
            if (const auto db = toDb (std::abs (chain.model (card.model).networkResponse (hz))); std::abs (db) > std::abs (e.db))
                e = { hz, db };
        return e;
    };

    for (const auto& [frequency, gain] : { std::pair { Control::lmFreq, Control::lmGain }, std::pair { Control::hmFreq, Control::hmGain } })
    {
        const auto& f = controlInfo (card.model, card.alt, frequency);
        const auto& g = controlInfo (card.model, card.alt, gain);
        if (! isActive (card.model, card.alt, frequency))
            continue;
        const auto stops = numPositions (f) > 1 ? numPositions (f) : 5;
        for (int k = 0; k < stops; ++k)
        {
            auto s = modelFlat (card.model, card.alt);
            s.positions[(size_t) gain] = 1.0f;
            s.positions[(size_t) frequency] = (float) k / (float) (stops - 1);
            const auto legend = (double) map (f, s.positions[(size_t) frequency]).value;
            const auto e = extreme (s);
            INFO (info (card.model).name << ", control " << (int) frequency << " at " << legend << " Hz: " << e.db << " dB at " << e.hz << " Hz");
            // The Inductor's 4.8 kHz tank resonates at 5.2 kHz, and so does the original's (its NOTES.md).
            CHECK (std::abs (std::log2 (e.hz / legend)) < 0.12);
            // Dials marked 0 ... 10 have no dB of their own.
            if (g.flat > 0.0f)
                CHECK (std::abs (e.db - (double) map (g, 1.0f).value) < 0.3);
        }
        if (g.kind == Kind::stepped)
            for (size_t k = 0; k < g.detents.size(); ++k)
            {
                auto s = modelFlat (card.model, card.alt);
                s.positions[(size_t) gain] = (float) k / (float) (g.detents.size() - 1);
                const auto e = extreme (s);
                INFO (info (card.model).name << ", control " << (int) gain << " at " << g.detents[k] << " dB: " << e.db << " dB");
                CHECK (std::abs (e.db - (double) g.detents[k]) < 0.2);
            }
    }
}

TEST_CASE ("Models: one bad sample neither crashes nor stays", "[models][robustness]")
{
    const auto model = GENERATE (range (0, numModels));
    const auto fs = GENERATE (8000.0, 44100.0, 192000.0);
    const auto bad = GENERATE (std::numeric_limits<float>::quiet_NaN(), -std::numeric_limits<float>::infinity(), 3.0e38f);
    auto s = modelGrid (static_cast<Model> (model), false, 0)[1].settings;
    s.driveDb = 24.0f;
    dsp::EqChain chain, clean;
    chain.prepare (fs, 512, 2, s);
    clean.prepare (fs, 512, 2, s);
    auto x = sine (200.0, fs, 0.6, 0.1);
    const auto reference = render (clean, s, x);
    x.left[x.size() / 3] = x.right[x.size() / 3] = bad;
    const auto y = render (chain, s, std::move (x));
    INFO (modelInfos()[(size_t) model].name << " at " << fs << " Hz, sample " << bad);
    CHECK (std::all_of (y.left.begin(), y.left.end(), [] (float v) { return std::abs (v) < 100.0f; }));
    auto left = 0.0f;
    for (size_t i = y.size() - y.size() / 20; i < y.size(); ++i)
        left = std::max (left, std::abs (y.left[i] - reference.left[i]));
    // What is left is the iron's remanence.
    CHECK (left < 0.05f);
}

TEST_CASE ("Models: distortion stays within the published figures", "[models][thd]")
{
    // 0 dBFS is +18 dBu peak; the sources' levels as sines (each model's NOTES.md, "Measured").
    auto thd = [] (Model m, double hz, double dbu) { return thdDb (modelFlat (m, false), hz, dbu - 18.0, 0.0f); };
    CHECK (thd (Model::mastering, 1000.0, 4.0) < -100.0);
    CHECK (thd (Model::mastering, 1000.0, 18.0) < -100.0);
    // Each at the sheet's level and at the bottom of its band, where the iron works hardest.
    CHECK (thd (Model::proportional, 30.0, 4.0) < toDb (0.0005));
    CHECK (thd (Model::proportional, 30.0, 18.0) < toDb (0.0007));
    CHECK (thd (Model::inductor, 50.0, 20.0) < toDb (0.0007));
    CHECK (thd (Model::inductor, 1000.0, 20.0) < toDb (0.0007));
    CHECK (thd (Model::passive, 1000.0, 10.0) < toDb (0.0015));
    CHECK (thd (Model::passive, 50.0, 10.0) < toDb (0.0015));

    // And the coloured ones are coloured: iron at the bottom.
    CHECK (thd (Model::inductor, 50.0, 18.0) > -70.0);
    CHECK (thd (Model::passive, 50.0, 18.0) > -70.0);

    // The valve amplifier ends where the sheet says, at +21 dBm: one percent, the usual reading, lies just above.
    CHECK (thd (Model::passive, 1000.0, 20.0) < toDb (0.003));
    CHECK (thd (Model::passive, 1000.0, 22.0) > toDb (0.01));
}

TEST_CASE ("Models: matched channels, silence, and the same render twice", "[models]")
{
    const auto card = GENERATE (from_range (cards()));
    INFO (info (card.model).name << (card.alt ? " (Alt)" : ""));
    auto s = modelWorking (card.model, card.alt);
    s.driveDb = 12.0f;
    s.tolerance = 0.0f;
    s.noise = 0.0f;

    auto run = [&] (const Stereo& in, int block = 512)
    {
        dsp::EqChain chain;
        chain.prepare (48000.0, 4096, 2, s);
        return render (chain, s, in, block);
    };
    auto linked = programme (48000.0, 0.5);
    linked.right = linked.left;
    const auto a = run (linked);
    CHECK (a.left == a.right);
    CHECK (a.left == run (linked).left);

    const auto silent = run (Stereo::silence (24000));
    CHECK (std::all_of (silent.left.begin(), silent.left.end(), [] (float v) { return v == 0.0f; }));

    s.tolerance = 1.0f;
    const auto spread = run (linked);
    CHECK_FALSE (spread.left == spread.right);
}

TEST_CASE ("Models: the output does not depend on the host's block sizes", "[models]")
{
    const auto card = GENERATE (from_range (cards()));
    const auto fs = GENERATE (44100.0, 48000.0, 96000.0);
    INFO (info (card.model).name << (card.alt ? " (Alt)" : "") << " at " << fs);
    auto s = modelWorking (card.model, card.alt);
    s.driveDb = 12.0f;
    s.noise = 0.5f;
    s.tolerance = 0.5f;
    // Gains (Inductor's coils follow its Low-Mid's) and a frequency move on the way, and the EQ goes out and in.
    auto moved = s, out = s;
    moved.positions[(size_t) Control::lowFreq] = 1.0f;
    moved.positions[(size_t) Control::lmGain] = 0.1f;
    moved.positions[(size_t) Control::hmGain] = 0.9f;
    out.eqIn = false;
    const std::vector<dsp::ChainSettings> parts { s, moved, out, s };
    constexpr size_t part = 4800;
    const auto in = programme (fs, 0.5);
    auto run = [&] (int block)
    {
        dsp::EqChain chain;
        chain.prepare (fs, 4096, 2, s);
        auto y = Stereo::silence (0);
        for (size_t k = 0; k < parts.size(); ++k)
        {
            const auto from = (std::ptrdiff_t) (k * part), to = from + (std::ptrdiff_t) part;
            const auto piece = render (chain, parts[k], Stereo { { in.left.begin() + from, in.left.begin() + to }, { in.right.begin() + from, in.right.begin() + to } }, block);
            y.left.insert (y.left.end(), piece.left.begin(), piece.left.end());
            y.right.insert (y.right.end(), piece.right.begin(), piece.right.end());
        }
        return y;
    };
    const auto reference = run (32);
    for (const auto block : { 1, 7, 333, 4096 })
    {
        INFO ("block " << block);
        const auto y = run (block);
        // The cascades choose their arithmetic once a call: a rare sample rounds the other way.
        auto worst = 0.0f;
        for (size_t i = 0; i < y.size(); ++i)
            worst = std::max ({ worst, std::abs (y.left[i] - reference.left[i]), std::abs (y.right[i] - reference.right[i]) });
        CHECK (worst <= 1.0e-6f);
    }
}

TEST_CASE ("Models: switching between any two is free of clicks", "[models][automation]")
{
    const auto from = GENERATE (range (0, numModels));
    const auto to = GENERATE (range (0, numModels));
    if (from == to)
        return;
    INFO (modelInfos()[(size_t) from].name << " to " << modelInfos()[(size_t) to].name);
    const auto a = modelWorking (static_cast<Model> (from), false), b = modelWorking (static_cast<Model> (to), false);
    CHECK (automationCrestDb ([&] (size_t pos) { return pos < 44100 ? a : b; }, 44100.0) <= clickLimitDb);
}
