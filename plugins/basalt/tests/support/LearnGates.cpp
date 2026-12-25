// Learn's gate (PLAN.md, Learn; src/dsp/learn/NOTES.md): a capture through the chain, the solve,
// and the same audio rendered at the Threshold it found. The committed excerpts in CI, the full
// corpus locally. The listening kit renders with the same parts.

#include "support/GateKit.h"

#include "support/Corpus.h"

#include "dsp/chain/BasaltChain.h"
#include "dsp/learn/LearnSolver.h"
#include "plugin/FactoryPresets.h"
#include "plugin/PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <stdexcept>

namespace basalt::measure
{

using namespace kit;

namespace
{
    struct Pass
    {
        Channels main;
        int latency = 0;
    };

    bool isMidSide (StereoMode m) { return m == StereoMode::mid || m == StereoMode::side || m == StereoMode::midSide; }

    /** The audio on the side chain, a constant probe on the main bus (in M and in S for those modes): its gain is the reduction. */
    Pass run (dsp::BasaltChain& chain, dsp::ChainSettings s, const Excerpt& e, bool capture)
    {
        constexpr int block = 512;
        chain.prepare (e.rate, block, 2, s.latency);
        s.key = KeySource::external;
        const auto n = (int) e.audio[0].size(), latency = dsp::BasaltChain::latencySamples (s.latency, e.rate);

        Pass p { { carrier (n + latency, probeAmplitude), carrier (n + latency, probeAmplitude) }, latency };
        if (isMidSide (s.stereo))
        {
            for (auto& v : p.main[0])
                v *= 2.0f;
            std::fill (p.main[1].begin(), p.main[1].end(), 0.0f);
        }
        Channels key = e.audio;
        for (auto& ch : key)
            ch.resize ((size_t) (n + latency), 0.0f);
        if (key.size() == 1)
            key.push_back (key[0]);
        if (capture)
            chain.capture().request();
        for (int at = 0; at < n + latency; at += block)
        {
            const auto count = std::min (block, n + latency - at);
            if (at + count >= n + latency)
                chain.capture().finishEarly();
            std::array<float*, 2> m { p.main[0].data() + at, p.main[1].data() + at };
            std::array<const float*, 2> k { key[0].data() + at, key[1].data() + at };
            chain.process (m.data(), 2, count, s, k.data(), 2);
        }
        return p;
    }

    /**
        The mean reduction over the louder half of the milliseconds the detector hears, or the lift over
        the quieter half above Floor: the manual's sentence, read from the audio and apart from the solver.
    */
    double renderedMean (dsp::BasaltChain& chain, const Excerpt& e, dsp::ChainSettings s, double* highest = nullptr)
    {
        const auto lifts = runningModel (s.model) == Model::upward;
        const auto midSide = isMidSide (s.stereo);
        const auto out = run (chain, s, e, false);
        s.listen = Listen::key;
        const auto heard = run (chain, s, e, false);

        struct Frame { double level, reduction; };
        std::vector<Frame> frames;
        std::vector<double> all;
        const auto n = (int) e.audio[0].size(), length = (int) std::lround (0.001 * e.rate);
        for (int from = 0; from + length <= n; from += length)
        {
            Frame f { -400.0, 0.0 };
            for (size_t c = 0; c < 2; ++c)
            {
                if ((s.stereo == StereoMode::mid && c == 1) || (s.stereo == StereoMode::side && c == 0))
                    continue;
                auto square = 0.0;
                for (int i = from + heard.latency; i < from + heard.latency + length; ++i)
                    square += std::pow ((double) heard.main[c][(size_t) i], 2.0);
                f.level = std::max (f.level, dynamics::meanSquareDb (square / length));
            }
            for (int i = from + out.latency; i < from + out.latency + length; ++i)
            {
                const auto l = (double) out.main[0][(size_t) i], r = (double) out.main[1][(size_t) i];
                const auto a = -dbOf (std::abs (midSide ? 0.5 * (l + r) : l) / probeAmplitude), b = -dbOf (std::abs (midSide ? 0.5 * (l - r) : r) / probeAmplitude);
                f.reduction += (lifts ? -std::min (a, b) : std::max (a, b)) / length;
            }
            all.push_back (f.reduction);
            if (! lifts || f.level > s.floorDb)
                frames.push_back (f);
        }

        std::stable_sort (frames.begin(), frames.end(), [lifts] (const Frame& a, const Frame& b) { return lifts ? a.level < b.level : a.level > b.level; });
        frames.resize ((frames.size() + 1) / 2);
        // A track silent for most of the capture: the half that counts never reaches into digital silence.
        while (! lifts && ! frames.empty() && frames.back().level <= dynamics::meanSquareDb (0.0))
            frames.pop_back();
        if (highest != nullptr)
            *highest = percentile (all, 95.0);
        auto sum = 0.0;
        for (const auto& f : frames)
            sum += f.reduction;
        return frames.empty() ? 0.0 : sum / (double) frames.size();
    }

