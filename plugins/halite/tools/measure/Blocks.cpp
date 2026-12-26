#include "Blocks.h"

#include "support/Corpus.h"
#include "support/Gates.h"

#include "common/dsp/Filters.h"
#include "dsp/blocks/BlockFinder.h"
#include "dsp/chain/HaliteChain.h"
#include "dsp/detector/Learn.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace halite::blockmeasure
{

namespace
{
    using corpus::PhoneClass;
    namespace finder = dsp::blocks;

    constexpr auto usage = R"(HaliteMeasure blocks [options]

The scan (the chain's display history, S and the input's peaks) into findBlocks (), against the labels.
  --data LIST        vctk (default), librispeech, committed
  --split NAME       tune (default), holdout, all
  --subset NAME, --corpus DIR, --committed DIR, --jobs N, --limit N      as without "blocks"
  --files            each recording on its own (default: each speaker's back to back, as one take)
  --set KEY=VALUE    threshold, thresholdAbs, range, detection (voice, allround), latency (normal, live), gain (dB)
                     and the finder's constants: floorDb, floorAbsDb, edgeUnderPeakDb, hangoverMs, minLengthMs, padStartMs, padEndMs, medianMs, heldMs, heldColumns
  --vary KEY=A,B,..  the finder's constants only, a line per combination
  --list             every false block, missed token and edge error over 60 ms
  --dump DIR         per take: S, input peak, live cut (32-bit floats, interleaved), labels and blocks

HaliteMeasure blocks --render in.wav OUT [--edges file.lab] [--from S --to S] [--set …]
  OUT-original.wav, OUT-live.wav (Live, Wide), OUT-blocks.wav and, with sibilant segments in a label file, OUT-hand.wav:
  one steady gain per ess. 24 bit, one channel. Without --set threshold, Threshold is what Learn makes of the voice.
)";

    constexpr auto nan = std::numeric_limits<double>::quiet_NaN();

    /** A token has a block when this much of it is covered, or half of it if that is less. */
    constexpr double coveredSeconds = 0.015;
    constexpr float falseCutDb = 1.0f;
    constexpr double edgeMedianGateMs = 12.0, edgeWithinMs = 35.0;

    struct Setup
    {
        dsp::DetectorSettings settings;
        finder::FinderTuning tuning;
        double heldMs = -1.0;           // study: the level S reaches for this long in all, record by record (0: the peak), instead of levelOf
        int heldColumns = 0;            // study: the same from the columns, their n-th largest
        float gainDb = 0.0f;
        bool thresholdSet = false;
    };

    bool apply (Setup& s, const std::string& key, const std::string& value)
    {
        const auto v = juce::String (value).getDoubleValue();
        const auto f = (float) v;
        if (key == "threshold") { s.settings.thresholdDb = f; s.thresholdSet = true; }
        else if (key == "thresholdAbs") { s.settings.thresholdAbsDb = f; s.thresholdSet = true; }
        else if (key == "range") s.settings.rangeDb = f;
        else if (key == "detection") s.settings.detection = value == "allround" ? Detection::allround : Detection::voice;
        else if (key == "latency") s.settings.latency = value == "live" ? LatencyMode::live : LatencyMode::normal;
        else if (key == "gain") s.gainDb = f;
        else if (key == "floorDb") s.tuning.floorDb = f;
        else if (key == "floorAbsDb") s.tuning.floorAbsDb = f;
        else if (key == "edgeUnderPeakDb") s.tuning.edgeUnderPeakDb = f;
        else if (key == "hangoverMs") s.tuning.hangoverMs = v;
        else if (key == "minLengthMs") s.tuning.minLengthMs = v;
        else if (key == "medianMs") s.tuning.medianMs = v;
        else if (key == "padStartMs") s.tuning.padStartMs = v;
        else if (key == "padEndMs") s.tuning.padEndMs = v;
        else if (key == "heldMs") s.heldMs = v;
        else if (key == "heldColumns") s.heldColumns = (int) v;
        else return false;
        return true;
    }

    double percentileOf (std::vector<float> v, double p) { return v.empty() ? 0.0 : gates::percentile (v, p); }

    float thresholdOf (const dsp::DetectorSettings& s) { return s.detection == Detection::voice ? s.thresholdDb : s.thresholdAbsDb; }

    //==============================================================================
    /** The chain over one take: the history a scan collects, the live detector's events and the audio it makes. */
    struct Scan
    {
        finder::Recording recording;
        std::vector<float> liveCutDb;           // the live Ess reduction, a record each
        std::vector<dsp::EssEvent> events;
        std::vector<float> audio;               // aligned with the input
    };

    Scan scan (const std::vector<float>& in, double rate, const dsp::DetectorSettings& settings, bool keepAudio)
    {
        const juce::ScopedNoDenormals noDenormals;
        constexpr auto block = 512;
        auto chain = std::make_unique<dsp::HaliteChain>();
        chain->prepare (rate, block, 1, settings.latency);
        const auto latency = dsp::HaliteChain::latencySamples (settings.latency, rate);

        dsp::ChainSettings s;
        s.detector = settings;
        s.shape = Shape::wide;

        Scan out;
        const auto& feed = chain->feed();
        out.recording.sampleRate = rate;
        out.recording.samplesPerRecord = feed.recordSamples();
        const auto wanted = (std::int64_t) in.size() / out.recording.samplesPerRecord;

        // The history gives a record once its audio has left; the last one needs a little more input after it.
        const auto total = (std::int64_t) in.size() + latency + 2 * block;
        std::vector<float> buffer ((size_t) block);
        std::vector<dsp::HistoryRecord> records (256);
        std::vector<dsp::EssEvent> events (256);
        std::int64_t cursor = 0;
        std::uint64_t eventCursor = 0;
        for (std::int64_t pos = 0; pos < total; pos += block)
        {
            for (int i = 0; i < block; ++i)
                buffer[(size_t) i] = pos + i < (std::int64_t) in.size() ? in[(size_t) (pos + i)] : 0.0f;
            auto* channel = buffer.data();
            chain->process (&channel, 1, block, s);
            if (keepAudio)
                for (int i = 0; i < block; ++i)
                    if (const auto t = pos + i - latency; t >= 0 && t < (std::int64_t) in.size())
                        out.audio.push_back (buffer[(size_t) i]);
            for (auto n = feed.history().read (cursor, records.data(), (int) records.size()); n > 0;
                 n = feed.history().read (cursor, records.data(), (int) records.size()))
                for (int i = 0; i < n && (std::int64_t) out.liveCutDb.size() < wanted; ++i)
                {
                    out.recording.sibilanceDb.push_back (records[(size_t) i].sibilanceDb);
                    out.recording.inputPeak.push_back (records[(size_t) i].inputPeak);
                    out.liveCutDb.push_back (records[(size_t) i].essDb);
                }
            for (auto n = chain->events().read (eventCursor, events.data(), (int) events.size()); n > 0;
                 n = chain->events().read (eventCursor, events.data(), (int) events.size()))
                out.events.insert (out.events.end(), events.begin(), events.begin() + n);
        }
        return out;
    }

    /** Learn's rule over a whole scan: NaN with too few esses. */
    float learnedThreshold (const finder::Recording& r, Detection detection)
    {
        const dsp::LearnTuning t;
        const auto voice = detection == Detection::voice;
        dsp::EssCandidates candidates;
        candidates.prepare (r.samplesPerRecord / r.sampleRate, t);
        dsp::LevelHistogram histogram;
        auto peak = 0.0f;
        for (const auto s : r.sibilanceDb)
            if (candidates.push (s, voice ? t.floorDb : t.floorAbsDb, voice ? 0.0f : t.splitAbsDb, peak))
                histogram.add (dsp::LevelHistogram::binOf (peak));
        if (candidates.flush (peak))
            histogram.add (dsp::LevelHistogram::binOf (peak));
        dsp::LevelHistogram::Counts counts {};
        histogram.read (counts);
        const auto result = dsp::learnThresholds (counts, histogram.total(), {}, 0, false, 1.0, t);
        return result.essSet ? result.essDb : std::numeric_limits<float>::quiet_NaN();
    }

    //==============================================================================
    /** Power over 5 kHz without delay: a 4th-order high-pass (2nd order each way), averaged over a 6 ms Hann, a value per ms, in dB. */
    std::vector<float> topEnergy (const std::vector<float>& x, double rate)
    {
        std::vector<double> y (x.begin(), x.end());
        for (int pass = 0; pass < 2; ++pass)
        {
            myzel::dsp::TptSvf hp;
            hp.setCoefficients (5000.0, std::numbers::sqrt2 / 2.0, rate);
            for (auto& v : y)
                v = hp.processHighpass (v);
            std::reverse (y.begin(), y.end());
        }
        const auto half = (int) std::lround (0.003 * rate);
        std::vector<double> window ((size_t) (2 * half + 1));
        for (int i = -half; i <= half; ++i)
            window[(size_t) (i + half)] = (0.5 + 0.5 * std::cos (std::numbers::pi * i / (half + 1))) / (half + 1);
        std::vector<float> out ((size_t) (1000.0 * (double) x.size() / rate));
        for (size_t m = 0; m < out.size(); ++m)
        {
            const auto centre = (int) std::lround (0.001 * (double) m * rate);
            auto power = 0.0;
            for (auto i = std::max (-half, -centre); i <= half && centre + i < (int) y.size(); ++i)
                power += window[(size_t) (i + half)] * y[(size_t) (centre + i)] * y[(size_t) (centre + i)];
            out[m] = dsp::powerToDb (power);
        }
        return out;
    }

    struct Group
    {
        double start = 0.0, end = 0.0;      // neighbouring sibilant labels as one: no edge can be heard between them
        double topStart = nan, topEnd = nan;    // where the energy over 5 kHz passes half way (dB) between the ess and what lies beside it
    };

    /** The energy edges of a labelled ess; NaN where the ess does not stand 6 dB over its surroundings within 60 ms of the label. */
    void readTopEdges (Group& g, const std::vector<float>& top)
    {
        constexpr auto reach = 60;
        const auto at = [&] (int ms) { return top[(size_t) std::clamp (ms, 0, (int) top.size() - 1)]; };
        const auto a = (int) std::lround (1000.0 * g.start), b = (int) std::lround (1000.0 * g.end);
        const auto quarter = (b - a) / 4;
        std::vector<float> inside;
        for (auto m = a + quarter; m <= b - quarter; ++m)
            inside.push_back (at (m));
        const auto level = percentileOf (inside, 50.0);
        const auto edge = [&] (int from, int to, int step)
        {
            auto lowest = level;
            for (auto m = from; m != to + step; m += step)
                lowest = std::min (lowest, (double) at (m));
            if (level - lowest < 6.0)
                return nan;
            const auto half = 0.5 * (level + lowest);
            for (auto m = from; m != to + step; m += step)
                if (at (m) < half && at (m + 2 * step) < half && at (m + 4 * step) < half)
                    return 0.001 * m;
            return nan;
        };
        g.topStart = edge (a + quarter, std::max (0, a - reach), -1);
        g.topEnd = edge (b - quarter, std::min ((int) top.size() - 1, b + reach), 1);
    }

    struct Token
    {
        int sibilant = -1;
        double start = 0.0, end = 0.0;
    };

    /** One take, scanned: everything the finder's constants do not change. */
    struct Take
    {
        corpus::Recording audio;
        Scan live;
        std::vector<Token> tokens;
        std::vector<Group> groups;
        std::vector<double> bandPower;      // of the Detect band, per record
    };

    std::vector<Token> tokensOf (const std::vector<corpus::Segment>& labels)
    {
        std::vector<Token> tokens;
        for (const auto& s : labels)
            if (const auto i = corpus::sibilantIndex (s.phone); i >= 0)
                tokens.push_back ({ i, s.start, s.end });
        return tokens;
    }

    std::vector<Group> groupsOf (const std::vector<Token>& tokens)
    {
        std::vector<Group> groups;
        for (const auto& t : tokens)
        {
            if (! groups.empty() && t.start - groups.back().end < 0.002)
                groups.back().end = t.end;
            else
                groups.push_back ({ t.start, t.end });
        }
        return groups;
    }

    std::vector<double> bandPower (const std::vector<float>& x, double rate, const dsp::DetectorSettings& s, int record)
    {
        dsp::BandFilter filter;
        filter.setBand (s.detectLowHz, s.detectHighHz, rate);
        std::vector<double> power (x.size() / (size_t) record + 1, 0.0);
        for (size_t i = 0; i < x.size(); ++i)
        {
            const auto y = filter.process (x[i]);
            power[i / (size_t) record] += y * y;
        }
        return power;
    }

    Take takeOf (corpus::Recording&& rec, const Setup& setup)
    {
        Take t;
        t.audio = std::move (rec);
        const auto gain = juce::Decibels::decibelsToGain (setup.gainDb);
        for (auto& v : t.audio.audio)
            v *= gain;
        t.live = scan (t.audio.audio, t.audio.sampleRate, setup.settings, false);
        t.tokens = tokensOf (t.audio.labels);
        t.groups = groupsOf (t.tokens);
        const auto top = topEnergy (t.audio.audio, t.audio.sampleRate);
        for (auto& g : t.groups)
            readTopEdges (g, top);
        t.bandPower = bandPower (t.audio.audio, t.audio.sampleRate, setup.settings, t.live.recording.samplesPerRecord);
        return t;
    }

    //==============================================================================
    double overlap (double a, double b, double c, double d) { return std::min (b, d) - std::max (a, c); }

    /** The phone a stretch lies on most, "sibilant" where it touches one. */
    std::string phoneUnder (const std::vector<corpus::Segment>& labels, double from, double to)
    {
        std::string best = "sil";
        auto most = 0.0;
        for (const auto& s : labels)
        {
            const auto o = overlap (from, to, s.start, s.end);
            if (o <= 0.0)
                continue;
            if (corpus::sibilantIndex (s.phone) >= 0)
                return "sibilant";
            if (o > most)
            {
                most = o;
                best = s.phone;
            }
        }
        return best;
    }

    /** The level S holds for `ms` in the block (not in one go): 0 the peak. */
    float levelHeld (const finder::Recording& r, const finder::Block& b, double ms)
    {
        const auto rate = r.sampleRate / r.samplesPerRecord;
        std::vector<float> in;
        for (auto i = std::max (0, (int) ((b.start - r.start()) * rate)); i < (int) r.sibilanceDb.size() && r.start() + i / rate < b.end; ++i)
            in.push_back (r.sibilanceDb[(size_t) i]);
        if (in.empty())
            return b.levelDb;
        const auto n = std::min (in.size() - 1, (size_t) std::lround (0.001 * ms * rate));
        std::nth_element (in.begin(), in.begin() + (std::ptrdiff_t) n, in.end(), std::greater<>());
        return in[n];
    }

    float columnRanked (std::span<const finder::Column> columns, size_t rank)
    {
        std::vector<float> s;
        for (const auto& c : columns)
            s.push_back (finder::toDb (c.sibilance));
        std::sort (s.begin(), s.end(), std::greater<>());
        return s.empty() ? finder::toDb (0) : s[std::min (s.size(), rank) - 1];
    }

    struct Edges
    {
        std::vector<float> start, end;      // ms, block less reference
        void add (double s, double e)
        {
            if (std::isfinite (s))
                start.push_back ((float) (1000.0 * s));
            if (std::isfinite (e))
                end.push_back ((float) (1000.0 * e));
        }
    };

    struct Result
    {
        std::array<gates::Counts, corpus::numSibilants> covered {}, caught {};      // by a block, by a live event
        long blocks = 0, cutting = 0, onSibilant = 0, groups = 0, cutGroups = 0, split = 0, joined = 0;
        double cutSumDb = 0.0;                                  // over every labelled ess, those without a cut too
        std::map<std::string, long> falseCuts, falseEvents;     // by phone
        long numFalse = 0, numFalseEvents = 0;
        Edges toLabel, toEnergy, labelToEnergy, liveToLabel;
        std::vector<float> liveLostDb, blockLostDb, blockCutDb, liveCutDb;    // per labelled ess the live detector or a block cuts
        double seconds = 0.0;
        std::vector<std::string> notes;
    };

    std::vector<double> gainsOf (const finder::Recording& r, const std::vector<finder::Block>& blocks, float threshold, float range)
    {
        std::vector<double> gain (r.sibilanceDb.size(), 1.0);
        const auto record = r.samplesPerRecord / r.sampleRate;
        for (const auto& b : blocks)
        {
            const auto depth = 1.0 - juce::Decibels::decibelsToGain (-(double) finder::cutDb (b, threshold, range));
            for (auto i = std::max (0, (int) ((b.start - r.start()) / record) - 20); i < (int) gain.size(); ++i)
            {
                const auto t = r.start() + (i + 0.5) * record;
                if (t > b.end + finder::fadeSeconds)
                    break;
                const auto ramp = [] (double u) { return 0.5 - 0.5 * std::cos (std::numbers::pi * std::clamp (u, 0.0, 1.0)); };
                gain[(size_t) i] -= depth * ramp ((t - b.start) / finder::fadeSeconds + 0.5) * ramp ((b.end - t) / finder::fadeSeconds + 0.5);
            }
        }
        return gain;
    }

    Result measure (const Take& t, const Setup& setup, bool list)
    {
        Result r;
        const auto& rec = t.live.recording;
        const auto threshold = thresholdOf (setup.settings);
        const auto range = setup.settings.rangeDb;
        r.seconds = (double) t.audio.audio.size() / t.audio.sampleRate;

        const auto scanned = finder::findBlocks (rec, setup.settings.detection, setup.tuning);
        auto found = scanned.blocks;
        for (auto& b : found)
        {
            if (setup.heldMs >= 0.0)
                b.levelDb = levelHeld (rec, b, setup.heldMs);
            if (setup.heldColumns > 0)
                b.levelDb = columnRanked (finder::columnsIn (scanned.stretch, b.start, b.end), (size_t) setup.heldColumns);
        }

        const auto note = [&] (const char* what, double from, double to, const std::string& phone, float db)
        {
            if (! list)
                return;
            const auto [id, at] = corpus::locate (t.audio, from);
            r.notes.push_back (juce::String::formatted ("%s\t%s\t%.3f\t%.0f ms\t%s\t%.1f", what, id.c_str(), at, 1000.0 * (to - from), phone.c_str(), db).toStdString());
        };

        r.blocks = (long) found.size();
        for (const auto& b : found)
        {
            const auto phone = phoneUnder (t.audio.labels, b.start, b.end);
            r.onSibilant += phone == "sibilant" ? 1 : 0;
            const auto cut = finder::cutDb (b, threshold, range);
            if (cut <= falseCutDb)
                continue;
            ++r.cutting;
            if (phone != "sibilant")
            {
                ++r.numFalse;
                ++r.falseCuts[phone];
                note ("false", b.start, b.end, phone, cut);
            }
        }

        const auto rate = t.audio.sampleRate;
        std::vector<std::pair<double, double>> events;
        for (const auto& e : t.live.events)
        {
            const auto from = (double) e.start / rate, to = (double) e.end / rate;
            events.emplace_back (from, to);
            if (e.peakReductionDb > falseCutDb)
                if (const auto phone = phoneUnder (t.audio.labels, from, to); phone != "sibilant")
                {
                    ++r.numFalseEvents;
                    ++r.falseEvents[phone];
                }
        }

        for (const auto& k : t.tokens)
        {
            const auto need = std::min (coveredSeconds, 0.5 * (k.end - k.start));
            auto most = 0.0, live = 0.0;
            for (const auto& b : found)
                most = std::max (most, overlap (b.start, b.end, k.start, k.end));
            for (const auto& [from, to] : events)
                live = std::max (live, overlap (from, to, k.start, k.end));
            r.covered[(size_t) k.sibilant].add (most >= need);
            r.caught[(size_t) k.sibilant].add (live >= need);
            if (most < need)
                note ("missed", k.start, k.end, corpus::sibilantName (k.sibilant), 0.0f);
        }

        const auto gain = gainsOf (rec, found, threshold, range);
        const auto record = rec.samplesPerRecord / rec.sampleRate;
        std::map<const finder::Block*, int> groupsOfBlock;
        for (const auto& g : t.groups)
        {
            ++r.groups;
            const finder::Block* best = nullptr;
            auto most = 0.0;
            auto count = 0;
            for (const auto& b : found)
                if (const auto o = overlap (b.start, b.end, g.start, g.end); o > 0.0)
                {
                    ++count;
                    if (o > most)
                    {
                        most = o;
                        best = &b;
                    }
                }
            r.labelToEnergy.add (g.start - g.topStart, g.end - g.topEnd);
            if (best != nullptr)
            {
                ++groupsOfBlock[best];
                r.split += count > 1 ? 1 : 0;
                r.toLabel.add (best->start - g.start, best->end - g.end);
                r.toEnergy.add (best->start - g.topStart, best->end - g.topEnd);
                if (std::abs (best->start - g.start) > 0.06 || std::abs (best->end - g.end) > 0.06)
                    note ("edge", g.start, g.end,
                          juce::String::formatted ("%+.0f %+.0f", 1000.0 * (best->start - g.start), 1000.0 * (best->end - g.end)).toStdString(),
                          best->levelDb);
            }
            for (const auto& [from, to] : events)
                if (overlap (from, to, g.start, g.end) > 0.0)
                {
                    r.liveToLabel.add (from - g.start, to - 0.02 - g.end);
                    break;
                }

            // What the Detect band loses over the ess, live and as a block, at the same Threshold and Range.
            auto in = 0.0, live = 0.0, block = 0.0;
            auto deepest = 0.0f;
            for (auto i = std::max (0, (int) (g.start / record)); i < (int) gain.size() && (i + 0.5) * record < g.end; ++i)
            {
                const auto p = t.bandPower[(size_t) i];
                in += p;
                live += p * std::pow (10.0, -0.1 * t.live.liveCutDb[(size_t) i]);
                block += p * gain[(size_t) i] * gain[(size_t) i];
                deepest = std::max (deepest, t.live.liveCutDb[(size_t) i]);
            }
            const auto cut = best != nullptr ? finder::cutDb (*best, threshold, range) : 0.0f;
            r.cutGroups += cut > falseCutDb ? 1 : 0;
            r.cutSumDb += cut;
            if (in > 0.0 && (deepest > falseCutDb || cut > falseCutDb))
            {
                r.liveLostDb.push_back ((float) (10.0 * std::log10 (in / std::max (live, 1.0e-30))));
                r.blockLostDb.push_back ((float) (10.0 * std::log10 (in / std::max (block, 1.0e-30))));
                r.liveCutDb.push_back (deepest);
                r.blockCutDb.push_back (cut);
            }
        }
        for (const auto& [b, n] : groupsOfBlock)
            r.joined += n > 1 ? 1 : 0;
        return r;
    }

    void add (Result& a, Result&& b)
    {
        for (size_t i = 0; i < a.covered.size(); ++i)
        {
            a.covered[i].add (b.covered[i]);
            a.caught[i].add (b.caught[i]);
        }
        a.blocks += b.blocks;
        a.cutting += b.cutting;
        a.onSibilant += b.onSibilant;
        a.groups += b.groups;
        a.cutGroups += b.cutGroups;
        a.cutSumDb += b.cutSumDb;
        a.split += b.split;
        a.joined += b.joined;
        a.numFalse += b.numFalse;
        a.numFalseEvents += b.numFalseEvents;
        a.seconds += b.seconds;
        for (const auto& [k, n] : b.falseCuts)
            a.falseCuts[k] += n;
        for (const auto& [k, n] : b.falseEvents)
            a.falseEvents[k] += n;
        const auto append = [] (auto& into, auto& from) { into.insert (into.end(), from.begin(), from.end()); };
        for (auto e : { &Result::toLabel, &Result::toEnergy, &Result::labelToEnergy, &Result::liveToLabel })
        {
            append ((a.*e).start, (b.*e).start);
            append ((a.*e).end, (b.*e).end);
        }
        for (auto v : { &Result::liveLostDb, &Result::blockLostDb, &Result::blockCutDb, &Result::liveCutDb })
            append (a.*v, b.*v);
        append (a.notes, b.notes);
    }

    //==============================================================================
    struct Spread
    {
        double median = nan, medianAbs = nan, within = nan;     // ms, ms, percent within edgeWithinMs
        size_t count = 0;
    };

    Spread spreadOf (const std::vector<float>& v)
    {
        if (v.empty())
            return {};
        std::vector<float> magnitude;
        long in = 0;
        for (const auto x : v)
        {
            magnitude.push_back (std::abs (x));
            in += std::abs (x) <= edgeWithinMs ? 1 : 0;
        }
        return { percentileOf (v, 50.0), percentileOf (magnitude, 50.0), 100.0 * (double) in / (double) v.size(), v.size() };
    }

    gates::Counts allOf (const std::array<gates::Counts, corpus::numSibilants>& c)
    {
        gates::Counts all;
        for (const auto& x : c)
            all.add (x);
        return all;
    }

    double mean (const std::vector<float>& v)
    {
        auto sum = 0.0;
        for (const auto x : v)
            sum += x;
        return v.empty() ? nan : sum / (double) v.size();
    }

    std::string perMinute (const std::map<std::string, long>& counts, double seconds)
    {
        std::vector<std::pair<long, std::string>> v;
        for (const auto& [k, n] : counts)
            v.emplace_back (n, k);
        std::sort (v.rbegin(), v.rend());
        std::string s;
        for (const auto& [n, k] : v)
            s += (s.empty() ? "" : ", ") + k + " " + juce::String (60.0 * (double) n / seconds, 2).toStdString();
        return s.empty() ? "none" : s;
    }

    void report (std::FILE* out, const std::string& name, const Result& r)
    {
        const auto minutes = r.seconds / 60.0;
        const auto all = allOf (r.covered), live = allOf (r.caught);
        std::fprintf (out, "\n## %s: %.1f min, %ld sibilant tokens\n\n| Has | S | Z | SH | ZH | CH | JH | all |\n|---|---|---|---|---|---|---|---|\n", name.c_str(), minutes, all.total);
        for (const auto* c : { &r.covered, &r.caught })
        {
            std::fprintf (out, "| %s |", c == &r.covered ? "a block" : "a live event");
            for (const auto& x : *c)
                std::fprintf (out, " %.1f %% |", x.percent());
            std::fprintf (out, " %.1f %% |\n", allOf (*c).percent());
        }
        std::fprintf (out, "\nGates: /s/ at least 95 %%: %s; all at least 90 %%: %s.\n", r.covered[0].percent() >= 95.0 ? "pass" : "**fail**",
                      all.percent() >= 90.0 ? "pass" : "**fail**");
        std::fprintf (out, "\nBlocks: %.1f a minute, %.1f %% on a sibilant; %.1f a minute cut over %.0f dB, of these on no sibilant %.2f a minute (%s). "
                           "Live events over %.0f dB on no sibilant: %.2f a minute (%s).\n",
                      (double) r.blocks / minutes, 100.0 * (double) r.onSibilant / (double) std::max (1L, r.blocks), (double) r.cutting / minutes, falseCutDb,
                      (double) r.numFalse / minutes, perMinute (r.falseCuts, r.seconds).c_str(), falseCutDb, (double) r.numFalseEvents / minutes,
                      perMinute (r.falseEvents, r.seconds).c_str());
        std::fprintf (out, "Labelled esses (neighbouring labels as one): %ld, %.1f %% cut over %.0f dB, %.2f dB on average over all of them; in more than one block %ld; blocks over more than one ess %ld.\n", r.groups,
                      100.0 * (double) r.cutGroups / (double) std::max (1L, r.groups), falseCutDb, r.cutSumDb / (double) std::max (1L, r.groups), r.split, r.joined);

        std::fprintf (out, "\n| Edges, ms | Start: median, median size, within %.0f | End | Gate |\n|---|---|---|---|\n", edgeWithinMs);
        const auto row = [&] (const char* what, const Edges& e, bool gated)
        {
            const auto s = spreadOf (e.start), n = spreadOf (e.end);
            const auto ok = [] (const Spread& x) { return x.medianAbs <= edgeMedianGateMs && x.within >= 90.0; };
            std::fprintf (out, "| %s | %+.1f, %.1f, %.1f %% (%zu) | %+.1f, %.1f, %.1f %% (%zu) | %s |\n", what, s.median, s.medianAbs, s.within, s.count, n.median,
                          n.medianAbs, n.within, n.count, gated ? (ok (s) && ok (n) ? "pass" : "**fail**") : "–");
        };
        row ("block to label", r.toLabel, true);
        row ("block to energy edge", r.toEnergy, false);
        row ("label to energy edge", r.labelToEnergy, false);
        row ("live event to label (its hangover taken off)", r.liveToLabel, false);

        std::fprintf (out, "\nEsses cut over %.0f dB live or as a block (%zu): the Detect band over the label loses %.2f dB live, %.2f dB as a block (means; %.2f dB deeper). "
                           "Deepest cut: %.2f dB live, %.2f dB as a block.\n",
                      falseCutDb, r.liveLostDb.size(), mean (r.liveLostDb), mean (r.blockLostDb), mean (r.blockLostDb) - mean (r.liveLostDb), mean (r.liveCutDb),
                      mean (r.blockCutDb));
        for (const auto& n : r.notes)
            std::fprintf (out, "%s\n", n.c_str());
    }

    void line (std::FILE* out, const std::string& name, const std::string& config, const Result& r)
    {
        const auto s = spreadOf (r.toLabel.start), e = spreadOf (r.toLabel.end), es = spreadOf (r.toEnergy.start), ee = spreadOf (r.toEnergy.end);
        std::fprintf (out, "%s %s| S %.1f all %.1f | blocks/min %.1f on sib %.0f%% false %.2f | label: start %+.1f |%.1f| %.1f%% end %+.1f |%.1f| %.1f%% | energy: start %+.1f |%.1f| %.1f%% end %+.1f |%.1f| %.1f%% | split %ld joined %ld | deeper %.2f | cut %.1f%% mean %.2f\n",
                      name.c_str(), config.c_str(), r.covered[0].percent(), allOf (r.covered).percent(), 60.0 * (double) r.blocks / r.seconds,
                      100.0 * (double) r.onSibilant / (double) std::max (1L, r.blocks), 60.0 * (double) r.numFalse / r.seconds, s.median, s.medianAbs, s.within,
                      e.median, e.medianAbs, e.within, es.median, es.medianAbs, es.within, ee.median, ee.medianAbs, ee.within, r.split, r.joined,
                      mean (r.blockLostDb) - mean (r.liveLostDb), 100.0 * (double) r.cutGroups / (double) std::max (1L, r.groups),
                      r.cutSumDb / (double) std::max (1L, r.groups));
    }

    void parallel (size_t n, int jobs, const std::function<void (size_t)>& f)
    {
        std::atomic<size_t> next { 0 };
        std::vector<std::thread> threads;
        for (int j = 0; j < std::max (1, jobs); ++j)
            threads.emplace_back ([&] {
                for (auto i = next++; i < n; i = next++)
                    f (i);
            });
        for (auto& t : threads)
            t.join();
    }

    void dump (const Take& t, const Setup& setup, const juce::File& directory)
    {
        directory.createDirectory();
        const auto stem = juce::String (t.audio.entry.id);
        std::vector<float> values;
        const auto& r = t.live.recording;
        for (size_t i = 0; i < r.sibilanceDb.size(); ++i)
            for (const auto v : { r.sibilanceDb[i], r.inputPeak[i], t.live.liveCutDb[i] })
                values.push_back (v);
        directory.getChildFile (stem + ".f32").replaceWithData (values.data(), values.size() * sizeof (float));
        juce::String text;
        for (const auto& s : t.audio.labels)
            text << "label\t" << juce::String (s.start, 4) << "\t" << juce::String (s.end, 4) << "\t" << s.phone << "\n";
        for (const auto& g : t.groups)
            text << "energy\t" << juce::String (g.topStart, 4) << "\t" << juce::String (g.topEnd, 4) << "\t-\n";
        for (const auto& b : finder::findBlocks (r, setup.settings.detection, setup.tuning).blocks)
            text << "block\t" << juce::String (b.start, 4) << "\t" << juce::String (b.end, 4) << "\t" << juce::String (b.levelDb, 2) << "\n";
        directory.getChildFile (stem + ".tsv").replaceWithText (text);
    }

    //==============================================================================
    /** The steady-gain edit itself, on the samples: every ess's gain with its raised-cosine fades. */
    std::vector<float> edited (const std::vector<float>& x, double rate, const std::vector<finder::Block>& blocks, float threshold, float range)
    {
        std::vector<double> gain (x.size(), 1.0);
        for (const auto& b : blocks)
        {
            const auto depth = 1.0 - std::pow (10.0, -(double) finder::cutDb (b, threshold, range) / 20.0);
            const auto ramp = [] (double u) { return 0.5 - 0.5 * std::cos (std::numbers::pi * std::clamp (u, 0.0, 1.0)); };
            const auto first = std::max (0.0, std::floor ((b.start - finder::fadeSeconds) * rate));
            for (auto i = (size_t) first; i < x.size() && (double) i / rate < b.end + finder::fadeSeconds; ++i)
            {
                const auto t = (double) i / rate;
                gain[i] -= depth * ramp ((t - b.start) / finder::fadeSeconds + 0.5) * ramp ((b.end - t) / finder::fadeSeconds + 0.5);
            }
        }
        std::vector<float> out (x.size());
        for (size_t i = 0; i < x.size(); ++i)
            out[i] = (float) (gain[i] * x[i]);
        return out;
    }

    bool writeWav (const juce::File& file, const std::vector<float>& x, double rate)
    {
        file.deleteFile();
        auto stream = file.createOutputStream();
        if (stream == nullptr)
            return false;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> owned (std::move (stream));
        const auto writer = wav.createWriterFor (owned, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (1).withBitsPerSample (24));
        const float* channel = x.data();
        return writer != nullptr && writer->writeFromFloatArrays (&channel, 1, (int) x.size());
    }

    int render (const juce::File& in, const juce::String& prefix, const juce::File& edges, double from, double to, Setup setup)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (in));
        if (reader == nullptr)
        {
            std::fprintf (stderr, "Cannot read %s\n", in.getFullPathName().toRawUTF8());
            return 1;
        }
        const auto rate = reader->sampleRate;
        const auto first = std::clamp<std::int64_t> (std::llround (from * rate), 0, reader->lengthInSamples);
        const auto last = to > from ? std::clamp<std::int64_t> (std::llround (to * rate), first, reader->lengthInSamples) : reader->lengthInSamples;
        juce::AudioBuffer<float> buffer (1, (int) reader->lengthInSamples);
        reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, false);
        buffer.applyGain (juce::Decibels::decibelsToGain (setup.gainDb));
        const std::vector<float> all (buffer.getReadPointer (0), buffer.getReadPointer (0) + buffer.getNumSamples());

        // The whole file is scanned, so the detector has settled where the excerpt starts.
        auto live = scan (all, rate, setup.settings, true);
        const auto voice = setup.settings.detection == Detection::voice;
        if (! setup.thresholdSet)
        {
            const auto learned = learnedThreshold (live.recording, setup.settings.detection);
            if (std::isfinite (learned))
            {
                (voice ? setup.settings.thresholdDb : setup.settings.thresholdAbsDb) = learned;
                live = scan (all, rate, setup.settings, true);
            }
            else
            {
                std::fprintf (stderr, "Too few esses for Learn: Threshold stays\n");
            }
        }
        const auto threshold = thresholdOf (setup.settings), range = setup.settings.rangeDb;
        std::printf ("%s: Threshold %.2f dB, Range %.1f dB\n", in.getFileName().toRawUTF8(), threshold, range);

        const auto part = [&] (const std::vector<float>& x) { return std::vector<float> (x.begin() + first, x.begin() + last); };
        auto ok = writeWav (juce::File (prefix + "-original.wav"), part (all), rate) && writeWav (juce::File (prefix + "-live.wav"), part (live.audio), rate);

        const auto print = [&] (const char* what, const std::vector<finder::Block>& blocks)
        {
            for (const auto& b : blocks)
                if (b.end * rate > (double) first && b.start * rate < (double) last)
                    std::printf ("%s\t%.7f\t%.7f\t%.4f\t%.4f\n", what, b.start - (double) first / rate, b.end - (double) first / rate, b.levelDb,
                                 finder::cutDb (b, threshold, range));
        };
        const auto scanned = finder::findBlocks (live.recording, setup.settings.detection, setup.tuning);
        const auto& found = scanned.blocks;
        print ("block", found);
        ok = ok && writeWav (juce::File (prefix + "-blocks.wav"), part (edited (all, rate, found, threshold, range)), rate);

        if (edges != juce::File())
        {
            std::vector<finder::Block> hand;
            for (const auto& g : groupsOf (tokensOf (corpus::readLabels (edges))))
            {
                finder::Block b;
                b.start = g.start;
                b.end = g.end;
                b.levelDb = finder::levelOf (finder::columnsIn (scanned.stretch, b.start, b.end));
                hand.push_back (b);
            }
            print ("hand", hand);
            ok = ok && writeWav (juce::File (prefix + "-hand.wav"), part (edited (all, rate, hand, threshold, range)), rate);
        }
        if (! ok)
            std::fprintf (stderr, "Cannot write %s-*.wav\n", prefix.toRawUTF8());
        return ok ? 0 : 1;
    }
}

