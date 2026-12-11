// GalenaMeasure: renders signals through Galena's processor, its controls set through the
// parameters and the oversampling state as a host sets them, and measures the gates of PLAN.md
// (Measurement and quality gates) with the methods and limits of src/dsp/clip/NOTES.md. The
// measurements live in tests/support, shared with tests/GateTests.cpp; this prints them in full.
//
//     GalenaMeasure all --jobs 2                 every gate but perf, full grids
//     GalenaMeasure aliasing --rate 44100        one gate at one rate
//     GalenaMeasure determinism --update-golden  re-record the goldens (an intended sound change only)
//     GalenaMeasure listen --out DIR             the listening kit
//     GalenaMeasure finalstages-listen --out DIR #48's candidates for listening
//     GalenaMeasure --help                       every option

#include "FinalStages.h"
#include "support/MeasureKit.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>

using namespace galena;
using namespace galena::measure;

namespace
{
    constexpr auto usage = R"(GalenaMeasure GATE... [options]

Gates (PLAN.md, Measurement and quality gates; src/dsp/clip/NOTES.md, Gates)
  ceiling      no sample after the safety clip above the c it used, every mode x factor x filter x rate: sweeps,
               squares, impulse trains, white and low-passed noise, the corpus, an automated Ceiling
  residue      what the safety clip removes: its peak against 20 log10 (sum|h| - 1) of the factor's decimator (Warm: with
               the DC blocker), pre-clip peaks and RMS reported (the same renders as ceiling)
  aliasing     non-harmonic content of 1-15 kHz sines 12 dB over the Ceiling before the safety clip, at NOTES's limits per
               mode and factor; after it reported
  passband     idle: Off bit-identical to the input delayed by T (Hard, Soft, Smooth); oversampled within +-0.01 dB to
               20 kHz; Linear's phase a pure delay of T; Minimum's group delay at 100 Hz as tabled
  autogain     exactly -Ceiling dB to float precision; under an automated Ceiling the output at or under the 0 dBFS input
  delta        Output + Delta against the down-sampled linear part within -100 dB; Delta exactly 0 below the knee
  clicks       Ceiling sweeps, mode, factor, Live/Render, Filter, Bypass, Delta, Auto Gain: no step above -60 dB re the
               programme (Basalt's third difference, read against steady renders)
  latency      the reported latency is the table's and the measured delay of every factor; Live and Render alike
  determinism  the goldens (tests/golden) per mode at 4x Linear and 16x Minimum; bit-identity across block sizes
  perf         % of one core at 48 kHz against PLAN's budget (a failing row above load average 2 is void)
  selftest     every measurement on a known answer; ADAA1 and ADAA2 against an exact reference
  listen       the listening kit: the excerpts per mode at -3, -6, -12 dB and Delta, as WAV in --out
  finalstages  study (NOTES, Final stages against the safety clip): candidates for the stage after the down-sampler
               on sines and programme; finalstages.csv, finalstages_sines.csv (and, in full, finalstages_cpu.csv) in --out
  finalstages-listen
               #48's candidates (today's safety clip, the margins, the true-peak limiter) on the corpus, pink noise, a
               sweep and high tones, as WAV in --out, as rendered and RMS-matched, with a README; default 44.1 and 48 kHz,
               both filters, Hard and Warm, 16x (--rate, --filter, --mode, --factor narrow or widen it; --quick: 48 kHz)
  all          selftest, ceiling, residue, aliasing, passband, autogain, delta, clicks, latency, determinism

Options
  --quick            the reduced grids CI runs
  --jobs N           worker threads (default 2)
  --rate HZ          a rate (repeatable; default each gate's: 44.1, 48 and 96 kHz in full)
  --filter NAME      linear or minimum (repeatable; default both)
  --mode NAME        hard, soft, smooth, warm (repeatable; default all)
  --factor N         a factor index 0-5: Off, 2x, 4x, 8x, 16x, 32x (repeatable; default every one the rate allows)
  --corpus DIR       the excerpts (default plugins/galena/tests/corpus)
  --golden DIR       the goldens (default plugins/galena/tests/golden)
  --update-golden    determinism: re-record the goldens
  --out DIR          listen, finalstages, finalstages-listen: where to write the kit, the CSVs or the WAVs
  --cpu N            perf: pin the measuring thread to core N
  --tsv FILE         every row as TSV (- for stdout)
  --all-rows         print every row; by default a group whose rows all pass is one line
  --help

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error.
)";

    const std::vector<std::string> gateNames { "ceiling", "residue", "aliasing", "passband", "autogain", "delta", "clicks",
                                               "latency", "determinism", "perf", "selftest", "listen", "finalstages",
                                               "finalstages-listen" };

    std::vector<Row> run (const std::string& gate, const Options& o)
    {
        if (gate == "ceiling") return ceiling (o);
        if (gate == "residue") return residue (o);
        if (gate == "aliasing") return aliasing (o);
        if (gate == "passband") return passband (o);
        if (gate == "autogain") return autoGain (o);
        if (gate == "delta") return delta (o);
        if (gate == "clicks") return clicks (o);
        if (gate == "latency") return latency (o);
        if (gate == "determinism") return determinism (o);
        if (gate == "perf") return perf (o);
        if (gate == "listen") return listen (o);
        if (gate == "finalstages") return finalStages (o);
        if (gate == "finalstages-listen") return finalStagesListen (o);
        return selfTest (o);
    }

    std::string number (double v)
    {
        if (std::isnan (v))
            return "n/a";
        if (std::isinf (v))
            return v > 0 ? "inf" : "-inf";
        if (v <= -399.0)
            return "none";
        char text[32];
        std::snprintf (text, sizeof (text), std::abs (v) >= 1.0e5 || (std::abs (v) > 0.0 && std::abs (v) < 1.0e-3) ? "%.3g" : "%.4f", v);
        auto s = std::string (text);
        if (s.find ('.') != std::string::npos && s.find ('e') == std::string::npos)
        {
            while (s.back() == '0')
                s.pop_back();
            if (s.back() == '.')
                s.pop_back();
        }
        return s;
    }

    std::string clean (std::string s)
    {
        for (auto& c : s)
            if (c == '\t' || c == '\n' || c == '|')
                c = c == '|' ? '/' : ' ';
        return s;
    }

    void printTable (const std::string& gate, const std::vector<Row>& rows, bool allRows)
    {
        std::printf ("\n## %s\n\n| Group | Item | Measured | Target | Bounds | Verdict | Note |\n|---|---|---|---|---|---|---|\n", gate.c_str());
        std::vector<std::string> order;
        std::map<std::string, std::vector<const Row*>> groups;
        for (const auto& r : rows)
        {
            if (! groups.contains (r.group))
                order.push_back (r.group);
            groups[r.group].push_back (&r);
        }

        const auto line = [] (const Row& r)
        {
            std::printf ("| %s | %s | %s %s | %s | %s | %s | %s |\n", clean (r.group).c_str(), clean (r.item).c_str(), number (r.measured).c_str(),
                         r.unit.c_str(), number (r.target).c_str(), boundsText (r).c_str(), r.verdict == Verdict::fail ? "**FAIL**" : verdictName (r.verdict),
                         clean (r.note).c_str());
        };

        for (const auto& g : order)
        {
            const auto& members = groups[g];
            const auto failing = std::count_if (members.begin(), members.end(), [] (const Row* r) { return r->verdict == Verdict::fail; });
            const auto gatedRows = std::count_if (members.begin(), members.end(), [] (const Row* r) { return r->verdict == Verdict::pass || r->verdict == Verdict::fail; });
            if (allRows || members.size() == 1 || gatedRows < (long) members.size())
            {
                // Reported rows beside gated ones: print them all, but a passing gated group's rows only once.
                for (const auto* r : members)
                    line (*r);
                continue;
            }
            if (failing == 0)
            {
                std::vector<Row> copies;
                for (const auto* r : members)
                    copies.push_back (*r);
                const auto* closest = worstRow (copies);
                std::printf ("| %s | all %zu pass; closest to its bounds: %s | %s %s | %s | %s | pass | %s |\n", clean (g).c_str(), members.size(),
                             clean (closest->item).c_str(), number (closest->measured).c_str(), closest->unit.c_str(), number (closest->target).c_str(),
                             boundsText (*closest).c_str(), clean (closest->note).c_str());
                continue;
            }
            std::printf ("| %s | %ld of %zu fail: | | | | | |\n", clean (g).c_str(), (long) failing, members.size());
            auto shown = 0;
            for (const auto* r : members)
                if (r->verdict == Verdict::fail && shown++ < 25)
                    line (*r);
            if (shown > 25)
                std::printf ("| %s | ... %d more failing rows (--all-rows or --tsv) | | | | | |\n", clean (g).c_str(), shown - 25);
        }
    }

    void writeTsv (const std::string& path, const std::vector<std::pair<std::string, std::vector<Row>>>& results)
    {
        FILE* f = path == "-" ? stdout : std::fopen (path.c_str(), "w");
        if (f == nullptr)
        {
            std::fprintf (stderr, "cannot write %s\n", path.c_str());
            return;
        }
        std::fprintf (f, "gate\tgroup\titem\tmeasured\ttarget\tlow\thigh\tunit\tverdict\tnote\n");
        for (const auto& [gate, rows] : results)
            for (const auto& r : rows)
                std::fprintf (f, "%s\t%s\t%s\t%.9g\t%.9g\t%.9g\t%.9g\t%s\t%s\t%s\n", gate.c_str(), clean (r.group).c_str(), clean (r.item).c_str(), r.measured,
                              r.target, r.low, r.high, r.unit.c_str(), verdictName (r.verdict), clean (r.note).c_str());
        if (f != stdout)
            std::fclose (f);
    }

    int usageError (const std::string& message)
    {
        std::fprintf (stderr, "%s\n\n%s", message.c_str(), usage);
        return 2;
    }
}

