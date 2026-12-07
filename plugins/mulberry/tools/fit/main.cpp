// MulberryFit: fits the Drive stage's simplified circuits to Umber's and calibrates their make-up
// (PLAN.md, Drive stage; src/dsp/drive/NOTES.md). Pure DSP, no JUCE.
//
//     MulberryFit fit <DriveTables.h> [c]     fit the three circuits (or c alone), calibrate the make-up, write the tables
//     MulberryFit calibrate <DriveTables.h>   keep the built-in fits, recalibrate the make-up only
//     MulberryFit report                      the fit gates against the references (built-in tables)
//
// Three threads at most (one per circuit).

#include "ReferenceCircuits.h"
#include "common/dsp/Loudness.h"
#include "dsp/drive/DriveStage.h"
#include "support/EchoAnalysis.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <numbers>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace mulberry;
using namespace mulberry::dsp::drive;

namespace
{

constexpr double pi = std::numbers::pi;
constexpr double fitRate = 192000.0;
constexpr double hostRate = 48000.0;

double toDb (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-30)); }
double fromDb (double db) { return std::pow (10.0, db / 20.0); }

using Processor = std::function<void (std::vector<double>&)>;

Processor referenceProcessor (Circuit c)
{
    return [c] (std::vector<double>& x)
    {
        auto r = fit::makeReference (c);
        r->prepare (fitRate);
        for (auto& v : x)
            v = r->process (v);
    };
}

Processor continuousProcessor (const FitParams& p)
{
    return [p] (std::vector<double>& x)
    {
        ContinuousModel m;
        m.prepare (fitRate, p);
        for (auto& v : x)
            v = m.process (v);
    };
}

//==============================================================================
struct Tone
{
    double gainDb = 0, h2 = -200, h3 = -200, thd = -200;    // h2, h3, thd in dB re the fundamental
};

std::array<double, 11> harmonics (const std::vector<double>& y, size_t start, size_t length, double freq, double rate)
{
    std::array<double, 11> h {};
    for (int k = 1; k <= 10; ++k)
    {
        if (freq * k > 0.45 * rate)
            break;
        double c = 0.0, s = 0.0;
        const auto w = 2.0 * pi * freq * k / rate;
        for (size_t i = 0; i < length; ++i)
        {
            c += y[start + i] * std::cos (w * (double) (start + i));
            s += y[start + i] * std::sin (w * (double) (start + i));
        }
        h[(size_t) k] = 2.0 * std::sqrt (c * c + s * s) / (double) length;
    }
    return h;
}

Tone measureTone (const Processor& proc, double freq, double levelDb)
{
    const auto a = fromDb (levelDb);
    const auto settle = (size_t) (0.5 * fitRate);
    const auto window = (size_t) std::round (std::max (4.0, std::round (0.1 * freq)) * fitRate / freq);
    std::vector<double> x (settle + window);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = a * std::min (1.0, (double) i / (0.005 * fitRate)) * std::sin (2.0 * pi * freq * (double) i / fitRate);
    proc (x);
    const auto h = harmonics (x, settle, window, freq, fitRate);
    Tone t;
    t.gainDb = toDb (h[1] / a);
    t.h2 = toDb (h[2] / h[1]);
    t.h3 = toDb (h[3] / h[1]);
    double sum = 0.0;
    for (size_t k = 2; k <= 10; ++k)
        sum += h[k] * h[k];
    t.thd = toDb (std::sqrt (sum) / h[1]);
    return t;
}

