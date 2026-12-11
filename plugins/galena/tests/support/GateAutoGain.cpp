// The Auto Gain gate (PLAN.md, Measurement and quality gates, Settled 38, 108; NOTES.md, Ceiling
// automation): on the Input-scaled signal g · kept, the gain after the safety clip is exactly
// −Ceiling − Input dB with Auto Gain on and 0 dB with it off (the output over g times the probe's
// post-clip sample), to float precision, over the Ceiling's and the Input's ranges in 0.1 dB steps and
// a grid of both; under an automated Ceiling (0 ↔ −24 dB steps through the smoother), alone or with
// the Input stepping 0 … +24 dB, the output at Output 0 dB stays at or under the input's 0 dBFS peak;
// with Auto Gain off and Input stepping −24 … +24 dB, at or under a −6 dB Ceiling (the guarantee on the
// Input-scaled signal, which only an Input gain read in step with c' keeps).

#include "support/MeasureKit.h"
#include "support/Rig.h"

#include "plugin/PluginProcessor.h"

namespace galena::measure
{

namespace
{
    double steppedCeiling (int position, double rate)
    {
        static constexpr double steps[] { 0.0, -24.0, 0.0, -6.0, -12.0, -3.0, -24.0, -9.0 };
        return steps[(position / samplesFor (0.25, rate)) % 8];
    }

    /** Never below 0 dB, so a 0 dBFS input always clips and its output peak is the reference; 0.125 s after the Ceiling's steps. */
    double steppedInput (int position, double rate)
    {
        static constexpr double steps[] { 0.0, 6.0, 24.0, 12.0, 3.0, 0.0, 18.0, 9.0 };
        const auto shifted = position - samplesFor (0.125, rate);
        return shifted < 0 ? 0.0 : steps[(shifted / samplesFor (0.25, rate)) % 8];
    }

    /** Ceilings and Inputs, dB: each range in steps at the other's 0 (Input at Ceiling −6 dB), then a grid of both. */
    std::vector<std::pair<double, double>> grid (bool quick)
    {
        const auto step = quick ? 10 : 1;     // tenths of a dB
        std::vector<std::pair<double, double>> g;
        for (int tenths = 0; tenths <= 240; tenths += step)
            g.emplace_back (-tenths / 10.0, 0.0);
        for (int tenths = -240; tenths <= 240; tenths += step)
            g.emplace_back (-6.0, tenths / 10.0);
        for (const auto input : { -24.0, -10.0, -0.1, 0.1, 10.0, 24.0 })
            for (const auto ceiling : { 0.0, -0.1, -3.0, -12.0, -24.0 })
                g.emplace_back (ceiling, input);
        return g;
    }

    std::vector<Row> exactness (const Options& o, double rate, OversamplingFilter filter)
    {
        Rig rig (rate, 2, 512);
        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s: exactly -Ceiling - Input dB (off: 0 dB)", kit::rateName (rate).c_str(), filterName (filter));
        const auto n = 2048;
        const Channels in { whiteNoise (n, 1.0, 61u), whiteNoise (n, 1.0, 62u) };
        const auto points = grid (o.quick);

        for (const auto factor : kit::factorsFor (o, rate, { 0, 2 }))
            for (const auto autoGain : { true, false })
            {
                auto worst = 0.0;
                std::string worstAt = "none";
                for (const auto& [ceilingDb, inputDb] : points)
                {
                    auto s = at (Mode::hard, factor, filter, ceilingDb);
                    s.inputDb = inputDb;
                    s.autoGain = autoGain;
                    rig.set (s);
                    const auto applied = rig.processor().readSettings();
                    const auto g = (double) dsp::GalenaChain::gainFor (applied.inputDb);
                    const auto expected = autoGain ? (double) params::autoGainDb (applied.ceilingDb, applied.inputDb) : 0.0;
                    RenderOptions ro;
                    ro.capture = true;
                    const auto r = rig.render (s, in, ro);
                    for (size_t c = 0; c < 2; ++c)
                        for (int i = r.latency; i < n; ++i)
                        {
                            const auto kept = g * r.capture.after[c][(size_t) i];
                            if (std::abs (kept) < 1.0e-3)
                                continue;
                            const auto error = std::abs (20.0 * std::log10 ((double) r.out[c][(size_t) i] / kept) - expected);
                            if (error > worst)
                            {
                                worst = error;
                                worstAt = kit::format ("Ceiling %.1f, Input %+.1f dB", (double) applied.ceilingDb, (double) applied.inputDb);
                            }
                        }
                }
                rows.push_back (kit::atMost ("autogain", group, kit::format ("%s, Auto Gain %s", factorName (factor), autoGain ? "on" : "off"), worst, 1.0e-5, "dB",
                                             kit::format ("%zu Ceiling / Input pairs (each range in %g dB steps, and a grid); the worst at %s", points.size(),
                                                          o.quick ? 1.0 : 0.1, worstAt.c_str())));
            }
        return rows;
    }

