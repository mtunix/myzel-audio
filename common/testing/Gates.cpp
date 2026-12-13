#include "common/testing/Gates.h"

#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <map>
#include <thread>

namespace myzel::testing::gates
{

using myzel::dsp::isExactly;

const char* verdictName (Verdict v)
{
    switch (v)
    {
        case Verdict::pass: return "pass";
        case Verdict::fail: return "FAIL";
        case Verdict::reported: return "reported";
        case Verdict::notGated: return "not gated";
    }
    return "?";
}

Row gated (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, double low, double high,
           const std::string& unit, const std::string& note)
{
    Row r { gate, group, item, measured, target, low, high, unit, Verdict::fail, note };
    if (! std::isnan (measured) && measured >= low && measured <= high)
        r.verdict = Verdict::pass;
    return r;
}

Row atMost (const std::string& gate, const std::string& group, const std::string& item, double measured, double limit, const std::string& unit,
            const std::string& note)
{
    return gated (gate, group, item, measured, limit, -std::numeric_limits<double>::infinity(), limit, unit, note);
}

Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, const std::string& unit,
              const std::string& note)
{
    return reported (gate, group, item, measured, std::numeric_limits<double>::quiet_NaN(), unit, note);
}

Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, const std::string& unit,
              const std::string& note)
{
    return { gate, group, item, measured, target, -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), unit,
             Verdict::reported, note };
}

Row notGated (const std::string& gate, const std::string& group, const std::string& item, const std::string& note)
{
    auto r = reported (gate, group, item, std::numeric_limits<double>::quiet_NaN(), "", note);
    r.verdict = Verdict::notGated;
    return r;
}

bool passed (const std::vector<Row>& rows)
{
    return std::none_of (rows.begin(), rows.end(), [] (const Row& r) { return r.verdict == Verdict::fail; });
}

std::string boundsText (const Row& r)
{
    const auto lowSet = std::isfinite (r.low), highSet = std::isfinite (r.high);
    if ((r.verdict != Verdict::pass && r.verdict != Verdict::fail) || (! lowSet && ! highSet))
        return "";
    if (lowSet && highSet)
        return isExactly (r.low, r.high) ? format ("= %.6g", r.low) : format ("[%.6g, %.6g]", r.low, r.high);
    return lowSet ? format (">= %.6g", r.low) : format ("<= %.6g", r.high);
}

std::string describe (const Row& r)
{
    auto text = format ("%s | %s | %s: %.6g %s", r.gate.c_str(), r.group.c_str(), r.item.c_str(), r.measured, r.unit.c_str());
    if (std::isfinite (r.target))
        text += format (" (target %.6g)", r.target);
    if (const auto b = boundsText (r); ! b.empty())
        text += " " + b;
    text += std::string (" ") + verdictName (r.verdict);
    if (! r.note.empty())
        text += "; " + r.note;
    return text;
}

const Row* worstRow (const std::vector<Row>& rows)
{
    const auto margin = [] (const Row& r)
    {
        if (std::isnan (r.measured))
            return -std::numeric_limits<double>::infinity();
        const auto lowSet = std::isfinite (r.low), highSet = std::isfinite (r.high);
        const auto distance = std::min (lowSet ? r.measured - r.low : std::numeric_limits<double>::infinity(),
                                        highSet ? r.high - r.measured : std::numeric_limits<double>::infinity());
        if (distance < 0.0)
            return distance / std::max ({ std::abs (r.low), std::abs (r.high), 1.0e-12 }) - 1.0;
        if (lowSet && highSet && r.high > r.low)
            return distance / (0.5 * (r.high - r.low));
        const auto limit = highSet ? r.high : r.low;
        if (isExactly (distance, 0.0) && (isExactly (limit, 0.0) || (lowSet && highSet)))
            return std::numeric_limits<double>::infinity();
        return r.unit.rfind ("dB", 0) == 0 ? distance : distance / std::max (std::abs (limit), 1.0e-12);
    };

    const Row* worst = nullptr;
    auto worstMargin = std::numeric_limits<double>::infinity();
    for (const auto& r : rows)
    {
        if (r.verdict != Verdict::pass && r.verdict != Verdict::fail)
            continue;
        const auto m = margin (r);
        if (worst == nullptr || m < worstMargin)
        {
            worst = &r;
            worstMargin = m;
        }
    }
    return worst;
}

