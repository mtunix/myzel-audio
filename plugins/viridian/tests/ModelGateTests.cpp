// The gates every model must hold whatever its circuit, on Mastering, Proportional, Inductor and
// Passive through the real chain (the Console's own, larger grids are GateTests.cpp's). Figures of
// all five: ModelReportTests.cpp.

#include "support/ModelGates.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <cmath>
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
                                 << w.circuit << " dB (" << w.circuitAt << ")");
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
    const auto model = GENERATE (from_range (std::vector<Model> (std::begin (newer), std::end (newer))));
    const auto tone = GENERATE (7000.0, 15000.0);
    for (const auto& [name, s] : { std::pair { "flat", modelFlat (model, false) }, std::pair { "working", modelWorking (model, false) } })
        for (const auto drive : { 0.0f, 12.0f, 24.0f })
        {
            const auto worst = worstAliasDbc (s, drive, 44100.0, tone);
            INFO (info (model).name << ", " << name << ", Drive " << drive << ", " << tone << " Hz: " << worst << " dBc");
            CHECK (worst <= aliasLimitDbc);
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

TEST_CASE ("Models: distortion stays within the published figures", "[models][thd]")
{
    // 0 dBFS is +18 dBu peak; the sources' levels as sines (each model's NOTES.md, "Measured").
    auto thd = [] (Model m, double hz, double dbu) { return thdDb (modelFlat (m, false), hz, dbu - 18.0, 0.0f); };
    CHECK (thd (Model::mastering, 1000.0, 4.0) < -100.0);
    CHECK (thd (Model::mastering, 1000.0, 18.0) < -100.0);
    CHECK (thd (Model::proportional, 1000.0, 4.0) < toDb (0.0005));
    CHECK (thd (Model::proportional, 50.0, 18.0) < toDb (0.0007));
    CHECK (thd (Model::inductor, 1000.0, 18.0) < toDb (0.0007));
    CHECK (thd (Model::passive, 1000.0, 10.0) < toDb (0.0015));
    CHECK (thd (Model::passive, 50.0, 10.0) < toDb (0.0015));

    // And the coloured ones are coloured: iron at the bottom.
    CHECK (thd (Model::inductor, 50.0, 18.0) > -70.0);
    CHECK (thd (Model::passive, 50.0, 18.0) > -70.0);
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
    INFO (info (card.model).name << (card.alt ? " (Alt)" : ""));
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
    const auto in = programme (48000.0, 0.4);
    auto run = [&] (int block)
    {
        dsp::EqChain chain;
        chain.prepare (48000.0, 4096, 2, s);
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
        CHECK ((y.left == reference.left));
        CHECK ((y.right == reference.right));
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
