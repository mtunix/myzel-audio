// The Clicks gate (PLAN.md, Measurement and quality gates): Ceiling sweeps, mode switches, factor
// and Live/Render switches, Filter changes, Bypass (and Delta, Auto Gain): no step above −60 dB
// relative to the programme. Basalt's measure is the third difference against the programme's RMS;
// a clipper's steady output has corners whose third difference is far above that, so each event
// is read against steady renders that carry the same corners:
//
//   - A switch from setting a to b: how far |Δ³y| exceeds twice |Δ³a| and |Δ³b| (each rendered
//     steady from reset) within two samples (clickExcessDb). A crossfade with a smooth weight, or a
//     safety-clip corner moved by it, stays within them; a step does not.
//   - A Ceiling sweep: the same against the render of the input divided by the Ceiling the clip
//     used, at a fixed 0 dB Ceiling (with Auto Gain on, c·g(x/c)/c is g(x/c)). An Input sweep at a
//     0 dB Ceiling the same way, the clip using c' = 1/g: with Auto Gain off the output is g·c'·g(x/c'),
//     which is g(x/c'); with it on c'·g(x/c'), the reference times c' (PLAN.md Settled 108).
//
// The safety clip is a static map at the host rate (the ceiling and residue gates hold it); a smooth
// change upstream (a crossfade, the DC blocker's transient after Warm or a Filter change fades in)
// moves where it cuts in, which puts its corners where no steady render has them. Every event
// upstream of it is therefore read on the output with what the clip removed put back (exactly:
// out · before / after where it clipped, since every gain after it is common to both); Bypass,
// Delta and Auto Gain, which act after it, on the output itself.
//
// The programme: 110 Hz (left) and 165 Hz (right) sines 6 dB over a −12 dB Ceiling.
//
// The sweep rows see only whether the curve, the safety clip and the gain after it read c (and g)
// alike, not how c itself moves. Two groups read that, for the Ceiling and for Input: a gain ride (a
// programme under every knee, the Ceiling stepped with Auto Gain on or Input stepped with it off, so
// the output is the input times 1/c or g and Basalt's absolute crest applies), and the trajectory of
// the c' the clip used against the steps asked for (how long it takes, that it never turns back, and
// its third difference against the 20 ms ramp the 1 ms average bends).
// Reported beside them: how far a factor crossfade dips near 20 kHz, where Minimum's engines differ
// in delay.

#include "support/MeasureKit.h"
#include "support/Rig.h"

#include <juce_core/juce_core.h>

#include <complex>
#include <map>
#include <numbers>

namespace galena::measure
{

namespace
{
    constexpr double ceilingDb = -12.0, clickLimitDb = -60.0;
    constexpr int block = 512;

    struct Scenario
    {
        std::string group, item;
        Settings a, b;
        bool afterSafetyClip = false;
    };

    /** The output with what the safety clip removed put back. */
    Channels unclipped (const Rendered& r)
    {
        auto out = r.out;
        for (size_t c = 0; c < out.size(); ++c)
            for (size_t i = 0; i < out[c].size(); ++i)
            {
                const auto pre = r.capture.before[c][i], post = r.capture.after[c][i];
                if (std::abs (pre) > std::abs (post))
                    out[c][i] = (float) ((double) out[c][i] * pre / post);
            }
        return out;
    }

    Rendered renderFor (Rig& rig, const Settings& s, const Channels& in, const Automation& automate, bool afterSafetyClip)
    {
        RenderOptions ro;
        ro.automate = automate;
        ro.capture = ! afterSafetyClip;
        auto r = rig.render (s, in, ro);
        if (! afterSafetyClip)
            r.out = unclipped (r);
        return r;
    }

    Channels programme (double rate, int n, double c)
    {
        return { sine (110.0, n, rate, 2.0 * c), sine (165.0, n, rate, 1.6 * c, 1.1) };
    }

