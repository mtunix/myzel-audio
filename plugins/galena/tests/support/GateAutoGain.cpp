// The Auto Gain gate (PLAN.md, Measurement and quality gates, Settled 17, 38; NOTES.md, Ceiling
// automation): the gain after the safety clip is exactly −Ceiling dB to float precision, read as
// the output over the probe's post-clip sample; under an automated Ceiling (0 ↔ −24 dB steps
// through the smoother) the output at Output 0 dB stays at or under the input's 0 dBFS peak.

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

    std::vector<Row> exactness (const Options& o, double rate, OversamplingFilter filter)
    {
        Rig rig (rate, 2, 512);
        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s: exactly -Ceiling dB", kit::rateName (rate).c_str(), filterName (filter));
        const auto n = 2048;
        const Channels in { whiteNoise (n, 1.0, 61u), whiteNoise (n, 1.0, 62u) };
        const auto step = o.quick ? 10 : 1;     // tenths of a dB

        for (const auto factor : kit::factorsFor (o, rate, { 0, 2 }))
        {
            auto worst = 0.0, worstAt = 0.0;
            for (int tenths = 0; tenths <= 240; tenths += step)
            {
                auto s = at (Mode::hard, factor, filter, -tenths / 10.0);
                rig.set (s);
                const auto applied = (double) rig.processor().readSettings().ceilingDb;
                RenderOptions ro;
                ro.capture = true;
                const auto r = rig.render (s, in, ro);
                for (size_t c = 0; c < 2; ++c)
                    for (int i = r.latency; i < n; ++i)
                    {
                        const auto kept = r.capture.after[c][(size_t) i];
                        if (std::abs (kept) < 1.0e-3f)
                            continue;
                        const auto error = std::abs (20.0 * std::log10 ((double) r.out[c][(size_t) i] / kept) + applied);
                        if (error > worst)
                        {
                            worst = error;
                            worstAt = applied;
                        }
                    }
            }
            rows.push_back (kit::atMost ("autogain", group, factorName (factor), worst, 1.0e-5, "dB",
                                         kit::format ("every Ceiling in %g dB steps; the worst at %.1f dB", step / 10.0, worstAt)));
        }
        return rows;
    }

    std::vector<Row> underAutomation (const Options& o, double rate, OversamplingFilter filter, Mode mode)
    {
        Rig rig (rate, 2, 512);
        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s, %s: Ceiling automated", kit::rateName (rate).c_str(), filterName (filter), modeName (mode));
        const auto n = samplesFor (o.quick ? 1.0 : 2.0, rate);
        const Channels in { sine (997.0, n, rate, 1.0), whiteNoise (n, 1.0, 63u) };
        for (const auto factor : kit::factorsFor (o, rate))
        {
            RenderOptions ro;
            ro.automate = [rate] (int pos, Settings& s) { s.ceilingDb = steppedCeiling (pos, rate); };
            const auto r = rig.render (at (mode, factor, filter, 0.0), in, ro);
            const auto peak = std::max (peakOf (r.out[0]), peakOf (r.out[1]));
            rows.push_back (kit::atMost ("autogain", group, kit::format ("%s: output peak", factorName (factor)), peak, 1.0 + 1.0e-6, "x the 0 dBFS reference",
                                         kit::format ("%+.6f dB; 997 Hz sine and noise at 0 dBFS, Ceiling stepping 0 / -24 / -6 / -12 / -3 / -9 dB every 0.25 s",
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