    struct Learned
    {
        dsp::LearnResult result;
        double rendered = 0.0;      // the mean the audio gets at the Threshold found
        double replayed = 0.0;      // the solve's own figure there
        int runs = 0;
    };

    Learned learn (const Excerpt& e, dsp::ChainSettings s, double targetDb)
    {
        dsp::BasaltChain chain;
        run (chain, s, e, true);

        dsp::LearnTask task;
        task.engine = dsp::engineFor (s.model, s.vcaDetector);
        task.params = dsp::BasaltChain::paramsFor (s);
        task.lookaheadMs = s.lookaheadMs;
        task.targetDb = targetDb;
        dsp::LearnSolver solver (chain.capture().captured(), chain.capture().info(), task);

        Learned l;
        l.result = solver.solve();
        if (l.result.outcome != dsp::LearnOutcome::solved)
            return l;
        s.thresholdDb = std::round (100.0 * l.result.thresholdDb) / 100.0;
        l.replayed = l.result.reductionDb;
        l.rendered = renderedMean (chain, e, s);
        return l;
    }

    dsp::ChainSettings settingsFor (const Settings& s)
    {
        dsp::ChainSettings c;
        c.model = s.model;
        c.vcaDetector = s.vcaDetector;
        c.thresholdDb = s.thresholdDb;
        c.inverseRatio = std::isinf (s.ratio) ? 0.0 : 1.0 / s.ratio;
        c.kneeDb = s.kneeDb;
        c.attackMs = s.attackMs;
        c.releaseMs = s.releaseMs;
        c.autoRelease = s.autoRelease;
        c.rangeDb = s.rangeDb;
        c.floorDb = s.floorDb;
        c.lookaheadMs = s.lookaheadMs;
        c.stereo = s.stereo;
        c.link = s.linkPercent / 100.0;
        c.keyEq = { ! params::isKeyHpfOff ((float) s.keyHpfHz), s.keyHpfHz, ! params::isKeyLpfOff ((float) s.keyLpfHz), s.keyLpfHz, s.keyBellHz, s.keyBellDb, s.keyBellQ };
        return c;
    }
}

std::vector<Row> learn (const Options& o)
{
    const auto dir = o.corpusDir.empty() ? defaultCorpusDir() : o.corpusDir;
    const auto names = excerptNames (dir);
    if (names.empty())
        return { gated ("learn", "corpus", "excerpts.tsv in " + dir, 0.0, 1.0, 1.0, 1.0e9, "excerpts", "not found") };

    const auto targets = o.quick ? std::vector<double> { 3.0 } : std::vector<double> { 1.0, 3.0, 6.0, 12.0 };
    std::vector<Job> jobs;
    for (const auto model : o.model ? std::vector<Model> { *o.model } : offeredModels())
        for (const auto detector : detectorsFor (o, model))
            for (const auto target : targets)
                for (const auto& name : names)
                    jobs.push_back ([=, &o]
                    {
                        const auto e = loadExcerpt (dir, name);
                        auto s = o.base;
                        s.model = model;
                        s.vcaDetector = detector;
                        const auto group = format ("%s, Target %g dB", modelLabel (model, detector).c_str(), target);
                        if (! e)
                            return std::vector<Row> { gated ("learn", group, name, std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0, 0.0, "dB", "could not be read") };
                        const auto l = learn (*e, settingsFor (s), target);
                        using Outcome = dsp::LearnOutcome;
                        if (l.result.outcome != Outcome::solved)
                        {
                            const auto note = l.result.outcome == Outcome::tooQuiet  ? format ("%.2f s over -60 dBFS: Threshold stays", l.result.soundingSeconds)
                                              : l.result.outcome == Outcome::tooMuch ? std::string ("every Threshold gives more: it stays")
                                                                                     : std::string ("out of reach: Threshold stays");
                            // The snare's hits ring for less than Learn needs; a high Target may be past a gentle curve.
                            const auto expected = (l.result.outcome == Outcome::tooQuiet && name == "albumdb-extraordinary-snare")
                                                  || (l.result.outcome == Outcome::outOfReach && target > 3.0);
                            if (expected)
                                return std::vector<Row> { reported ("learn", group, name, l.result.reductionDb, target, "dB", note) };
                            return std::vector<Row> { gated ("learn", group, name, std::numeric_limits<double>::quiet_NaN(), target, target - 1.0, target + 1.0, "dB", note) };
                        }
                        return std::vector<Row> { gated ("learn", group, name, l.rendered, target, target - 1.0, target + 1.0, "dB",
                                                         format ("Threshold %.1f dB; the replay read %.2f", l.result.thresholdDb, l.replayed)) };
                    });
    return runJobs (jobs, o.jobs);
}

//==============================================================================
namespace
{
    /** BS.1770-5 integrated loudness, gated, of one or two channels at any rate (LUFS); -inf with nothing over the gate. */
    double integratedLufs (const Channels& x, double rate)
    {
        struct Biquad
        {
            double b0, b1, b2, a1, a2, s1 = 0.0, s2 = 0.0;
            double process (double in)
            {
                const auto y = b0 * in + s1;
                s1 = b1 * in - a1 * y + s2;
                s2 = b2 * in - a2 * y;
                return y;
            }
        };
        const auto shelf = [rate]
        {
            const auto k = std::tan (std::numbers::pi * 1681.974450955533 / rate), q = 0.7071752369554196;
            const auto vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416), a0 = 1.0 + k / q + k * k;
            return Biquad { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        };
        const auto highPass = [rate]
        {
            const auto k = std::tan (std::numbers::pi * 38.13547087602444 / rate), q = 0.5003270373238773, a0 = 1.0 + k / q + k * k;
            return Biquad { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        };

        // 400 ms blocks, one every 100 ms.
        const auto hop = (size_t) std::lround (0.1 * rate);
        std::vector<double> hops (x[0].size() / hop, 0.0);
        for (const auto& ch : x)
        {
            auto a = shelf();
            auto b = highPass();
            for (size_t i = 0; i < hops.size() * hop; ++i)
            {
                const auto y = b.process (a.process (ch[i]));
                hops[i / hop] += y * y / (double) hop;
            }
        }
        std::vector<double> blocks;
        for (size_t i = 0; i + 4 <= hops.size(); ++i)
            blocks.push_back (0.25 * (hops[i] + hops[i + 1] + hops[i + 2] + hops[i + 3]));

        const auto lufs = [] (double power) { return -0.691 + 10.0 * std::log10 (std::max (power, 1.0e-30)); };
        const auto gatedMean = [&] (double gate)
        {
            auto sum = 0.0;
            auto count = 0;
            for (const auto p : blocks)
                if (lufs (p) > gate)
                {
                    sum += p;
                    ++count;
                }
            return count > 0 ? sum / count : 0.0;
        };
        const auto absolute = gatedMean (-70.0);
        return absolute > 0.0 ? lufs (gatedMean (std::max (lufs (absolute) - 10.0, -70.0))) : -std::numeric_limits<double>::infinity();
    }

    double peakOf (const Channels& x)
    {
        auto peak = 0.0;
        for (const auto& ch : x)
            for (const auto v : ch)
                peak = std::max (peak, (double) std::abs (v));
        return peak;
    }

    void scale (Channels& x, double db)
    {
        const auto gain = (float) std::pow (10.0, db / 20.0);
        for (auto& ch : x)
            for (auto& v : ch)
                v *= gain;
    }

    /** What brings a passage to -18 LUFS, or to a -3 dBFS peak where that comes first: a track as it arrives. */
    double arrivalGainDb (const Excerpt& e) { return std::min (-18.0 - integratedLufs (e.audio, e.rate), -3.0 - dbOf (peakOf (e.audio))); }

    /** The passage through the main bus, the latency taken off. */
    Channels rendered (const Excerpt& e, const dsp::ChainSettings& s, double* makeUpDb = nullptr)
    {
        constexpr int block = 512;
        dsp::BasaltChain chain;
        const auto channels = (int) e.audio.size();
        chain.prepare (e.rate, block, channels, s.latency);
        const auto latency = dsp::BasaltChain::latencySamples (s.latency, e.rate);
        auto x = e.audio;
        for (auto& ch : x)
            ch.resize (ch.size() + (size_t) latency, 0.0f);
        const auto n = (int) x[0].size();
        for (int at = 0; at < n; at += block)
        {
            std::array<float*, 2> m { x[0].data() + at, x[(size_t) (channels - 1)].data() + at };
            chain.process (m.data(), channels, std::min (block, n - at), s);
        }
        for (auto& ch : x)
            ch.erase (ch.begin(), ch.begin() + latency);
        if (makeUpDb != nullptr)
            *makeUpDb = chain.status().autoGainDb.load();
        return x;
    }

    /** The output's loudness against the input's, LU. */
    double loudnessChange (const Excerpt& e, const dsp::ChainSettings& s, double* makeUpDb = nullptr, double* peakDb = nullptr)
    {
        const auto x = rendered (e, s, makeUpDb);
        if (peakDb != nullptr)
            *peakDb = dbOf (peakOf (x));
        return integratedLufs (x, e.rate) - integratedLufs (e.audio, e.rate);
    }

    /** Every passage of the tier asked for: the committed excerpts, or the full tier's halves. */
    struct Material
    {
        std::string tier;
        std::vector<Passage> passages;      // empty: the excerpts
        std::vector<std::string> excerpts;
        std::string dir;

        size_t size() const { return passages.empty() ? excerpts.size() : passages.size(); }
        std::optional<Excerpt> load (size_t i) const { return passages.empty() ? loadExcerpt (dir, excerpts[i]) : loadPassage (dir, passages[i]); }
    };

    Material materialFor (const Options& o)
    {
        const auto committed = defaultCorpusDir();
        if (o.fullTier.empty())
            return { "the committed excerpts", {}, excerptNames (committed), committed };
        Material m { "the full tier, " + o.fullTier, {}, {}, fullCorpusDir() };
        for (auto& p : fullPassages (m.dir, committed))
            if (o.fullTier == "all" || p.heldOut == (o.fullTier == "held-out"))
                m.passages.push_back (p);
        return m;
    }
}

std::vector<Row> loudnessSelfTest()
{
    const auto dbfs = [] (double db) { return std::pow (10.0, db / 20.0); };
    std::vector<Row> rows;
    const auto add = [&rows] (const std::string& item, const Channels& x, double rate, double expected, double margin)
    {
        rows.push_back (gated ("selftest", "integrated loudness", item, integratedLufs (x, rate), expected, expected - margin, expected + margin, "LUFS", ""));
    };
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto n = (int) (5.0 * rate);
        // BS.1770-5's own calibration, and EBU Tech 3341's case 1.
        add (format ("997 Hz at 0 dBFS on one channel, %g kHz", rate / 1000.0), { sine (997.0, n, rate, 1.0), silence (n) }, rate, -3.01, 0.02);
        add (format ("1 kHz at -23 dBFS on both, %g kHz", rate / 1000.0), { sine (1000.0, n, rate, dbfs (-23.0)), sine (1000.0, n, rate, dbfs (-23.0)) }, rate, -23.0, 0.05);
    }