    std::vector<Row> underAutomation (const Options& o, double rate, OversamplingFilter filter, Mode mode)
    {
        Rig rig (rate, 2, 512);
        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s, %s: Ceiling and Input automated", kit::rateName (rate).c_str(), filterName (filter), modeName (mode));
        const auto n = samplesFor (o.quick ? 1.0 : 2.0, rate);
        const Channels in { sine (997.0, n, rate, 1.0), whiteNoise (n, 1.0, 63u) };
        for (const auto factor : kit::factorsFor (o, rate))
            for (const auto withInput : { false, true })
            {
                RenderOptions ro;
                ro.automate = [rate, withInput] (int pos, Settings& s)
                {
                    s.ceilingDb = steppedCeiling (pos, rate);
                    if (withInput)
                        s.inputDb = steppedInput (pos, rate);
                };
                const auto r = rig.render (at (mode, factor, filter, 0.0), in, ro);
                const auto peak = std::max (peakOf (r.out[0]), peakOf (r.out[1]));
                rows.push_back (kit::atMost ("autogain", group, kit::format ("%s: output peak, %s", factorName (factor), withInput ? "Ceiling and Input" : "Ceiling"),
                                             peak, 1.0 + 1.0e-6, "x the 0 dBFS reference",
                                             kit::format ("%+.6f dB; 997 Hz sine and noise at 0 dBFS, Ceiling stepping 0 / -24 / -6 / -12 / -3 / -9 dB every 0.25 s%s",
                                                          kit::db (peak), withInput ? ", Input 0 / +6 / +24 / +12 / +3 / +18 / +9 dB between" : "")));
            }

        for (const auto factor : kit::factorsFor (o, rate))
        {
            RenderOptions ro;
            ro.automate = [rate] (int pos, Settings& s) { s.inputDb = 2.0 * steppedInput (pos, rate) - 24.0; };
            auto start = at (mode, factor, filter, -6.0);
            start.autoGain = false;
            const auto r = rig.render (start, in, ro);
            const auto c = (double) dsp::GalenaChain::ceilingFor (-6.0f);
            const auto peak = std::max (peakOf (r.out[0]), peakOf (r.out[1])) / c;
            rows.push_back (kit::atMost ("autogain", group, kit::format ("%s: output peak, Input, Auto Gain off", factorName (factor)), peak, 1.0,
                                         "x the Ceiling", kit::format ("%+.6f dB re c; Ceiling -6 dB, Input -24 / -12 / +24 / 0 / -18 / -24 / +12 / -6 dB every 0.25 s",
                                                                       kit::db (peak))));
        }
        return rows;
    }
}

std::vector<Row> autoGain (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto rate : kit::ratesFor (o))
        for (const auto filter : kit::filtersFor (o))
        {
            jobs.push_back ([&o, rate, filter] { return exactness (o, rate, filter); });
            for (const auto mode : kit::modesFor (o))
                jobs.push_back ([&o, rate, filter, mode] { return underAutomation (o, rate, filter, mode); });
        }
    return kit::runJobs (jobs, o.jobs);
}

} // namespace galena::measure