/** A 1 kHz burst at +18 dBFS (300 ms), then a -12 dBFS probe: the level over the burst and the probe's recovery. */
std::vector<double> measureDynamics (const Processor& proc)
{
    const auto f = 1000.0;
    const auto burst = (size_t) (0.3 * fitRate), total = (size_t) (1.5 * fitRate);
    std::vector<double> x (total);
    for (size_t i = 0; i < total; ++i)
    {
        const auto a = i < burst ? fromDb (18.0) * std::min (1.0, (double) i / (0.002 * fitRate)) : fromDb (-12.0);
        x[i] = a * std::sin (2.0 * pi * f * (double) i / fitRate);
    }
    proc (x);
    const auto cycle = (size_t) (fitRate / f);
    const auto levelAt = [&] (double seconds)
    {
        return toDb (harmonics (x, (size_t) (seconds * fitRate) / cycle * cycle, 2 * cycle, f, fitRate)[1]);
    };
    const auto first = levelAt (0.004), settled = levelAt (1.45);
    std::vector<double> out;
    for (auto t : { 0.020, 0.100, 0.280 })
        out.push_back (levelAt (t) - first);
    for (auto t : { 0.020, 0.100, 0.300, 0.600 })
        out.push_back (levelAt (0.3 + t) - settled);
    return out;
}

const std::vector<double> levels { -24, -18, -12, -6, 0, 6, 12, 18, 24, 30, 36 };
const std::vector<double> freqs { 40, 100, 1000, 5000 };
const std::vector<double> loudnessDrives { -6, 0, 6, 12, 18, 24, 30, 36 };

bool gated (double freq, double level) { return freq >= 100.0 && (std::abs (level + 12.0) < 0.5 || std::abs (level) < 0.5 || std::abs (level - 12.0) < 0.5); }

std::vector<double> measureLoudness (const Processor& proc)
{
    static const auto noise = [] { auto p = analysis::pinkProgramme (fitRate, 1.0); return std::vector<double> (p.left.begin(), p.left.end()); }();
    const auto skip = (size_t) (0.25 * fitRate);
    const auto rmsDb = [skip] (const std::vector<double>& x)
    {
        double s = 0.0;
        for (size_t i = skip; i < x.size(); ++i)
            s += x[i] * x[i];
        return 10.0 * std::log10 (s / (double) (x.size() - skip) + 1.0e-30);
    };
    std::vector<double> out;
    for (auto d : loudnessDrives)
    {
        auto x = noise;
        for (auto& v : x)
            v *= fromDb (d);
        const auto in = rmsDb (x);
        proc (x);
        out.push_back (rmsDb (x) - in);
    }
    return out;
}

struct Profile
{
    std::vector<Tone> tones;            // freqs x levels
    std::vector<double> dynamics, loudness;
};

Profile measureProfile (const Processor& proc, bool dynamics)
{
    Profile p;
    for (auto f : freqs)
        for (auto l : levels)
            p.tones.push_back (measureTone (proc, f, l));
    if (dynamics)
        p.dynamics = measureDynamics (proc);
    p.loudness = measureLoudness (proc);
    return p;
}

/** Squared errors over each gate's tolerance; the gate points count four times. */
double profileError (const Profile& ref, const Profile& fit)
{
    const auto term = [] (double d, double tol) { return std::min (100.0, (d / tol) * (d / tol)); };
    double e = 0.0;
    for (size_t fi = 0; fi < freqs.size(); ++fi)
        for (size_t li = 0; li < levels.size(); ++li)
        {
            const auto& r = ref.tones[fi * levels.size() + li];
            const auto& f = fit.tones[fi * levels.size() + li];
            // 40 Hz is no gate point; Desk's second shelf is what follows it.
            const auto w = gated (freqs[fi], levels[li]) ? 4.0 : (freqs[fi] < 50.0 ? 0.5 : 1.0);
            e += w * term (f.gainDb - r.gainDb, 0.5);
            if (r.thd > -80.0)
                e += w * term (f.thd - r.thd, 2.0);
            if (r.h2 > -60.0)
                e += 0.5 * w * term (f.h2 - r.h2, 3.0);
            if (r.h3 > -60.0)
                e += 0.5 * w * term (f.h3 - r.h3, 3.0);
        }
    for (size_t i = 0; i < ref.dynamics.size() && i < fit.dynamics.size(); ++i)
        e += 3.0 * term (fit.dynamics[i] - ref.dynamics[i], 0.5);
    // The curve's shape: the stage leaves the circuit's linear response out on purpose.
    for (size_t i = 1; i < ref.loudness.size() && i < fit.loudness.size(); ++i)
        e += 5.0 * term ((fit.loudness[i] - fit.loudness[0]) - (ref.loudness[i] - ref.loudness[0]), 0.5);
    return e;
}

