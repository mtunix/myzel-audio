// ViridianMeasure: renders the Console through the real chain and measures the quality gates of
// PLAN.md (Measurement and quality gates); writes the curves that compare.py checks against
// ngspice. The gates live in tests/support/GateRows.h, shared with tests/GateTests.cpp; this
// prints them in full.
//
//     ViridianMeasure all --jobs 4                every gate but cpu and callback, full grids
//     ViridianMeasure all --quick                 the reduced grids
//     ViridianMeasure aliasing                    the aliasing grid, tone scan and input near Nyquist
//     ViridianMeasure curves --curves <file>      the Console's grid through the chain at 44.1 ... 192 kHz, as JSON lines
//     ViridianMeasure cpu callback                the timing gates, alone on a quiet machine
//     ViridianMeasure --help                      every option

#include "support/GateRows.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>

using namespace viridian;
using namespace viridian::gates;

namespace
{
    constexpr auto usage = R"(ViridianMeasure GATE... [options]

Gates (PLAN.md, Measurement and quality gates), the Console on both cards
  curves      display = audio within 0.05 dB and the netlists' H(s) within 0.1 dB, 20 Hz ... 20 kHz, every setting of
              both cards' grids at 44.1 ... 192 kHz (--quick: 18 of them)
  flat        Init against the netlists' own flat within 0.1 dB at every rate (Settled 12)
  drive       the small-signal level over Drive within 0.1 dB; Drive and Output jumping without a click
  thd         THD (H2 ... H9) at 50 Hz, 1 kHz, 10 kHz against level and Drive, reported
  aliasing    below -80 dBc: 7 kHz at every Drive, Init and every band at work; the full grid (14 170 renders), the tone
              scan (524) and input near Nyquist (390, re the input) (--quick: the 7 kHz rows)
  automation  every knob swept and jumped, knobs moved together from every base, random every-knob jumps, preset changes,
              A/B toggles, Alt, the switches and model changes: crest <= -60 dB (--quick: 44.1 kHz, three pairs)
  identity    Tolerance 0: L and R bit-identical; Noise 0: silence in, exact silence out
  cpu         % of one core at 48 kHz stereo against the budget and the ceiling (Settled 22, Provisional 10)
  callback    the longest callback around a change within three quarters of the period (Settled 19)
  all         curves, flat, drive, thd, aliasing, automation, identity

Options
  --quick            the reduced grids
  --jobs N           worker threads (default 2)
  --curves FILE      curves: run both cards' whole grids and their flat twins and write them as JSON lines for compare.py
  --tsv FILE         every row as TSV (- for stdout)
  --all-rows         print every row; by default a group whose rows all pass is one line
  --help

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error or a gate that throws.
)";

    struct Options
    {
        bool quick = false;
        int jobs = 2;
        std::string curvesPath;
    };

    struct GridResult
    {
        std::vector<NamedSettings> grid;
        std::vector<CurvesPerRate> curves;
        std::vector<size_t> flatOf;                                  // each setting's bandsFlat() twin in curves
    };

    /** Every setting of both cards' grids and their flat twins at every rate. */
    GridResult runGrid (int jobs)
    {
        GridResult r;
        for (const bool alt : { false, true })
            for (auto& s : consoleGrid (alt))
                r.grid.push_back (std::move (s));

        // The twins repeat (a twin keeps only the frequencies, Q and shapes): each runs once.
        std::vector<dsp::ChainSettings> settings;
        for (const auto& g : r.grid)
            settings.push_back (g.settings);
        for (const auto& g : r.grid)
        {
            const auto twin = bandsFlat (g.settings);
            auto same = [&] (const dsp::ChainSettings& s) { return s.alt == twin.alt && s.positions == twin.positions; };
            const auto it = std::find_if (settings.begin() + (long) r.grid.size(), settings.end(), same);
            r.flatOf.push_back ((size_t) std::distance (settings.begin(), it));
            if (it == settings.end())
                settings.push_back (twin);
        }
        r.curves = consoleCurves (settings, jobs);
        return r;
    }

    void writeComplex (std::ofstream& f, const char* key, const std::vector<Complex>& h)
    {
        f << '"' << key << "\": [";
        for (size_t k = 0; k < h.size(); ++k)
        {
            char buffer[64];
            std::snprintf (buffer, sizeof (buffer), "%s[%.17g, %.17g]", k == 0 ? "" : ", ", h[k].real(), h[k].imag());
            f << buffer;
        }
        f << ']';
    }

    std::string potsJson (const dsp::console::Pots& p)
    {
        char text[1024];
        std::snprintf (text, sizeof (text),
                       "{\"hpf_in\": %d, \"hpf_freq\": %.17g, \"lpf_in\": %d, \"lpf_freq\": %.17g, "
                       "\"hf_gain\": %.17g, \"hf_freq\": %.17g, \"hf_bell\": %d, "
                       "\"hmf_gain\": %.17g, \"hmf_freq\": %.17g, \"hmf_q\": %.17g, "
                       "\"lmf_gain\": %.17g, \"lmf_freq\": %.17g, \"lmf_q\": %.17g, "
                       "\"lf_gain\": %.17g, \"lf_freq\": %.17g, \"lf_bell\": %d}",
                       p.hpfIn ? 1 : 0, p.hpf, p.lpfIn ? 1 : 0, p.lpf, p.hf.gain, p.hf.freq, p.hf.bell ? 1 : 0, p.hmf.gain,
                       p.hmf.freq, p.hmf.q, p.lmf.gain, p.lmf.freq, p.lmf.q, p.lf.gain, p.lf.freq, p.lf.bell ? 1 : 0);
        return text;
    }

    /** One JSON object per line: the setting, the pots the networks ran, and the curves per rate. */
    bool writeCurves (const std::string& path, const GridResult& r)
    {
        std::ofstream f (path);
        if (! f)
            return false;
        const auto hz = curveHz();
        f << "{\"hz\": [";
        for (size_t k = 0; k < hz.size(); ++k)
        {
            char buffer[40];
            std::snprintf (buffer, sizeof (buffer), "%s%.17g", k == 0 ? "" : ", ", hz[k]);
            f << buffer;
        }
        f << "], \"rates\": [";
        for (size_t k = 0; k < std::size (rates); ++k)
            f << (k == 0 ? "" : ", ") << rates[k];
        f << "]}\n";

        for (size_t i = 0; i < r.grid.size(); ++i)
        {
            const auto& s = r.grid[i].settings;
            const auto pots = potsJson (r.curves[i][0].pots);
            const auto& flat = r.curves[r.flatOf[i]];
            const auto flatPots = potsJson (flat[0].pots);
            f << "{\"name\": \"" << r.grid[i].name << "\", \"card\": \"" << (s.alt ? "later" : "early") << "\", \"positions\": [";
            for (size_t c = 0; c < s.positions.size(); ++c)
                f << (c == 0 ? "" : ", ") << s.positions[c];
            f << "], \"acting_hz\": [";
            const auto eq = resolveEq (Model::console, s.alt, s.positions);
            bool first = true;
            for (const auto& [freq, gain] : { std::pair { Control::lowFreq, Control::lowGain }, std::pair { Control::lmFreq, Control::lmGain },
                                              std::pair { Control::hmFreq, Control::hmGain }, std::pair { Control::highFreq, Control::highGain },
                                              std::pair { Control::hpfFreq, Control::hpfFreq }, std::pair { Control::lpfFreq, Control::lpfFreq } })
            {
                const bool filter = freq == gain;
                if (filter ? eq[freq].off : std::abs (eq[gain].value) < 1.0e-6f)
                    continue;
                f << (first ? "" : ", ") << eq[freq].value;
                first = false;
            }
            f << "], \"pots\": " << pots << ", \"flat_pots\": " << flatPots << ", ";
            writeComplex (f, "analog", r.curves[i][0].analog);
            for (size_t k = 0; k < std::size (rates); ++k)
            {
                const auto rate = std::to_string ((int) rates[k]);
                f << ", ";
                writeComplex (f, ("measured_" + rate).c_str(), r.curves[i][k].measured);
                f << ", ";
                writeComplex (f, ("display_" + rate).c_str(), r.curves[i][k].display);
                f << ", ";
                writeComplex (f, ("flat_measured_" + rate).c_str(), flat[k].measured);
            }
            f << "}\n";
        }
        return (bool) f;
    }

    std::vector<Row> curves (const Options& o)
    {
        if (o.curvesPath.empty())
            return curveRows (o.quick, o.jobs);
        const auto grid = runGrid (o.jobs);
        if (! writeCurves (o.curvesPath, grid))
            throw std::runtime_error ("cannot write " + o.curvesPath);
        return curveRows (grid.grid, grid.curves);
    }

    std::vector<Row> run (const std::string& gate, const Options& o)
    {
        if (gate == "curves") return curves (o);
        if (gate == "flat") return flatRows();
        if (gate == "drive") return driveRows (o.quick);
        if (gate == "thd") return thdRows();
        if (gate == "aliasing") return aliasRows (o.quick, o.jobs);
        if (gate == "automation") return automationRows (o.quick, o.jobs);
        if (gate == "identity") return identityRows();
        if (gate == "cpu")
        {
            auto rows = cpuRows (false);
            for (auto& r : cpuRows (true))
                rows.push_back (std::move (r));
            return rows;
        }
        return callbackRows();
    }
} // namespace