    std::string key (const Settings& s)
    {
        return kit::format ("%g %g %d %d %g %d %d %d %d %d %d", s.inputDb, s.ceilingDb, (int) s.mode, s.autoGain, s.outputDb, s.delta, s.bypass, s.live,
                            s.render, (int) s.filter, s.offline);
    }

    class Steady
    {
    public:
        Steady (Rig& r, const Channels& x) : rig (r), in (x) {}

        const Channels& operator() (const Settings& s, bool afterSafetyClip)
        {
            auto& slot = renders[key (s) + (afterSafetyClip ? " out" : " unclipped")];
            if (slot.empty())
                slot = renderFor (rig, s, in, {}, afterSafetyClip).out;
            return slot;
        }

    private:
        Rig& rig;
        const Channels& in;
        std::map<std::string, Channels> renders;
    };

    Row switchRow (Rig& rig, Steady& steady, const Channels& in, const Scenario& sc)
    {
        const auto rate = rig.rate();
        const auto switchAt = (samplesFor (0.5, rate) + block - 1) / block * block;
        const Automation automate = [switchAt, to = sc.b] (int pos, Settings& s)
        {
            if (pos >= switchAt)
                s = to;
        };
        const auto y = renderFor (rig, sc.a, in, automate, sc.afterSafetyClip).out;
        const auto& a = steady (sc.a, sc.afterSafetyClip);
        const auto& b = steady (sc.b, sc.afterSafetyClip);

        auto worst = -400.0;
        for (size_t c = 0; c < 2; ++c)
            worst = std::max (worst, clickExcessDb (y[c], a[c], b[c], switchAt - samplesFor (0.005, rate), switchAt + samplesFor (0.4, rate)));
        return kit::atMost ("clicks", sc.group, sc.item, worst, clickLimitDb, "dB",
                            sc.afterSafetyClip ? "on the output" : "on the output with the safety clip's removal put back");
    }

    std::vector<Row> switchesFor (const Options& o, double rate, OversamplingFilter filter)
    {
        Rig rig (rate, 2, block);
        rig.set (at (Mode::hard, 0, filter, ceilingDb));
        const auto c = (double) rig.ceilingNow();
        const auto in = programme (rate, samplesFor (1.0, rate), c);
        Steady steady (rig, in);

        const auto group = [&] (const char* what) { return kit::format ("%s, %s: %s", kit::rateName (rate).c_str(), filterName (filter), what); };
        const auto top = kit::factorsFor (o, rate, { 0, 1, 2, 3, 4, 5 }).back();
        std::vector<Scenario> list;

        for (const auto factor : kit::factorsFor (o, rate, { 0, 2 }))
            for (const auto from : kit::modesFor (o))
                for (const auto to : kit::modesFor (o))
                    if (from != to)
                        list.push_back ({ group ("mode"), kit::format ("%s: %s -> %s", factorName (factor), modeName (from), modeName (to)),
                                          at (from, factor, filter, ceilingDb), at (to, factor, filter, ceilingDb) });

        const auto factors = kit::factorsFor (o, rate, { 0, 1, 2, 4 });
        for (const auto mode : o.quick ? std::vector<Mode> { Mode::hard } : std::vector<Mode> { Mode::hard, Mode::warm })
            for (const auto from : factors)
                for (const auto to : factors)
                    if (from != to)
                        list.push_back ({ group ("factor (Live)"), kit::format ("%s: %s -> %s", modeName (mode), factorName (from), factorName (to)),
                                          at (mode, from, filter, ceilingDb), at (mode, to, filter, ceilingDb) });

        for (const auto mode : kit::modesFor (o))
            for (const auto offline : { false, true })
            {
                auto a = at (mode, 2, filter, ceilingDb);
                a.render = top;
                a.offline = offline;
                auto b = a;
                b.offline = ! offline;
                list.push_back ({ group ("Live <-> Render"), kit::format ("%s: Live 4x %s Render %s", modeName (mode), offline ? "<-" : "->", factorName (top)), a, b });
            }

        const auto other = filter == OversamplingFilter::linear ? OversamplingFilter::minimum : OversamplingFilter::linear;
        for (const auto mode : kit::modesFor (o))
            for (const auto factor : kit::factorsFor (o, rate, { 2 }))
                list.push_back ({ group ("Filter change"), kit::format ("%s, %s: -> %s", modeName (mode), factorName (factor), filterName (other)),
                                  at (mode, factor, filter, ceilingDb), at (mode, factor, other, ceilingDb) });

        for (const auto mode : kit::modesFor (o))
            for (const auto factor : kit::factorsFor (o, rate, { 0, 2 }))
                for (const auto on : { true, false })
                {
                    auto a = at (mode, factor, filter, ceilingDb), b = a;
                    a.bypass = ! on;
                    b.bypass = on;
                    list.push_back ({ group ("Bypass"), kit::format ("%s, %s: Bypass %s", modeName (mode), factorName (factor), on ? "on" : "off"), a, b, true });
                }

        for (const auto factor : kit::factorsFor (o, rate, { 2 }))
            for (const auto on : { true, false })
            {
                auto a = at (Mode::warm, factor, filter, ceilingDb), b = a;
                a.delta = ! on;
                b.delta = on;
                list.push_back ({ group ("Delta"), kit::format ("Warm, %s: Delta %s", factorName (factor), on ? "on" : "off"), a, b, true });
                a = at (Mode::soft, factor, filter, ceilingDb);
                b = a;
                a.autoGain = ! on;
                b.autoGain = on;
                list.push_back ({ group ("Auto Gain"), kit::format ("Soft, %s: Auto Gain %s", factorName (factor), on ? "on" : "off"), a, b, true });
            }

        std::vector<Row> rows;
        for (const auto& sc : list)
            rows.push_back (switchRow (rig, steady, in, sc));
        return rows;
    }