//==============================================================================
bool isDynamic (Circuit c) { return c != Circuit::desk; }

/** Which parts of the model a circuit's fit uses. */
struct Layout
{
    bool dynamic = false, core = false;
};

Layout layoutFor (Circuit c) { return { isDynamic (c), c == Circuit::desk }; }

/** An unconstrained vector for Nelder-Mead and back. */
FitParams fromVector (const std::vector<double>& v, Layout layout)
{
    FitParams p;
    size_t i = 0;
    const auto next = [&] { return v[i++]; };
    p.bias = std::clamp (next(), -3.0, 3.0);
    p.ceilPos = std::exp (std::clamp (next(), -4.0, 4.0));
    p.ceilNeg = std::exp (std::clamp (next(), -4.0, 4.0));
    p.knee = 0.6 + std::exp (std::clamp (next(), -4.0, 3.0));
    p.shelfGain = 1.0 + std::exp (std::clamp (next(), -8.0, 5.0));
    p.shelfHz = std::exp (std::clamp (next(), std::log (5.0), std::log (2000.0)));
    p.symMix = std::exp (std::clamp (next(), -10.0, 2.0));
    p.symCeil = std::exp (std::clamp (next(), -4.0, 4.0));
    p.symKnee = 0.6 + std::exp (std::clamp (next(), -4.0, 3.0));
    if (layout.dynamic)
    {
        p.biasDepth = std::clamp (next(), -3.0, 3.0);
        p.biasThreshold = std::exp (std::clamp (next(), -5.0, 4.0));
        p.biasAttackMs = std::exp (std::clamp (next(), std::log (0.1), std::log (200.0)));
        p.biasReleaseMs = std::exp (std::clamp (next(), std::log (5.0), std::log (3000.0)));
    }
    if (layout.core)
    {
        p.coreGain = 1.0 + std::exp (std::clamp (next(), -6.0, 5.0));
        p.coreHz = std::exp (std::clamp (next(), std::log (5.0), std::log (500.0)));
    }
    return p;
}

/** The vector of a fit; parts it does not use yet start from a mild guess. */
std::vector<double> toVector (const FitParams& p, Layout layout)
{
    const auto lg = [] (double x) { return std::log (std::max (x, 1.0e-4)); };
    const auto sym = p.symMix > 0.0;
    std::vector<double> v { p.bias, lg (p.ceilPos), lg (p.ceilNeg), lg (p.knee - 0.6), lg (p.shelfGain - 1.0), lg (p.shelfHz),
                            lg (sym ? p.symMix : 0.05), lg (sym ? p.symCeil : 1.0), lg (sym ? p.symKnee - 0.6 : 1.4) };
    if (layout.dynamic)
        for (auto x : { p.biasDepth, lg (p.biasThreshold), lg (p.biasAttackMs), lg (p.biasReleaseMs) })
            v.push_back (x);
    if (layout.core)
    {
        const auto core = p.hasCore();
        for (auto x : { lg (core ? p.coreGain - 1.0 : 3.0), lg (core ? p.coreHz : 30.0) })
            v.push_back (x);
    }
    return v;
}

