// Gates 2 and 3, the player's rows (NOTES.md, Gates): steady sines through every tier, the worst spur
// at or below b and the fundamental's gain. The default run is a reduced grid (48 kHz host, 8 sines,
// six transpositions); "[.slow]" runs the full grid of the NOTES (three host rates, 25 sines, ten
// transpositions and the rows just above rx) and prints it.

#include "PlayerHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>

using namespace agate;
using namespace agate::testing;

namespace
{
    constexpr std::int64_t spurSamples = 32768;

    /** Gate 2's threshold for a tier at a ratio and host rate (NOTES.md, Gate 2 thresholds); +1 means reported only. */
    double spurLimit (Tier tier, double ratio, double hostRate)
    {
        const bool above = ratio > player::switchRatioFor (hostRate) * (1.0 + 1.0e-12);
        if (tier == Tier::draft)
            return above ? 1.0 : -20.0;
        if (! above)
            return -125.0;
        if (tier == Tier::standard)
            return hostRate < 46000.0 ? -48.0 : hostRate < 80000.0 ? -40.0 : -68.0;
        return tier == Tier::high ? -120.0 : -125.0;
    }

    struct Row
    {
        double worst = -400.0, worstHz = 0.0, worstRatio = 0.0;
        double limit = 1.0;
    };

    struct GateTwo
    {
        // [host][tier][class]: class 0 r ≤ rx (r ≠ 1), 1 r = 1 fractional, 2 r > rx
        std::map<std::string, Row> rows;
        int failures = 0;

        void add (double host, Tier tier, double fileRate, double semitones, double ratio, double fIn, double spur)
        {
            const bool unity = std::abs (ratio - 1.0) < 1.0e-12;
            const auto rx = player::switchRatioFor (host);
            const int cls = unity ? 1 : ratio <= rx * (1.0 + 1.0e-12) ? 0 : 2;
            char key[64];
            std::snprintf (key, sizeof key, "%06.0f %d %d", host, (int) tier, cls);
            auto& row = rows[key];
            row.limit = unity ? (tier == Tier::draft ? -20.0 : -125.0) : spurLimit (tier, ratio, host);
            if (spur > row.worst)
            {
                row.worst = spur;
                row.worstHz = fIn;
                row.worstRatio = ratio;
            }
            if (spur > row.limit)
            {
                ++failures;
                UNSCOPED_INFO ("spur " << spur << " dB > " << row.limit << ": host " << host << ", " << tierName (tier) << ", file " << fileRate
                                       << ", " << semitones << " st (r " << ratio << "), sine " << fIn << " Hz");
            }
        }

        void print() const
        {
            static const char* classes[] { "r <= rx", "r = 1, fractional", "rx < r <= 8" };
            std::printf ("\nGate 2, worst spur (dB re 0.5) per host, tier and ratio class:\n");
            for (const auto& [key, row] : rows)
            {
                double host = 0;
                int tier = 0, cls = 0;
                std::sscanf (key.c_str(), "%lf %d %d", &host, &tier, &cls);
                std::printf ("  host %5.1f kHz %-8s %-18s %7.1f dB (limit %s; worst at r %.4f, sine %.0f Hz)\n", host / 1000.0,
                             tierName ((Tier) tier), classes[cls], row.worst,
                             row.limit > 0.0 ? "reported" : std::to_string ((int) row.limit).c_str(), row.worstRatio, row.worstHz);
            }
        }
    };