int run (int argc, char** argv)
{
    std::vector<std::string> dataNames { "vctk" };
    std::string split = "tune", subset = "m1";
    auto cache = corpus::cacheDirectory();
    auto committed = juce::File (HALITE_TEST_DATA_DIR).getChildFile ("corpus");
    int jobs = 4, limit = 0;
    auto files = false, list = false;
    juce::File dumpTo, renderFrom, edges;
    juce::String renderTo;
    auto from = 0.0, to = 0.0;
    Setup setup;
    std::vector<std::pair<std::string, std::vector<std::string>>> vary;
    const auto fileAt = [] (const char* path) { return juce::File::getCurrentWorkingDirectory().getChildFile (juce::CharPointer_UTF8 (path)); };

    for (int i = 0; i < argc; ++i)
    {
        const std::string a = argv[i];
        const auto next = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--data")
        {
            dataNames.clear();
            for (const auto& d : juce::StringArray::fromTokens (next(), ",", ""))
                dataNames.push_back (d.toStdString());
        }
        else if (a == "--split") split = next();
        else if (a == "--subset") subset = next();
        else if (a == "--corpus") cache = fileAt (next());
        else if (a == "--committed") committed = fileAt (next());
        else if (a == "--jobs") jobs = std::max (1, juce::String (next()).getIntValue());
        else if (a == "--limit") limit = juce::String (next()).getIntValue();
        else if (a == "--files") files = true;
        else if (a == "--list") list = true;
        else if (a == "--dump") dumpTo = fileAt (next());
        else if (a == "--edges") edges = fileAt (next());
        else if (a == "--from") from = juce::String (next()).getDoubleValue();
        else if (a == "--to") to = juce::String (next()).getDoubleValue();
        else if (a == "--render")
        {
            renderFrom = fileAt (next());
            renderTo = fileAt (next()).getFullPathName();
        }
        else if (a == "--set" || a == "--vary")
        {
            const juce::String kv (next());
            const auto key = kv.upToFirstOccurrenceOf ("=", false, false).toStdString();
            std::vector<std::string> values;
            for (const auto& v : juce::StringArray::fromTokens (kv.fromFirstOccurrenceOf ("=", false, false), ",", ""))
                values.push_back (v.toStdString());
            Setup probe;
            if (values.empty() || ! apply (a == "--set" ? setup : probe, key, values[0]))
            {
                std::fprintf (stderr, "Unknown setting %s\n", kv.toRawUTF8());
                return 2;
            }
            if (a == "--vary")
                vary.emplace_back (key, values);
        }
        else
        {
            std::fputs (usage, a == "--help" ? stdout : stderr);
            return a == "--help" ? 0 : 2;
        }
    }

    if (renderTo.isNotEmpty())
        return render (renderFrom, renderTo, edges, from, to, setup);

    std::vector<std::pair<std::string, Setup>> configs { { "", setup } };
    for (const auto& [key, values] : vary)
    {
        std::vector<std::pair<std::string, Setup>> expanded;
        for (const auto& [name, s] : configs)
            for (const auto& v : values)
            {
                auto e = s;
                apply (e, key, v);
                expanded.emplace_back (name + key + "=" + v + " ", e);
            }
        configs = std::move (expanded);
    }

    for (const auto& name : dataNames)
    {
        std::vector<corpus::Entry> entries;
        if (name == "committed")
            entries = corpus::committedTier (committed);
        else
            for (auto& e : corpus::readManifest (cache.getChildFile ("labels").getChildFile (subset).getChildFile (name + ".tsv"), cache, name))
                if (split == "all" || e.split == split)
                    entries.push_back (std::move (e));
        if (limit > 0 && (int) entries.size() > limit)
            entries.resize ((size_t) limit);
        if (entries.empty())
        {
            std::fprintf (stderr, "No %s recordings for split %s\n", name.c_str(), split.c_str());
            return 1;
        }

        std::vector<corpus::Recording> recordings (entries.size());
        std::atomic<int> failed { 0 };
        parallel (entries.size(), jobs, [&] (size_t i) {
            juce::String error;
            if (! corpus::load (entries[i], recordings[i], error))
            {
                std::fprintf (stderr, "%s\n", error.toRawUTF8());
                ++failed;
            }
        });
        if (failed > 0)
            return 1;
        if (! files && name != "committed")
            recordings = corpus::streams (std::move (recordings));

        std::vector<Take> takes (recordings.size());
        parallel (takes.size(), jobs, [&] (size_t i) { takes[i] = takeOf (std::move (recordings[i]), setup); });

        if (dumpTo != juce::File())
            for (const auto& t : takes)
                dump (t, setup, dumpTo);

        for (const auto& [config, s] : configs)
        {
            std::vector<Result> results (takes.size());
            parallel (takes.size(), jobs, [&] (size_t i) { results[i] = measure (takes[i], s, list); });
            Result pooled;
            for (auto& r : results)
                add (pooled, std::move (r));
            if (vary.empty())
                report (stdout, name + (name == "committed" ? "" : ", " + split), pooled);
            else
                line (stdout, name, config, pooled);
            std::fflush (stdout);
        }
    }
    return 0;
}

} // namespace halite::blockmeasure