std::vector<double> nelderMead (const std::function<double (const std::vector<double>&)>& f, std::vector<double> x0,
                                double step, int iterations)
{
    const auto n = x0.size();
    std::vector<std::vector<double>> pts { x0 };
    for (size_t i = 0; i < n; ++i)
    {
        auto p = x0;
        p[i] += step;
        pts.push_back (p);
    }
    std::vector<double> vals;
    for (auto& p : pts)
        vals.push_back (f (p));

    for (int it = 0; it < iterations; ++it)
    {
        std::vector<size_t> order (pts.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;
        std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return vals[a] < vals[b]; });
        const auto best = order.front(), worst = order.back(), second = order[order.size() - 2];

        std::vector<double> centroid (n, 0.0);
        for (size_t i = 0; i + 1 < order.size(); ++i)
            for (size_t d = 0; d < n; ++d)
                centroid[d] += pts[order[i]][d] / (double) n;
        const auto along = [&] (double t)
        {
            std::vector<double> p (n);
            for (size_t d = 0; d < n; ++d)
                p[d] = centroid[d] + t * (pts[worst][d] - centroid[d]);
            return p;
        };

        const auto xr = along (-1.0);
        const auto fr = f (xr);
        if (fr < vals[best])
        {
            const auto xe = along (-2.0);
            const auto fe = f (xe);
            pts[worst] = fe < fr ? xe : xr;
            vals[worst] = std::min (fe, fr);
        }
        else if (fr < vals[second])
        {
            pts[worst] = xr;
            vals[worst] = fr;
        }
        else
        {
            const auto xc = along (fr < vals[worst] ? -0.5 : 0.5);
            const auto fc = f (xc);
            if (fc < std::min (fr, vals[worst]))
            {
                pts[worst] = xc;
                vals[worst] = fc;
            }
            else
            {
                for (size_t i = 0; i < pts.size(); ++i)
                    if (i != best)
                    {
                        for (size_t d = 0; d < n; ++d)
                            pts[i][d] = pts[best][d] + 0.5 * (pts[i][d] - pts[best][d]);
                        vals[i] = f (pts[i]);
                    }
            }
        }
    }
    return pts[(size_t) (std::min_element (vals.begin(), vals.end()) - vals.begin())];
}

std::mutex printing;

FitParams fitCircuit (Circuit c, const Profile& ref, double& error)
{
    const auto layout = layoutFor (c);
    const auto cost = [&] (const std::vector<double>& v) { return profileError (ref, measureProfile (continuousProcessor (fromVector (v, layout)), layout.dynamic)); };
    // Nelder-Mead from the current fit, then from seeded jumps around the best so far (the
    // error surface has local minima), then a polish of the best.
    auto best = toVector (tables[(size_t) c].fit, layout);
    auto bestError = cost (best);
    std::mt19937 rng (20261207u + (unsigned) c);
    std::normal_distribution<double> jump (0.0, 0.6);
    for (int start = 0; start < 6; ++start)
    {
        auto x = best;
        if (start > 0)
            for (auto& v : x)
                v += jump (rng);
        x = nelderMead (cost, x, 0.3, 300);
        const auto e = cost (x);
        if (e < bestError)
        {
            best = x;
            bestError = e;
        }
        const std::lock_guard<std::mutex> lock (printing);
        std::cerr << circuitName (c) << ": start " << start << ", error " << e << ", best " << bestError << std::endl;
    }
    auto x = best;
    for (auto step : { 0.1, 0.03 })
        x = nelderMead (cost, x, step, 200);
    error = cost (x);
    return fromVector (x, layout);
}