    /** 0 → −24 dB in 0.5 s, one step per block through the smoother; held; then steps of 6 and 12 dB every 0.25 s. */
    double sweptCeiling (int position, double rate)
    {
        const auto t = position / rate;
        if (t < 0.25)
            return 0.0;
        if (t < 0.75)
            return std::round (-24.0 * (t - 0.25) / 0.5 * 10.0) / 10.0;
        static constexpr double steps[] { -24.0, -12.0, 0.0, -6.0, -12.0, -6.0 };
        return steps[std::min (5, (int) ((t - 0.75) / 0.25))];
    }

    enum class Swept
    {
        ceiling,            // Auto Gain on
        inputAutoGainOff,
        inputAutoGainOn
    };

    std::vector<Row> sweepsFor (const Options& o, double rate, OversamplingFilter filter, Swept what)
    {
        Rig rig (rate, 2, block);
        const auto n = samplesFor (2.25, rate);
        const auto in = programme (rate, n, 0.25);
        std::vector<Row> rows;
        const char* names[] { "Ceiling sweep", "Input sweep, Auto Gain off", "Input sweep, Auto Gain on" };
        const auto group = kit::format ("%s, %s: %s", kit::rateName (rate).c_str(), filterName (filter), names[(int) what]);

        for (const auto mode : kit::modesFor (o))
            for (const auto factor : kit::factorsFor (o, rate, { 0, 2, 4 }))
            {
                // Input mirrors the Ceiling's sweep: 0 → +24 dB takes c' where the Ceiling's 0 → −24 dB takes c.
                const Automation sweep = [rate, what] (int pos, Settings& s)
                {
                    if (what == Swept::ceiling)
                        s.ceilingDb = sweptCeiling (pos, rate);
                    else
                        s.inputDb = -sweptCeiling (pos, rate);
                };
                auto start = at (mode, factor, filter, 0.0);
                start.autoGain = what != Swept::inputAutoGainOff;
                const auto swept = renderFor (rig, start, in, sweep, false);

                // The Ceiling each input sample was clipped with: the probe's c', T later.
                const auto latency = swept.latency;
                Channels divided = in;
                for (size_t c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const auto ceiling = swept.capture.ceiling[c][(size_t) std::min (i + latency, n - 1)];
                        divided[c][(size_t) i] = (float) ((double) in[c][(size_t) i] / ceiling);
                    }
                auto reference = renderFor (rig, start, divided, {}, false);
                if (what == Swept::inputAutoGainOn)
                    for (size_t c = 0; c < 2; ++c)
                        for (int i = 0; i < n; ++i)
                            reference.out[c][(size_t) i] = (float) ((double) reference.out[c][(size_t) i] * swept.capture.ceiling[c][(size_t) i]);

                auto worst = -400.0;
                for (size_t c = 0; c < 2; ++c)
                    worst = std::max (worst, clickExcessDb (swept.out[c], reference.out[c], reference.out[c], samplesFor (0.2, rate) + latency, n - latency));
                rows.push_back (kit::atMost ("clicks", group, kit::format ("%s, %s", modeName (mode), factorName (factor)), worst, clickLimitDb, "dB",
                                             what == Swept::inputAutoGainOn ? "against c' times the render of the input/c' at 0 dB; the safety clip's removal put back"
                                                                            : "against the render of the input/c' at 0 dB; the safety clip's removal put back"));
            }
        return rows;
    }

