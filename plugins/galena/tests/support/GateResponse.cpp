// The Passband / idle and Latency gates (PLAN.md, Measurement and quality gates; NOTES.md, Gates,
// Latency): impulse responses through the processor below every knee after the pre-filter (2⁻⁶ at a
// 0 dB Ceiling: after C5's Σ|c| = 4.58 still under Smooth's knee at 0.25), and noise at ±0.24 at Off.

#include "support/MeasureKit.h"
#include "support/Rig.h"

#include "common/dsp/FloatCompare.h"
#include "dsp/chain/EngineDesign.h"

#include <cstring>

namespace galena::measure
{

namespace
{
    constexpr float impulseLevel = 1.0f / 64.0f;
    constexpr int responseLength = 16384;   // Minimum's 2× tail is under −100 dB within 8192 samples of T

    std::vector<double> impulseResponse (Rig& rig, const Settings& s)
    {
        Channels in (2, silence (responseLength));
        in[0][0] = in[1][0] = impulseLevel;
        const auto r = rig.render (s, in);
        std::vector<double> h ((size_t) responseLength);
        for (size_t i = 0; i < h.size(); ++i)
            h[i] = (double) r.out[0][i] / impulseLevel;
        return h;
    }

    /** Samples of out that are not in delayed by `delay` (silence before), bit for bit, both channels. */
    long mismatches (const Channels& out, const Channels& in, int delay)
    {
        long count = 0;
        for (size_t c = 0; c < out.size(); ++c)
            for (size_t i = 0; i < out[c].size(); ++i)
            {
                const auto expected = (long) i >= delay ? in[c][i - (size_t) delay] : 0.0f;
                count += std::memcmp (&expected, &out[c][i], sizeof (float)) != 0 ? 1 : 0;
            }
        return count;
    }

    std::vector<Row> passbandFor (const Options& o, double rate, OversamplingFilter filter)
    {
        Rig rig (rate, 2, 512);
        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s", kit::rateName (rate).c_str(), filterName (filter));
        rig.set (at (Mode::soft, 0, filter));
        const auto latency = rig.latency();

        // Off: below the knee, the input delayed by T, bit for bit (Hard, Soft, Smooth; Warm's blocker is a filter).
        const auto n = samplesFor (o.quick ? 0.25 : 1.0, rate);
        const Channels noise { whiteNoise (n, 0.24, 51u), whiteNoise (n, 0.24, 52u) };
        for (const auto mode : { Mode::hard, Mode::soft, Mode::smooth })
        {
            const auto r = rig.render (at (mode, 0, filter), noise);
            rows.push_back (kit::atMost ("passband", group, kit::format ("Off, %s: samples not the input delayed by T", modeName (mode)),
                                         (double) mismatches (r.out, noise, latency), 0.0, "samples",
                                         kit::format ("uniform noise +-0.24 at a 0 dB Ceiling, T = %d, %d samples", latency, 2 * n)));
        }

        for (const auto factor : kit::factorsFor (o, rate, { 1, 2, 4 }))
        {
            if (factor == 0)
                continue;
            const auto h = impulseResponse (rig, at (Mode::soft, factor, filter));
            const auto resp = responseOf (h, rate, latency);
            const auto item = std::string (factorName (factor));
            rows.push_back (kit::atMost ("passband", group, item + ": magnitude to 20 kHz", resp.magnitudeDb, 0.01, "dB", "largest |20 log10 |H||, 20 Hz to 20 kHz"));
            if (filter == OversamplingFilter::linear)
            {
                rows.push_back (kit::atMost ("passband", group, item + ": phase against a pure delay of T", resp.phaseDegrees, 0.01, "degrees",
                                             kit::format ("T = %d; group delay %.6f (100 Hz), %.6f (10 kHz)", latency, resp.delay100, resp.delay10k)));
            }
            else
            {
                const auto m = oversamplingFactor (factor);
                const auto tabled = tabledEngineDelay (filter, factor);
                const auto expected = tabled + (double) std::lround ((latency - tabled) * m) / m;
                rows.push_back (kit::gated ("passband", group, item + ": group delay at 100 Hz", resp.delay100, expected, expected - 0.01, expected + 0.01,
                                            "samples", kit::format ("NOTES's D(M) %.3f plus the pad", tabled)));
                rows.push_back (kit::reported ("passband", group, item + ": group delay at 20 kHz", resp.delay20k, std::numeric_limits<double>::quiet_NaN(),
                                               "samples", "NOTES (48 kHz, after the pads): 15.91 to 16.18"));
            }
        }
        return rows;
    }

