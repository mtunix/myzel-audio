// Gates 2 and 3 through the engine (src/dsp/player/NOTES.md, Gates): steady sines in a one-zone
// instrument, played by a key and the host Tune (the +3.7 cents of every transposition), ENV 1 at
// full sustain, filters off. The player's own rows (a fractional start, r = 1 on the 2× path) stay in
// AgateTests_player: through the engine a start is a whole frame, so a file at the host rate at its
// root plays the copy path, reported as its own class.
//
// Zones start at frame 4096 so the kernels read the sine on both sides from the first sample; the
// 2 ms start ramp ends inside the 1024 settling samples.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"

#include "dsp/player/Kernels.h"

#include <algorithm>
#include <map>
#include <numbers>
#include <tuple>

namespace agate::measure
{

namespace
{
    constexpr int rootKey = 60;
    constexpr std::int64_t zoneStart = 4096, settle = 1024, spurSamples = 32768, gainSamples = 8192;

    constexpr std::array<player::Tier, 4> tiers { player::Tier::draft, player::Tier::standard, player::Tier::high, player::Tier::render };

    const char* tierName (player::Tier t)
    {
        static const char* names[] { "Draft", "Standard", "High", "Render" };
        return names[(int) t];
    }

    /** The Gate 2 transpositions: −24 … +36 st, each non-zero one +3.7 cents, above r = 8 the largest below it −3.7 cents. */
    std::vector<double> transpositions (double fileRate, double hostRate, const std::vector<int>& steps)
    {
        std::vector<double> out;
        for (const auto st : steps)
        {
            auto v = st == 0 ? 0.0 : st + 0.037;
            if (std::exp2 (v / 12.0) * fileRate / hostRate > 8.0)
                v = 12.0 * std::log2 (8.0 * hostRate / fileRate) - 0.037;
            if (std::none_of (out.begin(), out.end(), [v] (double o) { return std::abs (o - v) < 1.0e-9; }))
                out.push_back (v);
        }
        return out;
    }

    RigSetup setupFor (const MemoryFiles& files, double hostRate)
    {
        RigSetup s;
        s.hostRate = hostRate;
        s.readers = files.source();
        return s;
    }

    /** One sine file in a rig per host rate, played at any transposition and tier. */
    struct SinePlayer
    {
        SinePlayer (const MemoryFiles& files, const juce::File& path, double hostRate) : rig (setupFor (files, hostRate))
        {
            auto instrument = bareInstrument();
            instrument.samples.push_back (sampleOf ("s00000001", path));
            auto zone = wholeZone ("z00000001", "s00000001", rootKey);
            zone.start = zoneStart;
            instrument.groups[0].zones.push_back (zone);
            ok = rig.load (instrument, &error);
        }

        /** The output after `settle` samples, Main left, and the output frequency of fIn at semitones v. */
        std::vector<float> play (player::Tier tier, double v, double fIn, std::int64_t samples, double* fOut)
        {
            const auto key = rootKey + (int) std::lround (v);
            const auto tune = (float) (v - std::round (v));
            rig.engine().reset();
            rig.context.parameters.quality = tier == player::Tier::render ? player::Tier::standard : tier;
            rig.context.parameters.tune = tune;
            rig.context.offline = tier == player::Tier::render;
            const auto r = rig.render ({ events::on (0, key) }, settle + samples, { 512, 0u, false });
            *fOut = fIn * std::exp2 (((double) (key - rootKey) + (double) tune) / 12.0);
            return { r.main (0).begin() + settle, r.main (0).end() };
        }

        EngineRig rig;
        bool ok = false;
        std::string error;
    };

    double ratioOf (double v, double fileRate, double hostRate) { return std::exp2 (v / 12.0) * fileRate / hostRate; }

    //==========================================================================
    // Gate 2

    enum Class
    {
        belowRx,
        copyPath,
        aboveRx
    };

    const char* className (int c)
    {
        static const char* names[] { "r <= rx", "r = 1, copy path", "rx < r <= 8" };
        return names[c];
    }

    /** The threshold of a tier, class and host (player NOTES, Gate 2 thresholds); NaN when reported only. */
    double spurLimit (player::Tier tier, int cls, double host)
    {
        if (tier == player::Tier::draft)
            return cls == aboveRx ? std::numeric_limits<double>::quiet_NaN() : -20.0;
        if (cls != aboveRx)
            return -125.0;
        if (tier == player::Tier::standard)
        {
            if (std::abs (host - 44100.0) < 1.0)
                return -48.0;
            if (std::abs (host - 48000.0) < 1.0)
                return -40.0;
            if (std::abs (host - 96000.0) < 1.0)
                return -68.0;
            return std::numeric_limits<double>::quiet_NaN();
        }
        return tier == player::Tier::high ? -120.0 : -125.0;
    }

