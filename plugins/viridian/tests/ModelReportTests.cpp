// Figures of every model through the real chain, printed: `ViridianTests "[.models]"`. The
// gates on them are ModelGateTests.cpp's.

#include "support/ModelGates.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

using namespace viridian;
using namespace viridian::gates;

namespace
{
    /** The models; one `VIRIDIAN_MODEL=<key>` narrows them. */
    std::vector<Model> chosen()
    {
        const auto* only = std::getenv ("VIRIDIAN_MODEL");
        std::vector<Model> models;
        for (const auto& i : modelInfos())
            if (only == nullptr || std::string (only) == i.key)
                models.push_back (i.model);
        return models;
    }

    std::vector<bool> altsOf (Model m) { return info (m).alt.active ? std::vector<bool> { false, true } : std::vector<bool> { false }; }
}

TEST_CASE ("Models: curves, per rate", "[.models][curves]")
{
    for (const auto m : chosen())
        for (const bool alt : altsOf (m))
            for (const auto fs : rates)
            {
                const auto w = modelCurves (m, alt, fs, modelGrid (m, alt, 6));
                std::printf ("%-12s%s %6.1f kHz: drawn %.3f dB (%s), circuit %.3f dB (%s)\n", info (m).key, alt ? " Alt" : "", fs / 1000.0,
                             w.display, w.displayAt.c_str(), w.circuit, w.circuitAt.c_str());
                std::fflush (stdout);
            }
}

TEST_CASE ("Models: THD over level, and Drive's level", "[.models][thd]")
{
    for (const auto m : chosen())
    {
        const auto flat = modelFlat (m, false);
        for (const auto hz : { 50.0, 1000.0, 10000.0 })
        {
            std::printf ("%-12s %6.0f Hz THD dB at", info (m).key, hz);
            for (const auto level : { -40.0, -20.0, -14.0, -6.0, 0.0 })
                std::printf ("  %.0f: %.1f", level, thdDb (flat, hz, level, 0.0f));
            std::printf ("  Drive 12: %.1f  24: %.1f\n", thdDb (flat, hz, -14.0, 12.0f), thdDb (flat, hz, -14.0, 24.0f));
        }
        std::printf ("%-12s Drive -12 ... +24 dB moves the level by %.3f dB\n", info (m).key, driveDeviationDb (flat, 48000.0));
        std::fflush (stdout);
    }
}

TEST_CASE ("Models: aliasing, Drive steps", "[.models][alias]")
{
    for (const auto m : chosen())
        for (const auto& [name, s] : { std::pair { "flat", modelFlat (m, false) }, std::pair { "working", modelWorking (m, false) } })
            for (const auto tone : { 1000.0, 7000.0, 15000.0 })
            {
                std::printf ("%-12s %-8s %6.0f Hz alias dBc:", info (m).key, name, tone);
                for (const auto drive : { -12.0f, 0.0f, 6.0f, 12.0f, 24.0f })
                    std::printf ("  %+.0f: %.1f", drive, worstAliasDbc (s, drive, 44100.0, tone));
                std::printf ("\n");
                std::fflush (stdout);
            }
}

TEST_CASE ("Models: knobs swept and jumped", "[.models][automation]")
{
    for (const auto m : chosen())
        for (const bool alt : altsOf (m))
            for (const auto fs : { 44100.0, 96000.0 })
                for (int i = 0; i < numControls; ++i)
                {
                    const auto c = static_cast<Control> (i);
                    if (! isActive (m, alt, c))
                        continue;
                    const auto base = modelWorking (m, alt);
                    std::printf ("%-12s%s %5.1f kHz control %2d: sweep %.1f dB, jumps %.1f %.1f dB\n", info (m).key, alt ? " Alt" : "", fs / 1000.0, i,
                                 sweepCrestDb (base, c, fs), jumpCrestDb (base, c, 0.0f, 1.0f, fs), jumpCrestDb (base, c, 1.0f, 0.0f, fs));
                    std::fflush (stdout);
                }
}

namespace
{
    /** CPU time (not wall clock: this machine may be busy) as a share of real time, the best of short runs. */
    double cpuTimePercent (const dsp::ChainSettings& base, bool moving)
    {
        constexpr int block = 512, blocks = 48;
        constexpr double fs = 48000.0;
        const auto input = cpuNoise (0.25f);
        const juce::ScopedNoDenormals noDenormals;
        dsp::EqChain chain;
        chain.prepare (fs, block, 2, base);
        std::vector<float> l (block), r (block);
        auto s = base;
        auto best = 1.0e9;
        for (int run = 0, b = 0; run < 8; ++run)
        {
            const auto start = std::clock();
            for (int i = 0; i < blocks; ++i, ++b)
            {
                if (moving)
                    for (const auto c : { Control::lowFreq, Control::lmFreq, Control::hmFreq, Control::highFreq })
                        s.positions[(size_t) c] = 0.5f + 0.4f * std::sin ((float) b * 0.02f);
                std::copy (input.left.begin(), input.left.end(), l.begin());
                std::copy (input.right.begin(), input.right.end(), r.begin());
                float* ptrs[] { l.data(), r.data() };
                chain.process (ptrs, 2, block, s);
            }
            const auto seconds = (double) (std::clock() - start) / CLOCKS_PER_SEC;
            best = std::min (best, 100.0 * seconds / (blocks * block / fs));
        }
        return best;
    }
}

TEST_CASE ("Models: CPU, 48 kHz stereo", "[.models][cpu]")
{
    for (const auto m : chosen())
        for (const bool alt : altsOf (m))
        {
            const auto flat = modelFlat (m, alt), working = modelWorking (m, alt);
            auto driven = working;
            driven.driveDb = 24.0f;
            auto spread = working;
            spread.tolerance = 0.3f;
            spread.noise = 0.2f;
            std::printf ("%-12s%s CPU %%: flat %.2f, working %.2f, moving %.2f, Tolerance and Noise %.2f, Drive +24 dB %.2f (budget %.1f)\n", info (m).key,
                         alt ? " Alt" : "", cpuTimePercent (flat, false), cpuTimePercent (working, false), cpuTimePercent (working, true),
                         cpuTimePercent (spread, false), cpuTimePercent (driven, false), info (m).cpuBudgetPercent);
            std::fflush (stdout);
        }
}