    std::vector<Row> latencyFor (const Options& o, double rate, OversamplingFilter filter)
    {
        Rig rig (rate, 2, 512);
        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s", kit::rateName (rate).c_str(), filterName (filter));
        rig.set (at (Mode::soft, 0, filter));
        const auto reported = rig.latency();
        const auto tabled = tabledLatency (filter, rate);
        rows.push_back (kit::gated ("latency", group, "reported", (double) reported, (double) tabled, (double) tabled, (double) tabled, "samples",
                                    "PLAN.md, Latency"));

        // Live and Render: every pair, playing and rendering, reports the same T.
        long differing = 0;
        for (int live = 0; live < numOversamplingFactors; ++live)
            for (int render = 0; render < numOversamplingFactors; ++render)
                for (const auto offline : { false, true })
                {
                    auto s = at (Mode::soft, live, filter);
                    s.render = render;
                    s.offline = offline;
                    rig.set (s);
                    differing += rig.latency() != reported ? 1 : 0;
                }
        rows.push_back (kit::atMost ("latency", group, "Live x Render x playing/rendering: reports differing from T", (double) differing, 0.0, "of 72", ""));

        const auto tolerance = filter == OversamplingFilter::linear ? 1.0e-3 : 0.1;
        for (const auto factor : kit::factorsFor (o, rate, { 0, 1, 2, 4 }))
        {
            const auto h = impulseResponse (rig, at (Mode::soft, factor, filter));
            if (factor == 0)
            {
                long wrong = 0;
                for (size_t i = 0; i < h.size(); ++i)
                    wrong += myzel::dsp::isExactly (h[i], i == (size_t) reported ? 1.0 : 0.0) ? 0 : 1;
                rows.push_back (kit::atMost ("latency", group, "Off: impulse samples not exactly at T", (double) wrong, 0.0, "samples", ""));
                continue;
            }
            const auto at100 = groupDelayOf (h, 100.0, rate);
            rows.push_back (kit::gated ("latency", group, kit::format ("%s: measured delay at 100 Hz", factorName (factor)), at100, reported,
                                        reported - tolerance, reported + tolerance, "samples", ""));
            if (filter == OversamplingFilter::linear)
            {
                const auto at10k = groupDelayOf (h, 10000.0, rate);
                rows.push_back (kit::gated ("latency", group, kit::format ("%s: measured delay at 10 kHz", factorName (factor)), at10k, reported,
                                            reported - tolerance, reported + tolerance, "samples", ""));
            }
        }

        // Rendering runs Render's factor at the same delay.
        auto s = at (Mode::soft, 0, filter);
        s.render = dsp::design::maxFactorIndex (rate);
        s.offline = true;
        const auto h = impulseResponse (rig, s);
        rows.push_back (kit::gated ("latency", group, kit::format ("rendering (Live Off, Render %s): measured delay at 100 Hz", factorName (s.render)),
                                    groupDelayOf (h, 100.0, rate), reported, reported - tolerance, reported + tolerance, "samples", ""));
        return rows;
    }
}

std::vector<Row> passband (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto rate : kit::ratesFor (o))
        for (const auto filter : kit::filtersFor (o))
            jobs.push_back ([&o, rate, filter] { return passbandFor (o, rate, filter); });
    return kit::runJobs (jobs, o.jobs);
}

std::vector<Row> latency (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto rate : kit::ratesFor (o, { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 }, { 48000.0, 96000.0 }))
        for (const auto filter : kit::filtersFor (o))
            jobs.push_back ([&o, rate, filter] { return latencyFor (o, rate, filter); });
    return kit::runJobs (jobs, o.jobs);
}

} // namespace galena::measure