    struct Spur
    {
        double host, fileRate, v, ratio, fIn, db;
        player::Tier tier;
        int cls;
    };

    std::vector<double> gateTwoSines (double fileRate, int logCount)
    {
        std::vector<double> f { 0.45 * fileRate };
        for (int i = 0; i < logCount; ++i)
            f.push_back (20.0 * std::pow (0.45 * fileRate / 20.0, (double) i / (logCount - 1)));
        return f;
    }

    std::vector<Spur> spursOf (double fileRate, double fIn, const std::vector<double>& hosts, const std::vector<int>& steps, bool nearRx,
                               std::string* error)
    {
        MemoryFiles files;
        const auto frames = (settle + spurSamples) * 8 + zoneStart + 8192;
        const auto path = files.add ("sine", sineBuffer (fIn, fileRate, frames, 1, 0.5, 0.3), fileRate);

        std::vector<Spur> out;
        for (const auto host : hosts)
        {
            SinePlayer player (files, path, host);
            if (! player.ok)
            {
                *error = player.error;
                return out;
            }
            const auto rx = player::switchRatioFor (host);

            auto vs = transpositions (fileRate, host, steps);
            // r = 1.02 and 1.09 at the hosts where they sit just above rx (player NOTES, Performance budget).
            if (nearRx && host < 50000.0 && std::abs (fileRate - host) < 1.0)
                for (const auto r : { 1.02, 1.09 })
                    vs.push_back (12.0 * std::log2 (r));

            for (const auto tier : tiers)
                for (const auto v : vs)
                {
                    const auto ratio = ratioOf (v, fileRate, host);
                    const auto unity = std::abs (ratio - 1.0) < 1.0e-12;
                    const auto cls = unity ? copyPath : ratio <= rx * (1.0 + 1.0e-12) ? belowRx : aboveRx;
                    double fOut = 0.0;
                    const auto y = player.play (tier, v, fIn, spurSamples, &fOut);
                    out.push_back ({ host, fileRate, v, ratio, fIn, worstSpurDb (y, host, fOut), tier, cls });
                }
        }
        return out;
    }

    /** The continuous log sweep (reported): 20 s, 20 Hz to 0.45 · fileRate, frames of 8192 at hop 2048, outside the frame's own band. */
    std::vector<Row> sweepRows (double host, bool quick)
    {
        const auto fileRate = host;
        const auto seconds = quick ? 4.0 : 20.0;
        const auto frames = (std::int64_t) (seconds * fileRate);
        const auto top = 0.45 * fileRate;
        juce::AudioBuffer<float> sweep (1, (int) (frames + zoneStart + 8192));
        sweep.clear();
        const auto k = std::log (top / 20.0);
        for (std::int64_t i = 0; i < frames; ++i)
        {
            const auto t = (double) i / fileRate;
            const auto phase = 2.0 * std::numbers::pi * 20.0 * seconds / k * (std::exp (k * t / seconds) - 1.0);
            sweep.setSample (0, (int) (zoneStart + i), (float) (0.5 * std::sin (phase)));
        }
        const auto fAt = [&] (double filePos) { return 20.0 * std::exp (k * std::clamp ((filePos - (double) zoneStart) / (double) frames, 0.0, 1.0)); };

        MemoryFiles files;
        const auto path = files.add ("sweep", sweep, fileRate);
        SinePlayer player (files, path, host);
        if (! player.ok)
            return { kit::gated ("aliasing", "sweep", "load", 1.0, 0.0, 0.0, 0.0, "", player.error) };

        std::vector<Row> rows;
        for (const auto tier : tiers)
            for (const auto v : { 12.0 * std::log2 (1.09), 4.037, 7.037, 12.037, 24.037 })
            {
                const auto ratio = ratioOf (v, fileRate, host);
                const auto outFrames = (std::int64_t) ((double) frames / ratio) - settle;
                double fOut = 0.0;
                const auto y = player.play (tier, v, 1.0, outFrames, &fOut);
                double worst = -400.0, worstHz = 0.0;
                std::vector<float> frame (8192);
                for (std::int64_t at = 0; at + 8192 <= (std::int64_t) y.size(); at += 2048)
                {
                    std::copy (y.begin() + at, y.begin() + at + 8192, frame.begin());
                    // File position of output sample i: the zone start plus (settle + i) · r.
                    if ((double) (settle + at + 8192) * ratio > (double) frames)
                        break;
                    const auto f0 = fAt ((double) zoneStart + (double) (settle + at) * ratio) * fOut;
                    const auto f1 = fAt ((double) zoneStart + (double) (settle + at + 8192) * ratio) * fOut;
                    if (f0 < host / 2.0 && f1 >= host / 2.0)
                        continue;   // the fundamental crosses Nyquist inside the frame
                    const auto db = worstSpurOutsideDb (frame, host, f0, f1);
                    if (db > worst)
                    {
                        worst = db;
                        worstHz = f0;
                    }
                }
                rows.push_back (kit::reported ("aliasing", kit::format ("log sweep, host %s", kit::rateName (host).c_str()),
                                               kit::format ("%s, %+.3f st (r %.4f)", tierName (tier), v, ratio), worst, "dB",
                                               kit::format ("worst frame at %.0f Hz out; steady sines are the gate", worstHz)));
            }
        return rows;
    }