    // Tech 3341's gating cases 3 and 4, shortened: only the -23 dBFS part counts, with the relative gate and with the absolute one.
    const auto sequence = [&dbfs] (std::initializer_list<std::pair<double, double>> parts)
    {
        Samples x;
        for (const auto& [db, seconds] : parts)
        {
            const auto tone = sine (1000.0, (int) (seconds * 48000.0), 48000.0, dbfs (db));
            x.insert (x.end(), tone.begin(), tone.end());
        }
        return Channels { x, x };
    };
    add ("-36, -23, -36 dBFS: the relative gate", sequence ({ { -36.0, 5.0 }, { -23.0, 30.0 }, { -36.0, 5.0 } }), 48000.0, -23.0, 0.1);
    add ("-72, -36, -23, -36, -72 dBFS: and the absolute one", sequence ({ { -72.0, 5.0 }, { -36.0, 5.0 }, { -23.0, 30.0 }, { -36.0, 5.0 }, { -72.0, 5.0 } }), 48000.0, -23.0, 0.1);
    return rows;
}

std::vector<Row> learnCorpus (const Options& o)
{
    const auto m = materialFor (o);
    if (m.size() == 0)
        return { gated ("corpuslearn", m.tier, "passages in " + m.dir, 0.0, 1.0, 1.0, 1.0e9, "", "not fetched (tools/corpus/fetch.sh)") };

    // Make-up is a plain gain after the cell, so one render gives the error at any reference.
    const std::vector<double> sweptReferences { -24.0, -22.0, -20.0, -19.0, -18.0, -17.0, -16.0, -15.0, -14.0, -13.0, -12.0, -10.0, -8.0 };

    struct Reading
    {
        std::string category;
        double error = 0.0, loudness = 0.0, makeUp = 0.0;
        std::vector<double> otherReferences;    // the make-up at each of sweptReferences
        bool solved = false, outOfReach = false, tooMuch = false;
    };

    std::vector<Row> rows;
    for (const auto model : o.model ? std::vector<Model> { *o.model } : offeredModels())
        for (const auto detector : detectorsFor (o, model))
        {
            auto s = o.base;
            s.model = model;
            s.vcaDetector = detector;
            std::vector<Reading> readings (m.size());
            std::vector<Job> jobs;
            for (size_t i = 0; i < m.size(); ++i)
                jobs.push_back ([&, i]
                {
                    if (const auto e = m.load (i))
                    {
                        auto& r = readings[i];
                        const auto l = learn (*e, settingsFor (s), s.targetDb);
                        r.category = e->category;
                        r.solved = l.result.outcome == dsp::LearnOutcome::solved;
                        r.outOfReach = l.result.outcome == dsp::LearnOutcome::outOfReach;
                        r.tooMuch = l.result.outcome == dsp::LearnOutcome::tooMuch;
                        if (r.solved)
                        {
                            r.error = l.rendered - s.targetDb;
                            auto c = settingsFor (s);
                            c.thresholdDb = l.result.thresholdDb;
                            c.autoGain = true;
                            r.loudness = loudnessChange (*e, c, &r.makeUp);
                            const auto curve = dsp::makeEngine (dsp::engineFor (c.model, c.vcaDetector));
                            const auto params = dsp::BasaltChain::paramsFor (c);
                            for (const auto reference : sweptReferences)
                                r.otherReferences.push_back (curve->staticReduction (params, reference));
                        }
                    }
                    return std::vector<Row> {};
                });
            runJobs (jobs, o.jobs);

            const auto group = format ("%s, Target %g dB, %s", modelLabel (model, detector).c_str(), s.targetDb, m.tier.c_str());
            std::vector<double> errors, loudness;
            std::map<std::string, std::vector<double>> byCategory;
            const auto furthest = std::max_element (readings.begin(), readings.end(), [] (const Reading& a, const Reading& b) { return std::abs (a.error) < std::abs (b.error); });
            const auto at = (size_t) (furthest - readings.begin());
            const auto worstName = m.passages.empty() ? m.excerpts[at] : m.passages[at].id;
            auto within = 0, outOfReach = 0, tooMuch = 0, solved = 0;
            for (const auto& r : readings)
            {
                outOfReach += r.outOfReach ? 1 : 0;
                tooMuch += r.tooMuch ? 1 : 0;
                if (! r.solved)
                    continue;
                ++solved;
                within += std::abs (r.error) <= 1.0 ? 1 : 0;
                errors.push_back (std::abs (r.error));
                loudness.push_back (r.loudness);
                byCategory[r.category].push_back (r.loudness);
            }
            const auto share = 100.0 * within / std::max (solved, 1);
            rows.push_back (gated ("corpuslearn", group, "8 s captures within 1 dB of Target", share, 90.0, 90.0, 100.0, "%",
                                   format ("%d solved, %d out of reach, %d over at any Threshold, %d too quiet; |error| median %.3f, 95 %% %.3f, worst %.3f dB (%s)", solved, outOfReach, tooMuch,
                                           (int) m.size() - solved - outOfReach - tooMuch, percentile (errors, 50.0), percentile (errors, 95.0), percentile (errors, 100.0), worstName.c_str())));
            std::string categories;
            for (const auto& [name, values] : byCategory)
                categories += format ("%s%s %+.1f", categories.empty() ? "" : ", ", name.c_str(), percentile (values, 50.0));
            const auto median = percentile (loudness, 50.0);
            const auto note = format ("10 to 90 %%: %+.1f ... %+.1f LU; medians: %s", percentile (loudness, 10.0), percentile (loudness, 90.0), categories.c_str());
            // PLAN.md gates it at the default settings, which are Clean's.
            rows.push_back (model == Model::clean ? gated ("corpuslearn", group, "Auto Gain: output against input loudness, median", median, 0.0, -1.5, 1.5, "LU", note)
                                                  : reported ("corpuslearn", group, "Auto Gain: output against input loudness, median", median, 0.0, "LU", note));

            for (size_t k = 0; k < sweptReferences.size(); ++k)
            {
                std::vector<double> moved;
                for (const auto& r : readings)
                    if (r.solved)
                        moved.push_back (r.loudness - r.makeUp + r.otherReferences[k]);
                rows.push_back (reported ("corpuslearn", group, format ("Auto Gain with its reference at %g dB, median", sweptReferences[k]), percentile (moved, 50.0), 0.0, "LU",
                                          format ("10 to 90 %%: %+.1f ... %+.1f LU", percentile (moved, 10.0), percentile (moved, 90.0))));
            }
        }
    return rows;
}

namespace
{
    /** What a preset is for, as the corpus sorts it (tools/corpus/README.md). */
    std::vector<std::string> usesOf (const std::string& category, const std::string& name)
    {
        if (name == "Lead vocal" || name == "Rap" || name == "Soft lead" || name == "Backing stack")
            return { "vocal" };
        if (name == "Podcast")
            return { "speech" };
        if (name == "Kick punch")
            return { "kick" };
        if (name == "Snare crack")
            return { "snare" };
        if (name == "Overheads")
            return { "overheads" };
        if (name == "Acoustic guitar")
            return { "acoustic-guitar" };
        if (name == "Electric guitar")
            return { "electric-guitar", "electric-guitar-amp" };
        if (name == "Clean picking")
            return { "electric-guitar-di" };
        if (name == "Piano")
            return { "piano" };
        if (category == "Bass")
            return { "bass" };
        if (category == "Bus" || category == "Master" || name == "Everything up" || name == "Hot edge" || name == "Pump")
            return { "mix" };
        if (category == "Creative" || name == "Drum bus")
            return { "kick", "snare", "overheads" };
        return { "vocal", "bass", "acoustic-guitar", "electric-guitar-amp", "snare", "kick", "mix" };
    }
}

std::vector<Row> presetReport (const Options& o)
{
    const auto m = materialFor (o);
    std::vector<std::optional<Excerpt>> material (m.size());
    std::vector<Job> loads;
    for (size_t i = 0; i < m.size(); ++i)
        loads.push_back ([&, i]
        {
            if (auto e = m.load (i))
            {
                if (const auto gain = arrivalGainDb (*e); std::isfinite (gain))
                {
                    scale (e->audio, gain);
                    material[i] = std::move (e);
                }
            }
            return std::vector<Row> {};
        });
    runJobs (loads, o.jobs);

    BasaltProcessor processor;
    const auto format_ = presetFormat();
    std::vector<Row> rows;
    for (int i = 0; i < (int) format_.factory.size(); ++i)
    {
        const auto& preset = format_.factory[(size_t) i];
        processor.getPresets().load (i);
        const auto settings = processor.readSettings();
        const auto target = (double) processor.getState().getRawParameterValue (params::target)->load();
        const auto uses = usesOf (preset.category.toStdString(), preset.name.toStdString());

        struct Reading
        {
            bool solved = false;
            double threshold = 0.0, mean = 0.0, highest = 0.0, loudness = 0.0, peak = 0.0;
        };
        std::vector<Reading> readings (material.size());
        std::vector<size_t> meant;
        for (size_t k = 0; k < material.size(); ++k)
            if (material[k] && std::find (uses.begin(), uses.end(), material[k]->category) != uses.end())
                meant.push_back (k);

        // At most 24 passages a preset (8 quick), spread over what there is.
        std::vector<Job> jobs;
        const auto most = std::min (meant.size(), (size_t) (o.quick ? 8 : 24));
        for (size_t j = 0; j < most; ++j)
            jobs.push_back ([&, k = meant[j * meant.size() / most]]
            {
                auto& r = readings[k];
                const auto l = learn (*material[k], settings, target);
                r.solved = l.result.outcome == dsp::LearnOutcome::solved;
                r.threshold = l.result.thresholdDb;
                dsp::BasaltChain chain;
                auto cell = settings;       // the reduction alone, wet
                cell.autoGain = false;
                cell.gainDb = cell.outputDb = 0.0;
                cell.mix = 1.0;
                cell.character = CharacterMode::off;
                r.mean = renderedMean (chain, *material[k], cell, &r.highest);
                r.loudness = loudnessChange (*material[k], settings, nullptr, &r.peak);
                return std::vector<Row> {};
            });
        const auto passages = (int) jobs.size();
        runJobs (jobs, o.jobs);

        std::vector<double> thresholds, means, highest, loudness, peaks;
        for (const auto& r : readings)
            if (r.solved)
            {
                thresholds.push_back (r.threshold);
                means.push_back (r.mean);
                highest.push_back (r.highest);
                loudness.push_back (r.loudness);
                peaks.push_back (r.peak);
            }
        const auto group = (preset.category + " / " + preset.name).toStdString();
        if (thresholds.empty())
        {
            rows.push_back (reported ("presets", group, "passages solved", 0.0, passages, "", "no figure"));
            continue;
        }
        rows.push_back (reported ("presets", group, "Learn's Threshold, median", percentile (thresholds, 50.0), settings.thresholdDb, "dBFS",
                                  format ("%d of %d passages; the preset's Threshold gives %.1f dB in the median (%.1f ... %.1f) for Target %g, %.1f dB at the 95th percentile; loudness %+.1f LU (%+.1f ... %+.1f), peak to %+.1f dBFS",
                                          (int) thresholds.size(), passages, percentile (means, 50.0), percentile (means, 10.0), percentile (means, 90.0), target, percentile (highest, 50.0),
                                          percentile (loudness, 50.0), percentile (loudness, 10.0), percentile (loudness, 90.0), percentile (peaks, 100.0))));
    }
    return rows;
}

//==============================================================================
namespace
{
    void writeWav (const juce::File& file, const Channels& audio, double rate)
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out (file.createOutputStream());
        const auto options = juce::AudioFormatWriterOptions {}.withSampleRate (rate).withNumChannels ((int) audio.size()).withBitsPerSample (32)
                                .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = out != nullptr ? juce::WavAudioFormat().createWriterFor (out, options) : nullptr;
        if (writer == nullptr)
            throw std::runtime_error ("cannot write " + file.getFullPathName().toStdString());
        std::vector<const float*> channels;
        for (const auto& c : audio)
            channels.push_back (c.data());
        writer->writeFromFloatArrays (channels.data(), (int) channels.size(), (int) audio[0].size());
    }
}