std::string format (const char* text, ...)
{
    char buffer[1024];
    va_list args;
    va_start (args, text);
    std::vsnprintf (buffer, sizeof (buffer), text, args);
    va_end (args);
    return buffer;
}

std::vector<Row> runJobs (const std::vector<Job>& jobs, int threads)
{
    std::vector<std::vector<Row>> results (jobs.size());
    std::atomic<size_t> next { 0 };
    const auto work = [&]
    {
        for (auto i = next++; i < jobs.size(); i = next++)
        {
            try
            {
                results[i] = jobs[i]();
            }
            catch (const std::exception& e)
            {
                results[i] = { gated ("error", "error", e.what(), std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0, 0.0, "") };
            }
        }
    };

    std::vector<std::thread> pool;
    for (int t = 1; t < std::min<int> (threads, (int) jobs.size()); ++t)
        pool.emplace_back (work);
    work();
    for (auto& t : pool)
        t.join();

    std::vector<Row> rows;
    for (auto& r : results)
        rows.insert (rows.end(), std::make_move_iterator (r.begin()), std::make_move_iterator (r.end()));
    return rows;
}

double percentile (std::vector<double> v, double p)
{
    if (v.empty())
        return std::numeric_limits<double>::quiet_NaN();
    std::sort (v.begin(), v.end());
    const auto rank = std::clamp (p, 0.0, 100.0) / 100.0 * (double) (v.size() - 1);
    const auto lo = (size_t) std::floor (rank);
    const auto hi = std::min (lo + 1, v.size() - 1);
    return v[lo] + (rank - (double) lo) * (v[hi] - v[lo]);
}

double loadAverage()
{
#if defined(__unix__) || defined(__APPLE__)
    double load[1] {};
    if (getloadavg (load, 1) == 1)
        return load[0];
#endif
    return std::numeric_limits<double>::quiet_NaN();
}

//==============================================================================
namespace
{
    std::string number (double v, const std::string& unit)
    {
        if (std::isnan (v))
            return "n/a";
        if (std::isinf (v))
            return v > 0 ? "inf" : "-inf";
        if (v <= -399.0 && unit.rfind ("dB", 0) == 0)
            return "none";
        char text[32];
        std::snprintf (text, sizeof (text), std::abs (v) >= 1.0e5 || (! isExactly (v, 0.0) && std::abs (v) < 1.0e-3) ? "%.3g" : "%.4f", v);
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
            std::printf ("| %s | %s | %s %s | %s | %s | %s | %s |\n", clean (r.group).c_str(), clean (r.item).c_str(), number (r.measured, r.unit).c_str(),
                         r.unit.c_str(), number (r.target, r.unit).c_str(), boundsText (r).c_str(),
                         r.verdict == Verdict::fail ? "**FAIL**" : verdictName (r.verdict), clean (r.note).c_str());
        };