//==============================================================================
/**
    Make-up per knob point through the real stage at 48 kHz: the mean, in dB, of the make-up
    that holds -18 dBFS pink noise's K-weighted loudness and the one that holds the snare-like
    hit's energy. Below knob 1 the stage is faded with the input, so the make-up is solved for.
*/
MakeUpTable calibrate (Circuit c, const FitParams& fitParams)
{
    const auto pink = analysis::pinkProgramme (hostRate, 4.0);
    const auto hit = analysis::snareHit (hostRate, (size_t) (0.5 * hostRate));
    const auto pinkIn = myzel::dsp::KWeightedLoudness::measureDb (pink.left, (int) hostRate);
    const auto energyDb = [] (const std::vector<float>& x)
    {
        double s = 0.0;
        for (const auto v : x)
            s += (double) v * v;
        return 10.0 * std::log10 (s + 1.0e-30);
    };
    const auto hitIn = energyDb (hit.left);

    const auto through = [&] (const analysis::Stereo& in, float knob, float makeUpDb)
    {
        auto t = tables;
        t[(size_t) c].fit = fitParams;
        t[(size_t) c].makeUpDb.fill (makeUpDb);
        DriveStage stage (t);
        stage.prepare (hostRate);
        stage.snapTo (knob, c);
        auto l = in.left, r = in.right;
        for (size_t pos = 0; pos < l.size(); pos += 64)
            stage.process (l.data() + pos, r.data() + pos, (int) std::min<size_t> (64, l.size() - pos), knob, c);
        return l;
    };

    // The make-up (dB) at which a measure through the stage matches the input's.
    const auto solve = [&] (float knob, const std::function<double (float)>& error)
    {
        if (fadeFor (knob) >= 1.0f)
            return (float) -error (0.0f);
        double a = 0.0, ea = error (0.0f), b = -ea, eb = error ((float) b);
        for (int i = 0; i < 8 && std::abs (eb) > 1.0e-4 && std::abs (eb - ea) > 1.0e-9; ++i)
        {
            const auto next = b - eb * (b - a) / (eb - ea);
            a = b;
            ea = eb;
            b = next;
            eb = error ((float) b);
        }
        return (float) b;
    };

    // Knob 0 is silent in the fade (it only shapes the glide to 0.5): its point is the make-up
    // the circuit needs alone, measured at knob 1 (fade 1) with the input 4.2 dB down, so the
    // circuit sees knob 0's level.
    const auto alone = [&] (const analysis::Stereo& in)
    {
        auto quiet = in;
        for (auto* ch : { &quiet.left, &quiet.right })
            for (auto& v : *ch)
                v = (float) (v * fromDb (-4.2));
        return through (quiet, 1.0f, 0.0f);
    };

    MakeUpTable table {};
    table[0] = (float) -0.5 * (float) ((myzel::dsp::KWeightedLoudness::measureDb (alone (pink), (int) hostRate) - pinkIn)
                                       + (energyDb (alone (hit)) - hitIn));
    for (int i = 1; i < tablePoints; ++i)
    {
        const auto knob = 0.5f * (float) i;
        const auto pinkError = [&] (float m) { return myzel::dsp::KWeightedLoudness::measureDb (through (pink, knob, m), (int) hostRate) - pinkIn; };
        const auto hitError = [&] (float m) { return energyDb (through (hit, knob, m)) - hitIn; };
        table[(size_t) i] = 0.5f * (solve (knob, pinkError) + solve (knob, hitError));
    }
    return table;
}

std::string fmt (double v, int decimals)
{
    std::ostringstream o;
    o.setf (std::ios::fixed);
    o.precision (decimals);
    o << v;
    return o.str();
}