std::vector<Row> listeningKit (const Options& o)
{
    if (o.outDir.empty())
        throw std::runtime_error ("listen needs --out DIR");
    const auto root = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (o.outDir));
    const auto dir = o.corpusDir.empty() ? defaultCorpusDir() : o.corpusDir;

    // Read once: the jobs share them.
    BasaltProcessor processor;
    struct Preset
    {
        std::string name, category;
        dsp::ChainSettings settings;
    };
    std::vector<Preset> presets;
    const auto factory = presetFormat().factory;
    for (int i = 0; i < (int) factory.size(); ++i)
    {
        processor.getPresets().load (i);
        presets.push_back ({ factory[(size_t) i].name.toStdString(), factory[(size_t) i].category.toStdString(), processor.readSettings() });
    }

    std::vector<Job> jobs;
    for (const auto& name : excerptNames (dir))
        jobs.push_back ([&, name]
        {
            auto e = loadExcerpt (dir, name);
            const auto folder = root.getChildFile (juce::String (name));
            if (! e || folder.createDirectory().failed())
                throw std::runtime_error ("cannot read or write " + name);
            scale (e->audio, arrivalGainDb (*e));
            writeWav (folder.getChildFile ("00-source.wav"), e->audio, e->rate);
            const auto loudness = integratedLufs (e->audio, e->rate);

            std::vector<Row> rows;
            const auto write = [&] (const std::string& file, const dsp::ChainSettings& s, bool matched, const std::string& note)
            {
                auto x = rendered (*e, s);
                const auto change = integratedLufs (x, e->rate) - loudness;
                if (matched)
                    scale (x, -change);
                writeWav (folder.getChildFile (juce::String (file).replaceCharacters (" /", "--")), x, e->rate);
                rows.push_back (reported ("listen", name, file, change, 0.0, "LU", note + format ("; peak %+.1f dBFS as written", dbOf (peakOf (x)))));
            };

            for (const auto target : { 3.0, 6.0 })
                for (const auto model : offeredModels())
                    for (const auto detector : detectorsFor (o, model))
                    {
                        Settings plain;
                        plain.model = model;
                        plain.vcaDetector = detector;
                        auto s = settingsFor (plain);
                        const auto l = learn (*e, s, target);
                        if (l.result.outcome != dsp::LearnOutcome::solved)
                            continue;
                        s.thresholdDb = l.result.thresholdDb;
                        write (format ("model-%.0fdB-%s.wav", target, modelLabel (model, detector).c_str()), s, true, format ("Threshold %.1f dBFS", s.thresholdDb));
                    }

            for (const auto& [mode, label] : { std::pair { CharacterMode::warm, "warm" }, std::pair { CharacterMode::iron, "iron" }, std::pair { CharacterMode::edge, "edge" } })
                for (const auto drive : { 6.0, 12.0, 24.0 })
                    for (const auto matched : { false, true })
                    {
                        dsp::ChainSettings s;
                        s.inverseRatio = 1.0;
                        s.character = mode;
                        s.driveDb = drive;
                        write (format ("character-%s-drive%02.0f%s.wav", label, drive, matched ? "-matched" : ""), s, matched, "nothing compressed");
                    }

            // Warm's bias falls slowly, so what is soft right after something loud comes out quieter (Settled 96).
            {
                auto loudSoft = *e;
                const auto section = (int) std::lround (1.5 * e->rate), ramp = (int) std::lround (0.005 * e->rate);
                const auto softness = std::pow (10.0, -30.0 / 20.0);
                std::vector<float> loud (e->audio[0].size());       // 1 in the loud stretches, 0 in the soft ones
                for (size_t i = 0; i < loud.size(); ++i)
                {
                    const auto in = (int) i % section;
                    const auto step = std::min (1.0f, (float) in / (float) ramp);
                    loud[i] = (int) i / section % 2 == 0 ? (i < (size_t) section ? 1.0f : step) : 1.0f - step;
                }
                for (auto& c : loudSoft.audio)
                    for (size_t i = 0; i < c.size(); ++i)
                        c[i] *= (float) (softness + (1.0 - softness) * loud[i]);
                writeWav (folder.getChildFile ("tails-source.wav"), loudSoft.audio, e->rate);

                for (const auto drive : { 12.0, 24.0 })
                {
                    dsp::ChainSettings s;
                    s.inverseRatio = 1.0;
                    s.character = CharacterMode::warm;
                    s.driveDb = drive;
                    const auto warm = rendered (loudSoft, s);
                    auto even = warm;       // the soft stretches as they come out with nothing loud before them: as they went in
                    for (size_t c = 0; c < even.size(); ++c)
                        for (size_t i = 0; i < std::min (even[c].size(), loud.size()); ++i)
                            even[c][i] = loudSoft.audio[c][i] + loud[i] * (even[c][i] - loudSoft.audio[c][i]);

                    auto worst = 0.0;       // over the first 100 ms of a soft stretch, past the ramp
                    for (size_t from = (size_t) section; from + (size_t) section <= loud.size(); from += 2 * (size_t) section)
                    {
                        auto before = 0.0, through = 0.0;     // the source's part of what comes out, not the bias settling under it
                        for (size_t c = 0; c < warm.size(); ++c)
                            for (auto i = from + 2 * (size_t) ramp; i < from + (size_t) std::lround (0.1 * e->rate); ++i)
                            {
                                before += (double) loudSoft.audio[c][i] * loudSoft.audio[c][i];
                                through += (double) warm[c][i] * loudSoft.audio[c][i];
                            }
                        if (before > 1.0e-9)
                            worst = std::min (worst, 20.0 * std::log10 (std::max (through / before, 1.0e-6)));
                    }
                    const auto file = format ("tails-warm-drive%02.0f", drive);
                    writeWav (folder.getChildFile (juce::String (file + ".wav")), warm, e->rate);
                    writeWav (folder.getChildFile (juce::String (file + "-even.wav")), even, e->rate);
                    rows.push_back (reported ("listen", name, file + ".wav", worst, 0.0, "dB", "not a loudness: the soft stretches' gain over their first 100 ms, at worst"));
                }
            }

            for (const auto& p : presets)
            {
                const auto uses = usesOf (p.category, p.name);
                const auto kind = e->category.rfind ("mix", 0) == 0 ? std::string ("mix") : e->category;
                if (std::find (uses.begin(), uses.end(), kind) != uses.end())
                    write ("preset-" + p.name + ".wav", p.settings, false, p.category);
            }
            return rows;
        });
    auto rows = runJobs (jobs, o.jobs);

    juce::String readme;
    readme << "# Basalt listening kit\n\n"
           << "Written by `BasaltMeasure listen`. Each committed excerpt (`plugins/basalt/tests/corpus`, CC BY 4.0, see its\n"
           << "`ATTRIBUTION.md`) at -18 LUFS or a -3 dBFS peak, whichever comes first (`00-source.wav`), then:\n\n"
           << "- `model-3dB-*`, `model-6dB-*`: every model at the defaults, its Threshold learned for that Target. Brought\n"
           << "  back to the source's loudness, so what you hear is the movement.\n"
           << "- `character-*`: Character alone, nothing compressed. As it comes out, and `-matched` to the source's loudness:\n"
           << "  the first answers whether Drive changes the level too much, the second what the colour is.\n"
           << "- `tails-*`: does Warm hold soft notes down after loud ones? The excerpt in stretches of 1.5 s, in turn as it is\n"
           << "  and 30 dB softer (`tails-source.wav`), through Warm; `-even` is the same with the soft stretches at their own level.\n"
           << "- `preset-*`: the presets meant for this material, as they come out.\n\n"
           << "32-bit float WAV at the excerpt's rate, the latency removed; peaks may pass 0 dBFS. **Change** is the loudness\n"
           << "against the source before any matching.\n\n"
           << "| Excerpt | File | Change, LU | Note |\n|---|---|---|---|\n";
    for (const auto& r : rows)
        readme << "| " << r.group << " | " << juce::String (r.item).replaceCharacters (" /", "--") << " | " << juce::String (r.measured, 1) << " | " << r.note << " |\n";
    root.getChildFile ("README.md").replaceWithText (readme);
    return rows;
}

} // namespace basalt::measure