    void runGateTwo (const std::vector<double>& hosts, const std::vector<int>& steps, int logSines, bool extraRows)
    {
        GateTwo gate;
        for (const auto host : hosts)
        {
            const auto& k = kernelsFor (host);
            for (const auto tier : allTiers)
            {
                for (const auto fileRate : { 44100.0, 48000.0, 96000.0 })
                    for (const auto st : gateTwoTranspositions (fileRate, host, steps))
                    {
                        const bool unity = juce::exactlyEqual (st, 0.0) && juce::exactlyEqual (fileRate, host);
                        for (const auto f : gateTwoSines (fileRate, logSines))
                        {
                            const auto r = renderSine (k, tier, fileRate, f, st, unity ? 0.25 : 0.37, spurSamples);
                            gate.add (host, tier, fileRate, st, r.ratio, f, worstSpur (r.y, host, r.fOut));
                        }
                    }

                // r = 1.02 and 1.09, file rate = host rate, at the hosts where they sit near rx.
                if (extraRows && host < 50000.0)
                    for (const double ratio : { 1.02, 1.09 })
                        for (const auto f : gateTwoSines (host, logSines))
                        {
                            const auto r = renderSine (k, tier, host, f, 12.0 * std::log2 (ratio), 0.37, spurSamples);
                            gate.add (host, tier, host, 12.0 * std::log2 (ratio), r.ratio, f, worstSpur (r.y, host, r.fOut));
                        }
            }
        }
        gate.print();
        CHECK (gate.failures == 0);
    }

    void runGateThree (const std::vector<double>& hosts, int sines)
    {
        std::printf ("\nGate 3, the fundamental's gain to b (dB), files at 44.1, 48, 96 kHz, 0 and -12 st, start fractions 0.25 and 0.5:\n");
        for (const auto host : hosts)
        {
            const auto& k = kernelsFor (host);
            const auto b = bandEdge (host);
            for (const auto tier : allTiers)
            {
                double lo = 0.0, hi = -1.0;
                for (const auto fileRate : { 44100.0, 48000.0, 96000.0 })
                    for (const double st : { 0.0, -12.0 })
                        for (const double fraction : { 0.25, 0.5 })
                        {
                            const auto top = std::min (0.45 * fileRate, b * std::pow (2.0, -st / 12.0));
                            for (int i = 0; i < sines; ++i)
                            {
                                const auto f = 20.0 * std::pow (top / 20.0, (double) i / (sines - 1));
                                const auto r = renderSine (k, tier, fileRate, f, st, fraction, 8192);
                                const auto g = fundamentalGain (r.y, host, r.fOut, r.settle);
                                lo = std::min (lo, g);
                                hi = std::max (hi, g);
                            }
                        }

                std::printf ("  host %5.1f kHz %-8s %+.5f … %+.5f dB\n", host / 1000.0, tierName (tier), lo, hi);
                INFO ("host " << host << ", " << tierName (tier) << ": " << lo << " … " << hi << " dB");
                if (tier == Tier::draft)
                {
                    CHECK (lo >= -3.0);
                }
                else
                {
                    const double limit = tier == Tier::standard ? 0.05 : 0.001;
                    CHECK (lo >= -limit);
                    CHECK (hi <= limit);
                }
            }
        }
    }
}

TEST_CASE ("Gate 2: worst spur per tier, reduced grid at 48 kHz", "[alias]")
{
    runGateTwo ({ 48000.0 }, { -12, 0, 1, 7, 24, 36 }, 7, false);
}

TEST_CASE ("Gate 2: the rows just above rx at 44.1 and 48 kHz, reduced", "[alias]")
{
    GateTwo gate;
    for (const auto host : { 44100.0, 48000.0 })
        for (const auto tier : { Tier::standard, Tier::high, Tier::render })
            for (const double ratio : { 1.02, 1.09 })
                for (const auto f : gateTwoSines (host, 7))
                {
                    const auto r = renderSine (kernelsFor (host), tier, host, f, 12.0 * std::log2 (ratio), 0.37, spurSamples);
                    gate.add (host, tier, host, 12.0 * std::log2 (ratio), r.ratio, f, worstSpur (r.y, host, r.fOut));
                }
    gate.print();
    CHECK (gate.failures == 0);
}

TEST_CASE ("Gate 3: pass band per tier, reduced grid at 48 kHz", "[passband]")
{
    runGateThree ({ 48000.0 }, 8);
}

TEST_CASE ("Gate 2: worst spur per tier, the full grid", "[.slow][alias-full]")
{
    runGateTwo ({ 44100.0, 48000.0, 96000.0 }, { -24, -12, -1, 0, 1, 4, 7, 12, 24, 36 }, 24, true);
}

TEST_CASE ("Gate 3: pass band per tier, the full grid", "[.slow][passband-full]")
{
    runGateThree ({ 44100.0, 48000.0, 96000.0 }, 60);
}