        for (const auto& g : order)
        {
            const auto& members = groups[g];
            const auto failing = std::count_if (members.begin(), members.end(), [] (const Row* r) { return r->verdict == Verdict::fail; });
            const auto gatedRows =
                std::count_if (members.begin(), members.end(), [] (const Row* r) { return r->verdict == Verdict::pass || r->verdict == Verdict::fail; });
            if (allRows || members.size() == 1 || gatedRows < (long) members.size())
            {
                // Reported rows beside gated ones: print them all.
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
                             clean (closest->item).c_str(), number (closest->measured, closest->unit).c_str(), closest->unit.c_str(),
                             number (closest->target, closest->unit).c_str(), boundsText (*closest).c_str(), clean (closest->note).c_str());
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

    void writeTsv (const std::string& path, const std::vector<std::pair<std::string, std::vector<Row>>>& results,
                   const std::vector<std::pair<std::string, std::string>>& columns)
    {
        FILE* f = path == "-" ? stdout : std::fopen (path.c_str(), "w");
        if (f == nullptr)
        {
            std::fprintf (stderr, "cannot write %s\n", path.c_str());
            return;
        }
        std::string head = "gate", context;
        for (const auto& [name, value] : columns)
        {
            head += "\t" + name;
            context += "\t" + clean (value);
        }
        std::fprintf (f, "%s\tgroup\titem\tmeasured\ttarget\tlow\thigh\tunit\tverdict\tnote\n", head.c_str());
        for (const auto& [gate, rows] : results)
            for (const auto& r : rows)
                std::fprintf (f, "%s%s\t%s\t%s\t%.9g\t%.9g\t%.9g\t%.9g\t%s\t%s\t%s\n", gate.c_str(), context.c_str(), clean (r.group).c_str(),
                              clean (r.item).c_str(), r.measured, r.target, r.low, r.high, r.unit.c_str(), verdictName (r.verdict), clean (r.note).c_str());
        if (f != stdout)
            std::fclose (f);
    }

    std::string summaryLine (const std::string& gate, const std::vector<Row>& rows, double seconds)
    {
        std::map<Verdict, int> counts;
        for (const auto& r : rows)
            ++counts[r.verdict];
        const auto verdict = passed (rows) ? "PASS" : "FAIL";
        const auto* worst = worstRow (rows);
        auto line = format ("%s: %s, %d pass, %d fail, %d reported, %d not gated (%.1f s)", gate.c_str(), verdict, counts[Verdict::pass],
                            counts[Verdict::fail], counts[Verdict::reported], counts[Verdict::notGated], seconds);
        if (worst != nullptr)
            line += format ("; worst: %s / %s: %s%s%s %s", worst->group.c_str(), worst->item.c_str(), number (worst->measured, worst->unit).c_str(),
                            worst->unit.empty() ? "" : " ", worst->unit.c_str(), boundsText (*worst).c_str());
        return line;
    }
}

int runMeasureTool (const MeasureTool& tool, int argc, char** argv)
{
    const auto usageError = [&] (const std::string& message)
    {
        std::fprintf (stderr, "%s\n\n%s", message.c_str(), tool.usage.c_str());
        return 2;
    };

    std::vector<std::string> gates;
    std::string tsv;
    auto allRows = false;

    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto missing = false;
        const std::function<std::string()> value = [&] () -> std::string
        {
            if (i + 1 >= argc || std::strncmp (argv[i + 1], "--", 2) == 0)
            {
                missing = true;
                return {};
            }
            return argv[++i];
        };

        try
        {
            if (a == "--help" || a == "-h")
            {
                std::fputs (tool.usage.c_str(), stdout);
                return 0;
            }
            if (a == "all")
                gates.insert (gates.end(), tool.all.begin(), tool.all.end());
            else if (std::find (tool.gates.begin(), tool.gates.end(), a) != tool.gates.end())
                gates.push_back (a);
            else if (a == "--tsv")
                tsv = value();
            else if (a == "--all-rows")
                allRows = true;
            else if (! tool.option (a, value))
                return usageError ("unknown argument " + a);
        }
        catch (const UsageError& e)
        {
            return usageError (missing ? "missing value for " + a : e.message);
        }

        if (missing)
            return usageError ("missing value for " + a);
    }
    if (gates.empty())
        return usageError ("no gate given");

    std::printf ("# %s\n\n%s\n", tool.name.c_str(), tool.header ? tool.header().c_str() : "");

    std::vector<std::pair<std::string, std::vector<Row>>> results;
    std::vector<std::string> summary;
    auto ok = true;
    for (const auto& gate : gates)
    {
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<Row> rows;
        try
        {
            rows = tool.run (gate);
        }
        catch (const std::exception& e)
        {
            std::fprintf (stderr, "%s: %s\n", gate.c_str(), e.what());
            return 2;
        }
        const auto seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        printTable (gate, rows, allRows);

        const auto line = summaryLine (gate, rows, seconds);
        std::printf ("\n%s\n", line.c_str());
        std::fflush (stdout);
        summary.push_back (line);
        ok = ok && passed (rows);
        results.emplace_back (gate, std::move (rows));
    }

    if (! tsv.empty())
        writeTsv (tsv, results, tool.tsvColumns ? tool.tsvColumns() : std::vector<std::pair<std::string, std::string>> {});

    std::printf ("\n## Summary\n\n");
    for (const auto& s : summary)
        std::printf ("- %s\n", s.c_str());
    std::printf ("\n%s\n", ok ? "Every gated row passes." : "Some gated rows FAIL.");
    return ok ? 0 : 1;
}

} // namespace myzel::testing::gates