int main (int argc, char** argv)
{
    Options o;
    kit::MeasureTool tool;
    tool.name = "ViridianMeasure";
    tool.usage = usage;
    tool.gates = { "curves", "flat", "drive", "thd", "aliasing", "automation", "identity", "cpu", "callback" };
    tool.all = { "curves", "flat", "drive", "thd", "aliasing", "automation", "identity" };
    tool.run = [&] (const std::string& gate) { return run (gate, o); };
    tool.option = [&] (const std::string& a, const std::function<std::string()>& value)
    {
        if (a == "--quick")
            o.quick = true;
        else if (a == "--jobs")
            o.jobs = std::max (1, std::atoi (value().c_str()));
        else if (a == "--curves")
            o.curvesPath = value();
        else
            return false;
        return true;
    };
    tool.header = [&]
    {
        std::string placeholders;
        dsp::EqChain chain;
        for (const auto& m : modelInfos())
            if (chain.model (m.model).isPlaceholder())
                placeholders += std::string (placeholders.empty() ? "; not built yet (a placeholder that passes the signal flat): " : ", ") + m.name;
        return kit::format ("%s, %d jobs, load average %.2f%s", o.quick ? "quick grids" : "full grids", o.jobs, kit::loadAverage(), placeholders.c_str());
    };
    return kit::runMeasureTool (tool, argc, argv);
}