void writeTables (const std::string& path, const std::array<FitParams, numCircuits>& fits, const std::array<MakeUpTable, numCircuits>& makeUps,
                  const std::string& note)
{
    std::ostringstream h;
    h << "#pragma once\n\n"
      << "// GENERATED by tools/fit (MulberryFit). Do not edit by hand: re-run the tool for an intended\n"
      << "// sound change. " << note << "\n\n"
      << "#include \"dsp/drive/DriveFit.h\"\n\nnamespace mulberry::dsp::drive\n{\n\n"
      << "// Per circuit: { bias, ceilPos, ceilNeg, knee, shelfGain, shelfHz, biasDepth, biasThreshold, biasAttackMs,\n"
      << "// biasReleaseMs, symMix, symCeil, symKnee, coreGain, coreHz }, then the make-up (dB) over the knob\n"
      << "// 0 .. 10 in 0.5 steps.\n"
      << "inline constexpr std::array<CircuitTables, numCircuits> tables { {\n";
    for (size_t c = 0; c < (size_t) numCircuits; ++c)
    {
        const auto& p = fits[c];
        h << "    { { " << fmt (p.bias, 6) << ", " << fmt (p.ceilPos, 6) << ", " << fmt (p.ceilNeg, 6) << ", " << fmt (p.knee, 6) << ", "
          << fmt (p.shelfGain, 6) << ", " << fmt (p.shelfHz, 4) << ", " << fmt (p.biasDepth, 6) << ", " << fmt (p.biasThreshold, 6) << ", "
          << fmt (p.biasAttackMs, 4) << ", " << fmt (p.biasReleaseMs, 4) << ",\n        " << fmt (p.symMix, 6) << ", "
          << fmt (p.symCeil, 6) << ", " << fmt (p.symKnee, 6) << ", " << fmt (p.coreGain, 6) << ", " << fmt (p.coreHz, 4)
          << " },\n      { ";
        for (size_t i = 0; i < makeUps[c].size(); ++i)
            h << fmt (makeUps[c][i], 3) << "f" << (i + 1 < makeUps[c].size() ? ", " : " } },\n");
    }
    h << "} };\n\n} // namespace mulberry::dsp::drive\n";
    std::ofstream (path) << h.str();
    std::cout << "wrote " << path << "\n";
}

int runFit (const std::string& path, bool refit, const std::string& only)
{
    std::array<FitParams, numCircuits> fits;
    std::array<double, numCircuits> errors {};
    std::array<MakeUpTable, numCircuits> makeUps;
    std::vector<std::thread> threads;
    for (int c = 0; c < numCircuits; ++c)
        threads.emplace_back ([&, c]
        {
            const auto circuit = (Circuit) c;
            fits[(size_t) c] = tables[(size_t) c].fit;
            if (refit && (only.empty() || only == circuitName (circuit)))
            {
                const auto ref = measureProfile (referenceProcessor (circuit), isDynamic (circuit));
                fits[(size_t) c] = fitCircuit (circuit, ref, errors[(size_t) c]);
            }
            makeUps[(size_t) c] = calibrate (circuit, fits[(size_t) c]);
        });
    for (auto& t : threads)
        t.join();

    std::string note = "Make-up: the mean of pink noise's and the hit's.";
    if (refit)
    {
        note += " Fit error:";
        for (int c = 0; c < numCircuits; ++c)
            if (only.empty() || only == circuitName ((Circuit) c))
                note += std::string (" ") + circuitName ((Circuit) c) + " " + fmt (errors[(size_t) c], 1);
        note += only.empty() ? "." : " (the others kept).";
    }
    writeTables (path, fits, makeUps, note);
    return 0;
}