int main (int argc, char** argv)
{
    // The processor's parameters and their attachments expect JUCE's message manager to exist.
    const juce::ScopedJuceInitialiser_GUI juce;

    Options o;
    std::vector<std::string> gates;
    std::string tsv;
    auto allRows = false;

    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto missing = false;
        const auto value = [&] () -> std::string
        {
            if (i + 1 >= argc || std::strncmp (argv[i + 1], "--", 2) == 0)
            {
                missing = true;
                return {};
            }
            return argv[++i];
        };

        if (a == "--help" || a == "-h")
        {
            std::fputs (usage, stdout);
            return 0;
        }
        if (a == "all")
            gates.insert (gates.end(), { "selftest", "ceiling", "residue", "aliasing", "passband", "autogain", "delta", "clicks", "latency", "determinism" });
        else if (std::find (gateNames.begin(), gateNames.end(), a) != gateNames.end())
            gates.push_back (a);
        else if (a == "--quick")
            o.quick = true;
        else if (a == "--jobs")
            o.jobs = std::max (1, std::atoi (value().c_str()));
        else if (a == "--rate")
        {
            const auto rate = std::atof (value().c_str());
            if (rate < 8000.0 || rate > 384000.0)
                return usageError ("rate out of range");
            o.rates.push_back (rate);
        }
        else if (a == "--filter")
        {
            const auto v = value();
            if (v != "linear" && v != "minimum")
                return usageError ("unknown filter " + v);
            o.filters.push_back (v == "linear" ? OversamplingFilter::linear : OversamplingFilter::minimum);
        }
        else if (a == "--mode")
        {
            const auto v = value();
            const std::vector<std::string> names { "hard", "soft", "smooth", "warm" };
            const auto it = std::find (names.begin(), names.end(), v);
            if (it == names.end())
                return usageError ("unknown mode " + v);
            o.modes.push_back (static_cast<Mode> (it - names.begin()));
        }
        else if (a == "--factor")
        {
            const auto v = std::atoi (value().c_str());
            if (v < 0 || v >= numOversamplingFactors)
                return usageError ("factor index out of range");
            o.factors.push_back (v);
        }
        else if (a == "--corpus")
            o.corpusDir = value();
        else if (a == "--golden")
            o.goldenDir = value();
        else if (a == "--update-golden")
            o.updateGolden = true;
        else if (a == "--out")
            o.outDir = value();
        else if (a == "--cpu")
            o.cpu = std::atoi (value().c_str());
        else if (a == "--tsv")
            tsv = value();
        else if (a == "--all-rows")
            allRows = true;
        else
            return usageError ("unknown argument " + a);

        if (missing)
            return usageError ("missing value for " + a);
    }
    if (gates.empty())
        return usageError ("no gate given");

    std::printf ("# GalenaMeasure\n\n%s, %d jobs, load average %.2f\n", o.quick ? "quick grids" : "full grids", o.jobs,
                 kit::loadAverage());

    std::vector<std::pair<std::string, std::vector<Row>>> results;
    std::vector<std::string> summary;
    auto ok = true;
    for (const auto& gate : gates)
    {
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<Row> rows;
        try
        {
            rows = run (gate, o);
        }
        catch (const std::exception& e)
        {
            std::fprintf (stderr, "%s: %s\n", gate.c_str(), e.what());
            return 2;
        }
        const auto seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        printTable (gate, rows, allRows);

        std::map<Verdict, int> counts;
        for (const auto& r : rows)
            ++counts[r.verdict];
        const auto good = passed (rows);
        const auto* worst = worstRow (rows);
        const auto line = worst == nullptr
                              ? gate + ": " + (good ? "PASS" : "FAIL") + kit::format (" (nothing gated; %d reported)", counts[Verdict::reported])
                              : kit::format ("%s: %s, %d pass, %d fail, %d void, %d reported (%.1f s); worst: %s / %s: %s %s (%s)", gate.c_str(),
                                             good ? "PASS" : "FAIL", counts[Verdict::pass], counts[Verdict::fail], counts[Verdict::voided],
                                             counts[Verdict::reported], seconds, worst->group.c_str(), worst->item.c_str(), number (worst->measured).c_str(),
                                             worst->unit.c_str(), boundsText (*worst).c_str());
        std::printf ("\n%s\n", line.c_str());
        std::fflush (stdout);
        summary.push_back (line);
        ok = ok && good;
        results.emplace_back (gate, std::move (rows));
    }

    if (! tsv.empty())
        writeTsv (tsv, results);

    std::printf ("\n## Summary\n\n");
    for (const auto& s : summary)
        std::printf ("- %s\n", s.c_str());
    std::printf ("\n%s\n", ok ? "Every gated row passes." : "Some gated rows FAIL.");
    return ok ? 0 : 1;
}