    /** Steps through the smoother every 0.25 s: the whole range both ways and smaller moves. */
    double steppedCeiling (int position, double rate)
    {
        static constexpr double steps[] { 0.0, -24.0, -6.0, -12.0, 0.0, -18.0, -3.0 };
        return steps[std::min (6, position / samplesFor (0.25, rate))];
    }

    struct Trajectory
    {
        double settleLowMs = 1.0e9, settleHighMs = 0.0;    // 99 % of each step's distance in log c, from the step
        long reversals = 0;                                // samples where c turns back from its target
        double thirdDifference = 0.0;                      // max |Δ³ ln c| × (20 ms · 1 ms in samples²) / |ln step|
    };

    /** The c the clip used (per host sample, T after the request) against the steps asked for. */
    Trajectory trajectoryOf (const Samples& c, const Samples& requested, int latency, double rate)
    {
        Trajectory t;
        const auto design = (0.02 * rate) * (0.001 * rate);
        const auto n = (int) std::min (c.size(), requested.size());
        for (int j = 1; j < n - latency; ++j)
        {
            if (juce::exactlyEqual (requested[(size_t) j], requested[(size_t) j - 1]))
                continue;
            const auto from = std::log ((double) requested[(size_t) j - 1]), to = std::log ((double) requested[(size_t) j]);
            const auto distance = std::abs (to - from);
            const auto direction = to > from ? 1.0 : -1.0;

            auto next = j + 1;
            while (next < n && juce::exactlyEqual (requested[(size_t) next], requested[(size_t) j]))
                ++next;
            const auto end = std::min (n - 1, next - 1 + latency);

            auto settled = -1;
            for (int i = end; i >= j + latency; --i)
                if (std::abs (std::log ((double) c[(size_t) i]) - to) > 0.01 * distance)
                {
                    settled = i + 1;
                    break;
                }
            const auto ms = 1000.0 * (settled < 0 ? 0 : settled - (j + latency)) / rate;
            t.settleLowMs = std::min (t.settleLowMs, ms);
            t.settleHighMs = std::max (t.settleHighMs, ms);

            // From c[j + latency], the first sample the step moves, so each window also holds samples before it.
            for (int i = std::max (1, j + latency); i <= end; ++i)
                if (direction * ((double) c[(size_t) i] - c[(size_t) i - 1]) < -2.0 * std::numeric_limits<float>::epsilon() * c[(size_t) i])
                    ++t.reversals;

            for (int i = std::max (3, j + latency); i <= end; ++i)
            {
                const auto d3 = std::log ((double) c[(size_t) i]) - 3.0 * std::log ((double) c[(size_t) i - 1])
                              + 3.0 * std::log ((double) c[(size_t) i - 2]) - std::log ((double) c[(size_t) i - 3]);
                t.thirdDifference = std::max (t.thirdDifference, std::abs (d3) * design / distance);
            }
        }
        return t;
    }