//==============================================================================
int runReport()
{
    std::array<Profile, numCircuits> refs, fitted;
    {
        std::vector<std::thread> threads;
        for (int c = 0; c < numCircuits; ++c)
            threads.emplace_back ([&, c]
            {
                refs[(size_t) c] = measureProfile (referenceProcessor ((Circuit) c), true);
                fitted[(size_t) c] = measureProfile (continuousProcessor (tables[(size_t) c].fit), true);
            });
        for (auto& t : threads)
            t.join();
    }

    bool allPass = true;
    for (int c = 0; c < numCircuits; ++c)
    {
        const auto& r = refs[(size_t) c];
        const auto& f = fitted[(size_t) c];
        std::printf ("\n%s (192 kHz): freq level | THD ref fit | H2 ref fit | H3 ref fit | gain ref fit\n", circuitName ((Circuit) c));
        double worstThd = 0, worstH2 = 0, worstH3 = 0, worstGain = 0, worstLoud = 0;
        for (size_t fi = 0; fi < freqs.size(); ++fi)
            for (size_t li = 0; li < levels.size(); ++li)
            {
                const auto& a = r.tones[fi * levels.size() + li];
                const auto& b = f.tones[fi * levels.size() + li];
                const auto g = gated (freqs[fi], levels[li]);
                if (g)
                {
                    worstThd = std::max (worstThd, std::abs (b.thd - a.thd));
                    // A harmonic 60 dB under the fundamental is not what makes the colour.
                    if (a.h2 > -60.0)
                        worstH2 = std::max (worstH2, std::abs (b.h2 - a.h2));
                    if (a.h3 > -60.0)
                        worstH3 = std::max (worstH3, std::abs (b.h3 - a.h3));
                    worstGain = std::max (worstGain, std::abs (b.gainDb - a.gainDb));
                }
                if ((int) levels[li] % 12 == 0 && levels[li] >= -12)
                    std::printf ("  %5.0f %+4.0f%s | %6.1f %6.1f | %6.1f %6.1f | %6.1f %6.1f | %6.2f %6.2f\n", freqs[fi], levels[li], g ? "*" : " ",
                                 a.thd, b.thd, a.h2, b.h2, a.h3, b.h3, a.gainDb, b.gainDb);
            }
        std::printf ("  pink RMS change at drive -6 .. +36 dB, ref / fit:");
        for (size_t i = 0; i < r.loudness.size(); ++i)
        {
            std::printf (" %.1f/%.1f", r.loudness[i], f.loudness[i]);
            worstLoud = std::max (worstLoud, std::abs ((r.loudness[i] - r.loudness[0]) - (f.loudness[i] - f.loudness[0])));
        }
        std::printf ("\n  dynamics (burst 20/100/280 ms, probe 20/100/300/600 ms), ref / fit:");
        for (size_t i = 0; i < r.dynamics.size(); ++i)
            std::printf (" %.2f/%.2f", r.dynamics[i], f.dynamics[i]);
        std::printf ("\n");

        const auto pass = [&] (const char* what, double v, double gate)
        {
            std::printf ("  %-44s %6.2f dB  (gate %.1f) %s\n", what, v, gate, v <= gate ? "ok" : "FAIL");
            allPass = allPass && v <= gate;
        };
        pass ("THD at the gate points (*), worst", worstThd, 2.0);
        pass ("H2 at the gate points (above -60 dBc), worst", worstH2, 3.0);
        pass ("H3 at the gate points (above -60 dBc), worst", worstH3, 3.0);
        pass ("gain at the gate points, worst (report)", worstGain, 99.0);
        pass ("loudness curve (re drive -6 dB), worst", worstLoud, 0.5);
        if ((Circuit) c == Circuit::valve)
        {
            const auto squash = std::max ({ std::abs (r.dynamics[0] - f.dynamics[0]), std::abs (r.dynamics[1] - f.dynamics[1]),
                                            std::abs (r.dynamics[2] - f.dynamics[2]) });
            pass ("squash over the burst, worst", squash, 0.5);
        }
    }
    std::printf ("\n%s\n", allPass ? "every fit gate passes" : "some fit gates FAIL");
    return allPass ? 0 : 1;
}

} // namespace

int main (int argc, char** argv)
{
    const std::vector<std::string> args (argv + 1, argv + argc);
    if ((args.size() == 2 || args.size() == 3) && args[0] == "fit")
        return runFit (args[1], true, args.size() == 3 ? args[2] : std::string());
    if (args.size() == 2 && args[0] == "calibrate")
        return runFit (args[1], false, {});
    if (args.size() == 1 && args[0] == "report")
        return runReport();
    std::cerr << "usage: MulberryFit fit <DriveTables.h> [desk|classa|valve] | calibrate <DriveTables.h> | report\n";
    return 2;
}