    //==========================================================================
    // Gate 3

    struct Gain
    {
        double host;
        player::Tier tier;
        double db, fIn, fileRate, st;
    };

    std::vector<Gain> gainsOf (double fileRate, double fIn, const std::vector<double>& hosts, std::string* error)
    {
        MemoryFiles files;
        const auto frames = (settle + gainSamples) * 3 + zoneStart + 8192;
        const auto path = files.add ("sine", sineBuffer (fIn, fileRate, frames, 1, 0.5, 0.3), fileRate);

        std::vector<Gain> out;
        for (const auto host : hosts)
        {
            SinePlayer player (files, path, host);
            if (! player.ok)
            {
                *error = player.error;
                return out;
            }
            for (const auto tier : tiers)
                for (const auto st : { 0.0, -12.0 })
                {
                    // Only the sines that reach the band edge or below at this transposition.
                    if (fIn * std::exp2 (st / 12.0) > bandEdge (host) * (1.0 + 1.0e-9))
                        continue;
                    double fOut = 0.0;
                    const auto y = player.play (tier, st, fIn, gainSamples, &fOut);
                    out.push_back ({ host, tier, fundamentalGainDb (y, host, fOut), fIn, fileRate, st });
                }
        }
        return out;
    }
} // namespace

std::vector<Row> aliasing (const Options& o)
{
    const auto hosts = kit::ratesOr (o, o.quick ? std::vector<double> { 44100.0, 48000.0 } : std::vector<double> { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 });
    const auto steps = o.quick ? std::vector<int> { -12, 0, 1, 7, 12, 36 } : std::vector<int> { -24, -12, -1, 0, 1, 4, 7, 12, 24, 36 };
    const auto logSines = o.quick ? 6 : 24;

    std::vector<std::pair<double, double>> cases;
    for (const auto fileRate : { 44100.0, 48000.0, 96000.0 })
        for (const auto f : gateTwoSines (fileRate, logSines))
            cases.emplace_back (fileRate, f);

    std::vector<std::vector<Spur>> results (cases.size());
    std::vector<std::string> errors (cases.size());
    std::vector<kit::Job> jobs;
    for (size_t i = 0; i < cases.size(); ++i)
        jobs.push_back ([&, i]
                        {
                            results[i] = spursOf (cases[i].first, cases[i].second, hosts, steps, true, &errors[i]);
                            return std::vector<Row> {};
                        });
    auto rows = kit::runJobs (jobs, o.jobs);
    for (const auto& e : errors)
        if (! e.empty())
            rows.push_back (kit::gated ("aliasing", "load", "a sine file", 1.0, 0.0, 0.0, 0.0, "", e));

    // The worst spur of each host, tier and class, gated where the NOTES set a threshold.
    std::map<std::tuple<double, int, int>, Spur> worst;
    std::map<std::tuple<double, int, int>, int> counts;
    for (const auto& list : results)
        for (const auto& s : list)
        {
            const auto key = std::make_tuple (s.host, (int) s.tier, s.cls);
            ++counts[key];
            if (! worst.contains (key) || s.db > worst[key].db)
                worst[key] = s;
        }

    for (const auto& [key, s] : worst)
    {
        const auto limit = spurLimit (s.tier, s.cls, s.host);
        const auto group = kit::format ("host %s", kit::rateName (s.host).c_str());
        const auto item = kit::format ("%s, %s", tierName (s.tier), className (s.cls));
        const auto note = kit::format ("worst of %d: file %s, %+.3f st (r %.4f), sine %.0f Hz", counts[key], kit::rateName (s.fileRate).c_str(), s.v,
                                       s.ratio, s.fIn);
        if (std::isnan (limit))
            rows.push_back (kit::reported ("aliasing", group, item, s.db, "dB", note));
        else
            rows.push_back (kit::gated ("aliasing", group, item, s.db, limit, -std::numeric_limits<double>::infinity(), limit, "dB", note));
    }

    // The log sweep at 48 kHz, reported.
    auto sweep = sweepRows (48000.0, o.quick);
    rows.insert (rows.end(), sweep.begin(), sweep.end());
    return rows;
}

std::vector<Row> passband (const Options& o)
{
    const auto hosts = kit::ratesOr (o, o.quick ? std::vector<double> { 48000.0 } : std::vector<double> { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 });
    const auto count = o.quick ? 12 : 60;
    const auto files = o.quick ? std::vector<double> { 44100.0, 96000.0 } : std::vector<double> { 44100.0, 48000.0, 96000.0 };

    // Sines up to min (0.45 · fileRate, b · 2) so the −12 st rows reach the band edge, and the 0 st rows stop at b.
    const auto topBand = bandEdge (*std::max_element (hosts.begin(), hosts.end()));
    std::vector<std::pair<double, double>> cases;
    for (const auto fileRate : files)
    {
        const auto top = std::min (0.45 * fileRate, 2.0 * topBand);
        for (int i = 0; i < count; ++i)
            cases.emplace_back (fileRate, 20.0 * std::pow (top / 20.0, (double) i / (count - 1)));
    }

    std::vector<std::vector<Gain>> results (cases.size());
    std::vector<std::string> errors (cases.size());
    std::vector<kit::Job> jobs;
    for (size_t i = 0; i < cases.size(); ++i)
        jobs.push_back ([&, i]
                        {
                            results[i] = gainsOf (cases[i].first, cases[i].second, hosts, &errors[i]);
                            return std::vector<Row> {};
                        });
    auto rows = kit::runJobs (jobs, o.jobs);
    for (const auto& e : errors)
        if (! e.empty())
            rows.push_back (kit::gated ("passband", "load", "a sine file", 1.0, 0.0, 0.0, 0.0, "", e));

    for (const auto host : hosts)
        for (const auto tier : tiers)
        {
            const Gain* lo = nullptr;
            const Gain* hi = nullptr;
            int n = 0;
            for (const auto& list : results)
                for (const auto& g : list)
                    if (juce::exactlyEqual (g.host, host) && g.tier == tier)
                    {
                        ++n;
                        if (lo == nullptr || g.db < lo->db)
                            lo = &g;
                        if (hi == nullptr || g.db > hi->db)
                            hi = &g;
                    }
            if (lo == nullptr)
                continue;

            const auto group = kit::format ("host %s", kit::rateName (host).c_str());
            const auto where = [] (const Gain& g) { return kit::format ("file %s, %+.0f st, sine %.0f Hz", kit::rateName (g.fileRate).c_str(), g.st, g.fIn); };
            const auto inf = std::numeric_limits<double>::infinity();
            if (tier == player::Tier::draft)
            {
                rows.push_back (kit::gated ("passband", group, "Draft, lowest gain", lo->db, -3.0, -3.0, inf, "dB", kit::format ("of %d; ", n) + where (*lo)));
                rows.push_back (kit::reported ("passband", group, "Draft, highest gain", hi->db, "dB", where (*hi)));
                continue;
            }
            const auto limit = tier == player::Tier::standard ? 0.05 : 0.001;
            rows.push_back (kit::gated ("passband", group, kit::format ("%s, lowest gain", tierName (tier)), lo->db, 0.0, -limit, limit, "dB",
                                        kit::format ("of %d; ", n) + where (*lo)));
            rows.push_back (kit::gated ("passband", group, kit::format ("%s, highest gain", tierName (tier)), hi->db, 0.0, -limit, limit, "dB", where (*hi)));
        }
    return rows;
}

} // namespace agate::measure