    std::vector<Row> glidesFor (const Options& o, double rate, OversamplingFilter filter, bool input)
    {
        Rig rig (rate, 2, block);
        const auto n = samplesFor (1.75, rate);
        // −40 dBFS: under Smooth's knee at a −24 dB Ceiling (0.016), or at +24 dB of Input (c' = 0.063), so
        // the output is the input times 1/c (the Ceiling's ride, Auto Gain on) or times g (Input's, Auto Gain off).
        const Channels in { sine (110.0, n, rate, 0.01), sine (165.0, n, rate, 0.01, 1.1) };
        const auto group = kit::format ("%s, %s: %s glide", kit::rateName (rate).c_str(), filterName (filter), input ? "Input" : "Ceiling");
        const Automation steps = [rate, input] (int pos, Settings& s)
        {
            if (input)
                s.inputDb = -steppedCeiling (pos, rate);
            else
                s.ceilingDb = steppedCeiling (pos, rate);
        };
        std::vector<Row> rows;

        for (const auto mode : o.quick ? std::vector<Mode> { Mode::soft } : kit::modesFor (o))
            for (const auto factor : kit::factorsFor (o, rate, { 0, 2 }))
            {
                if (! o.quick && factor != 0 && factor != 2 && mode != Mode::soft)
                    continue;
                RenderOptions ro;
                ro.automate = steps;
                ro.capture = true;
                auto start = at (mode, factor, filter, 0.0);
                start.autoGain = ! input;
                const auto r = rig.render (start, in, ro);
                const auto item = kit::format ("%s, %s", modeName (mode), factorName (factor));

                auto crest = -400.0;
                for (size_t c = 0; c < 2; ++c)
                    crest = std::max (crest, clickCrestDb (r.out[c], samplesFor (0.1, rate) + r.latency, n));
                rows.push_back (kit::atMost ("clicks", group, item + (input ? ": gain ride, Auto Gain off" : ": gain ride, Auto Gain on"), crest, clickLimitDb, "dB",
                                             input ? "Basalt's crest on a programme under every knee; Input 0 / +24 / +6 / +12 / 0 / +18 / +3 dB"
                                                   : "Basalt's crest on a programme under every knee; Ceiling 0 / -24 / -6 / -12 / 0 / -18 / -3 dB"));

                const auto t = trajectoryOf (r.capture.ceiling[0], r.capture.requested, r.latency, rate);
                rows.push_back (kit::gated ("clicks", group, item + ": c reaches 99 % of a step (slowest)", t.settleHighMs, 20.0, 15.0, 25.0, "ms",
                                            kit::format ("fastest %.2f ms; the 20 ms smoother and the 1 ms average", t.settleLowMs)));
                rows.push_back (kit::gated ("clicks", group, item + ": c reaches 99 % of a step (fastest)", t.settleLowMs, 20.0, 15.0, 25.0, "ms", ""));
                rows.push_back (kit::atMost ("clicks", group, item + ": c turning back", (double) t.reversals, 0.0, "samples", "beyond 2 float ulp"));
                rows.push_back (kit::atMost ("clicks", group, item + ": |third difference of ln c|", t.thirdDifference, 2.0, "x design",
                                             "re |ln step| / (20 ms x 1 ms in samples^2), the 1 ms average's bend of the 20 ms ramp"));
            }
        return rows;
    }

    /** Windowed RMS ratio of y to a over 2 ms windows from `from` to `to`: the deepest dip, dB. */
    double deepestDipDb (const Samples& y, const Samples& a, int from, int to, double rate)
    {
        const auto window = samplesFor (0.002, rate), hop = std::max (1, window / 8);
        auto worst = 0.0;
        for (int i = from; i + window <= to; i += hop)
        {
            const auto ry = rmsOf (y, (size_t) i, (size_t) (i + window)), ra = rmsOf (a, (size_t) i, (size_t) (i + window));
            if (ra > 0.0)
                worst = std::min (worst, kit::db (ry / ra));
        }
        return worst;
    }

    std::vector<Row> dipsFor (const Options& o, double rate, OversamplingFilter filter)
    {
        Rig rig (rate, 1, block);
        const auto n = samplesFor (1.0, rate);
        const auto switchAt = (samplesFor (0.5, rate) + block - 1) / block * block;
        const auto factors = kit::factorsFor (o, rate, { 1, 2, 4 });
        const auto group = kit::format ("%s, %s: factor crossfade near 20 kHz", kit::rateName (rate).c_str(), filterName (filter));
        std::vector<Row> rows;

        for (const auto hz : { 15000.0, 19000.0 })
        {
            if (hz > 0.45 * rate)
                continue;
            // Under every knee after the pre-filter's lift (at most +2.41 dB, C8 at 2×).
            const Channels in { sine (hz, n, rate, 0.25) };
            for (size_t i = 0; i < factors.size(); ++i)
                for (size_t k = i + 1; k < factors.size(); ++k)
                {
                    // Neighbours, and Live's default 4× to the top factor.
                    if (factors[i] == 0 || (k != i + 1 && ! (factors[i] == 2 && k + 1 == factors.size())))
                        continue;
                    const auto from = at (Mode::hard, factors[i], filter), to = at (Mode::hard, factors[k], filter);
                    RenderOptions ro;
                    ro.automate = [switchAt, to] (int pos, Settings& s) { if (pos >= switchAt) s = to; };
                    const auto y = rig.render (from, in, ro).out[0];
                    const auto a = rig.render (from, in).out[0];
                    const auto b = rig.render (to, in).out[0];
                    const auto dip = deepestDipDb (y, a, switchAt, switchAt + samplesFor (0.3, rate), rate);
                    const auto ends = std::min (0.0, deepestDipDb (b, a, switchAt, switchAt + samplesFor (0.3, rate), rate));

                    // The steady renders' phase difference at hz, and the dip an equal-gain crossfade of the two makes.
                    std::complex<double> pa, pb;
                    for (int t = samplesFor (0.2, rate); t < switchAt; ++t)
                    {
                        const auto w = std::polar (1.0, -2.0 * std::numbers::pi * hz * t / rate);
                        pa += (double) a[(size_t) t] * w;
                        pb += (double) b[(size_t) t] * w;
                    }
                    const auto phase = std::abs (std::arg (pb / pa));
                    rows.push_back (kit::reported ("clicks", group, kit::format ("%.0f Hz, %s -> %s: deepest dip", hz, factorName (factors[i]), factorName (factors[k])),
                                                   dip, kit::db (std::cos (phase / 2.0)), "dB",
                                                   kit::format ("2 ms RMS against the steady %s; target: the steady renders' phase difference %.2f deg at the crossfade's midpoint; their levels differ by %.4f dB",
                                                                factorName (factors[i]), phase * 180.0 / std::numbers::pi, ends)));
                }
        }
        return rows;
    }
}

std::vector<Row> clicks (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto rate : kit::ratesFor (o))
        for (const auto filter : kit::filtersFor (o))
        {
            jobs.push_back ([&o, rate, filter] { return switchesFor (o, rate, filter); });
            for (const auto what : { Swept::ceiling, Swept::inputAutoGainOff, Swept::inputAutoGainOn })
                jobs.push_back ([&o, rate, filter, what] { return sweepsFor (o, rate, filter, what); });
            for (const auto input : { false, true })
                jobs.push_back ([&o, rate, filter, input] { return glidesFor (o, rate, filter, input); });
            jobs.push_back ([&o, rate, filter] { return dipsFor (o, rate, filter); });
        }
    return kit::runJobs (jobs, o.jobs);
}

} // namespace galena::measure
