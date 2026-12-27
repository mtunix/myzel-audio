#include "dsp/blocks/BlockFinder.h"
#include "dsp/chain/HaliteChain.h"
#include "dsp/detector/Learn.h"

#include "support/Corpus.h"

#include "common/testing/PortableRandom.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>

using namespace halite;
using namespace halite::dsp::blocks;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr auto notANumber = std::numeric_limits<float>::quiet_NaN();
    constexpr auto infinity = std::numeric_limits<float>::infinity();

    struct Ess
    {
        double start = 0.0, end = 0.0;
        float db = -10.0f;
    };

    /** S at −70 dB with flat esses over it, times from the recording's start. */
    Recording recordingOf (double seconds, const std::vector<Ess>& esses, double rate = 48000.0, int samplesPerRecord = 32, std::int64_t firstSample = 0)
    {
        Recording r;
        r.sampleRate = rate;
        r.samplesPerRecord = samplesPerRecord;
        r.firstSample = firstSample;
        const auto n = (size_t) (seconds * rate / samplesPerRecord);
        r.sibilanceDb.assign (n, -70.0f);
        r.inputPeak.assign (n, 0.1f);
        for (size_t i = 0; i < n; ++i)
            for (const auto& e : esses)
                if (const auto t = ((double) i + 0.5) * samplesPerRecord / rate; t >= e.start && t < e.end)
                    r.sibilanceDb[i] = e.db;
        return r;
    }

    FinderTuning unpadded()
    {
        FinderTuning t;
        t.padStartMs = t.padEndMs = 0.0;
        return t;
    }

    /** What every result promises, whatever the recording (BlockFinder.h, Found). */
    void requireSound (const Found& f, const Recording& r)
    {
        auto last = f.stretch.start();
        for (const auto& b : f.blocks)
        {
            REQUIRE_THAT (b.levelDb, WithinAbs (levelOf (columnsIn (f.stretch, b.start, b.end)), 0.0));
            REQUIRE (std::isfinite (b.start));
            REQUIRE (std::isfinite (b.end));
            REQUIRE (std::isfinite (b.levelDb));
            REQUIRE (b.start >= last - 1.0e-9);
            REQUIRE (b.end - b.start >= minBlockSeconds - 1.0e-9);
            REQUIRE (b.end <= f.stretch.end() + 1.0e-9);
            REQUIRE (b.id == 0);
            REQUIRE_FALSE (b.touched());
            REQUIRE_THAT (b.foundStart, WithinAbs (b.start, 0.0));
            REQUIRE_THAT (b.foundEnd, WithinAbs (b.end, 0.0));
            last = b.end;
        }
        REQUIRE (f.stretch.start() >= r.start() - 1.0e-6);
        REQUIRE (f.stretch.end() <= r.end() + 1.0e-6);
    }
}

TEST_CASE ("Finder: one ess gives one block with its edges and its level", "[finder]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const auto samples = rate > 50000.0 ? (rate > 100000.0 ? 128 : 64) : 32;
    const auto r = recordingOf (1.0, { { 0.4, 0.5, -8.0f } }, rate, samples);
    const auto f = findBlocks (r, Detection::voice, unpadded());
    requireSound (f, r);
    REQUIRE (f.blocks.size() == 1);
    const auto record = samples / rate;
    REQUIRE_THAT (f.blocks[0].start, WithinAbs (0.4, 1.01 * record));
    REQUIRE_THAT (f.blocks[0].end, WithinAbs (0.5, 1.01 * record));
    REQUIRE_THAT (f.blocks[0].levelDb, WithinAbs (-8.0, 1.0e-6));

    SECTION ("the pads move them outwards")
    {
        auto t = unpadded();
        t.padStartMs = 7.0;
        t.padEndMs = 3.0;
        const auto padded = findBlocks (r, Detection::voice, t);
        REQUIRE (padded.blocks.size() == 1);
        REQUIRE_THAT (padded.blocks[0].start, WithinAbs (f.blocks[0].start - 0.007, 1.0e-9));
        REQUIRE_THAT (padded.blocks[0].end, WithinAbs (f.blocks[0].end + 0.003, 1.0e-9));
    }
}

TEST_CASE ("Finder: a sloping ess is measured where S passes the edge level", "[finder]")
{
    // 1 dB per ms up and down around 0.5 s.
    auto r = recordingOf (1.0, {});
    for (size_t i = 0; i < r.sibilanceDb.size(); ++i)
        r.sibilanceDb[i] = std::max (-70.0f, (float) (-5.0 - 1000.0 * std::abs (((double) i + 0.5) * 32.0 / 48000.0 - 0.5)));
    auto t = unpadded();
    t.edgeUnderPeakDb = 12.0f;
    t.medianMs = 0.0;
    const auto f = findBlocks (r, Detection::voice, t);
    REQUIRE (f.blocks.size() == 1);
    const auto peak = *std::max_element (r.sibilanceDb.begin(), r.sibilanceDb.end());
    const auto reach = 0.001 * (12.0 - (peak + 5.0));
    REQUIRE_THAT (f.blocks[0].start, WithinAbs (0.5 - reach, 1.0e-4));
    REQUIRE_THAT (f.blocks[0].end, WithinAbs (0.5 + reach, 1.0e-4));
}

TEST_CASE ("Finder: a stop between two esses", "[finder]")
{
    SECTION ("a long closure makes two blocks that do not overlap, whatever the pads")
    {
        const auto r = recordingOf (1.0, { { 0.30, 0.38, -9.0f }, { 0.42, 0.50, -14.0f } });
        auto t = unpadded();
        t.padStartMs = t.padEndMs = GENERATE (0.0, 10.0, 60.0);
        const auto f = findBlocks (r, Detection::voice, t);
        requireSound (f, r);
        REQUIRE (f.blocks.size() == 2);
        REQUIRE_THAT (f.blocks[0].levelDb, WithinAbs (-9.0, 1.0e-6));
        REQUIRE_THAT (f.blocks[1].levelDb, WithinAbs (-14.0, 1.0e-6));
        REQUIRE (f.blocks[0].end >= 0.379);
        REQUIRE (f.blocks[0].end <= 0.401);
        REQUIRE (f.blocks[1].start >= 0.399);
        REQUIRE (f.blocks[1].start <= 0.421);
    }

    SECTION ("a gap shorter than the hangover does not cut an ess in two")
    {
        const auto r = recordingOf (1.0, { { 0.30, 0.38, -9.0f }, { 0.39, 0.50, -9.0f } });
        const auto f = findBlocks (r, Detection::voice, unpadded());
        REQUIRE (f.blocks.size() == 1);
        REQUIRE_THAT (f.blocks[0].start, WithinAbs (0.30, 0.001));
        REQUIRE_THAT (f.blocks[0].end, WithinAbs (0.50, 0.001));
    }
}

TEST_CASE ("Finder: an ess the recording cuts reaches the end of the stretch", "[finder]")
{
    const auto r = recordingOf (0.5, { { 0.0, 0.08, -9.0f }, { 0.42, 0.5, -9.0f } });
    const auto f = findBlocks (r, Detection::voice);
    requireSound (f, r);
    REQUIRE (f.blocks.size() == 2);
    REQUIRE_THAT (f.blocks[0].start, WithinAbs (f.stretch.start(), 1.0e-9));
    REQUIRE_THAT (f.blocks[1].end, WithinAbs (f.stretch.end(), 1.0e-9));
}

TEST_CASE ("Finder: a spike is no ess and sets no level", "[finder]")
{
    auto r = recordingOf (1.0, { { 0.6, 0.7, -12.0f } });
    r.sibilanceDb[300] = r.sibilanceDb[301] = 10.0f;    // 0.2 s
    r.sibilanceDb[975] = 10.0f;                         // 0.65 s
    const auto f = findBlocks (r, Detection::voice);
    REQUIRE (f.blocks.size() == 1);
    REQUIRE_THAT (f.blocks[0].levelDb, WithinAbs (-12.0, 1.0e-6));
    const auto loudest = std::max_element (f.stretch.columns.begin(), f.stretch.columns.end(),
                                           [] (const Column& a, const Column& b) { return a.sibilance < b.sibilance; });
    REQUIRE (loudest->sibilance == toByte (-12.0f));
}

TEST_CASE ("Finder: a block's level is what S reaches for 20 ms in all", "[finder][level]")
{
    SECTION ("the 6th largest column, whatever their order")
    {
        std::vector<Column> columns;
        for (const auto db : { -30.0f, -4.0f, -9.0f, -5.0f, -7.0f, -40.0f, -6.0f, -8.0f, -50.0f })
            columns.push_back ({ 100, toByte (db) });
        REQUIRE_THAT (levelOf (columns), WithinAbs (-9.0, 0.0));
        std::reverse (columns.begin(), columns.end());
        REQUIRE_THAT (levelOf (columns), WithinAbs (-9.0, 0.0));
    }

    SECTION ("Burst Guard: how long in all, 0 the peak")
    {
        std::vector<Column> columns;
        for (int i = 0; i < 14; ++i)
            columns.push_back ({ 100, toByte (-5.0f - (float) i) });
        for (const auto& [guardMs, db] : { std::pair (0, -5.0), std::pair (5, -7.0), std::pair (10, -8.0), std::pair (20, -10.0), std::pair (40, -14.0), std::pair (500, -14.0), std::pair (-3, -5.0) })
            REQUIRE_THAT (levelOf (columns, guardMs), WithinAbs (db, 0.0));
        REQUIRE_THAT (levelOf (columns), WithinAbs (levelOf (columns, 20), 0.0));
    }

    SECTION ("equal columns count each, fewer give their lowest, none the floor")
    {
        std::vector<Column> columns (5, { 100, toByte (-6.0f) });
        REQUIRE_THAT (levelOf (columns), WithinAbs (-6.0, 0.0));
        columns.push_back ({ 100, toByte (-20.0f) });
        REQUIRE_THAT (levelOf (columns), WithinAbs (-20.0, 0.0));
        columns.push_back ({ 100, toByte (-6.0f) });
        REQUIRE_THAT (levelOf (columns), WithinAbs (-6.0, 0.0));
        REQUIRE_THAT (levelOf ({}), WithinAbs (-96.0, 0.0));
    }

    SECTION ("a loud start counts from 25 ms on, wherever it lies on the grid, and never under 15 ms")
    {
        const auto shift = GENERATE (0.0, 0.001, 0.002, 0.003, 0.004);
        const auto levelWith = [&] (double seconds) {
            const auto at = 0.4 + shift;
            const auto f = findBlocks (recordingOf (1.0, { { at, at + seconds, -4.0f }, { at + seconds, at + 0.12, -14.0f } }), Detection::voice);
            REQUIRE (f.blocks.size() == 1);
            return f.blocks[0].levelDb;
        };
        REQUIRE_THAT (levelWith (0.026), WithinAbs (-4.0, 0.0));
        REQUIRE_THAT (levelWith (0.014), WithinAbs (-14.0, 0.0));
    }
}

TEST_CASE ("Finder: a block's columns are those whose centres it holds", "[finder][level]")
{
    Stretch s;
    s.firstColumn = 100;    // 0.5 s
    for (int i = 0; i < 20; ++i)
        s.columns.push_back ({ 0, (std::uint8_t) i });

    const auto in = columnsIn (s, 0.5126, 0.5276);
    REQUIRE (in.size() == 3);
    REQUIRE (in.front().sibilance == 3);
    REQUIRE (columnsIn (s, 0.5124, 0.5274).front().sibilance == 2);
    REQUIRE (columnsIn (s, -3.0, 9.0).size() == 20);
    REQUIRE (columnsIn (s, 0.0, 0.5).empty());
    REQUIRE (columnsIn (s, 0.6, 0.7).empty());
    REQUIRE (columnsIn (s, 0.55, 0.52).empty());
    REQUIRE (columnsIn ({}, 0.0, 1.0).empty());
}

TEST_CASE ("Finder: what is too short or too quiet makes no block", "[finder]")
{
    REQUIRE (findBlocks (recordingOf (1.0, { { 0.5, 0.508, 0.0f } }), Detection::voice).blocks.empty());
    REQUIRE (findBlocks (recordingOf (1.0, { { 0.5, 0.6, FinderTuning().floorDb - 1.0f } }), Detection::voice).blocks.empty());
    REQUIRE (findBlocks (recordingOf (1.0, { { 0.5, 0.6, FinderTuning().floorDb + 1.0f } }), Detection::voice).blocks.size() == 1);
}

TEST_CASE ("Finder: Allround parts hits whose level never falls under the floor", "[finder]")
{
    // A bed at −40 dBFS with hits 20 dB over it: under the Voice floor, over the Allround one throughout.
    auto r = recordingOf (1.0, { { 0.2, 0.26, -20.0f }, { 0.45, 0.51, -18.0f }, { 0.7, 0.76, -20.0f } });
    for (auto& s : r.sibilanceDb)
        s = std::max (s, -40.0f);
    const auto f = findBlocks (r, Detection::allround);
    requireSound (f, r);
    const auto near = [&] (double at) {
        return std::count_if (f.blocks.begin(), f.blocks.end(), [&] (const Block& b) { return b.start <= at && b.end >= at; });
    };
    REQUIRE (near (0.23) == 1);
    REQUIRE (near (0.48) == 1);
    REQUIRE (near (0.73) == 1);
    for (const auto at : { 0.35, 0.6 })
        REQUIRE (near (at) == 0);
}

TEST_CASE ("Finder: columns lie on the song's 5 ms grid", "[finder][columns]")
{
    const auto first = GENERATE (std::int64_t { 0 }, std::int64_t { 1 }, std::int64_t { 12345 }, std::int64_t { -777 }, std::int64_t { 240 },
                                 std::int64_t { 48000 } * 7200 + 5);
    auto r = recordingOf (0.5, { { 0.2, 0.3, -6.0f } }, 48000.0, 32, first);
    r.inputPeak.assign (r.inputPeak.size(), 0.0f);
    const auto marked = size_t { 400 };
    r.inputPeak[marked] = 0.5f;
    const auto f = findBlocks (r, Detection::voice, unpadded());
    requireSound (f, r);

    // Every column the recording fills, and no other.
    REQUIRE (f.stretch.start() - r.start() < columnSeconds);
    REQUIRE (r.end() - f.stretch.end() < columnSeconds);

    const auto at = r.start() + ((double) marked + 0.5) * 32.0 / 48000.0;
    const auto column = (std::int64_t) std::floor (at / columnSeconds) - f.stretch.firstColumn;
    for (std::int64_t c = 0; c < (std::int64_t) f.stretch.columns.size(); ++c)
        REQUIRE (f.stretch.columns[(size_t) c].peak == (c == column ? toByte (20.0f * std::log10 (0.5f)) : 0));

    // The block moves with the song position, its columns' S with it.
    REQUIRE (f.blocks.size() == 1);
    REQUIRE_THAT (f.blocks[0].start - r.start(), WithinAbs (0.2, 0.001));
    const auto inside = (std::int64_t) std::floor ((r.start() + 0.25) / columnSeconds) - f.stretch.firstColumn;
    REQUIRE (f.stretch.columns[(size_t) inside].sibilance == toByte (-6.0f));
}

TEST_CASE ("Finder: records longer than a column fill every column", "[finder][columns]")
{
    const auto r = recordingOf (2.0, { { 0.8, 1.2, -6.0f } }, 48000.0, 1024, 100);
    const auto f = findBlocks (r, Detection::voice, unpadded());
    requireSound (f, r);
    REQUIRE (f.blocks.size() == 1);
    for (const auto& c : f.stretch.columns)
        REQUIRE (c.peak == toByte (-20.0f));
}

TEST_CASE ("Finder: nothing, almost nothing and broken values", "[finder]")
{
    REQUIRE (findBlocks ({}, Detection::voice).blocks.empty());
    REQUIRE (findBlocks ({}, Detection::voice).stretch.columns.empty());
    REQUIRE (findBlocks (recordingOf (0.001, {}), Detection::voice).stretch.columns.empty());

    Recording unset;
    unset.sampleRate = 0.0;
    unset.sibilanceDb.assign (100, 0.0f);
    REQUIRE (findBlocks (unset, Detection::voice).blocks.empty());

    auto r = recordingOf (1.0, { { 0.4, 0.5, -8.0f } });
    r.sibilanceDb[620] = notANumber;                       // in the ess
    r.sibilanceDb[100] = infinity;
    r.sibilanceDb[101] = -infinity;
    r.inputPeak[200] = notANumber;
    r.inputPeak[300] = infinity;
    r.inputPeak.resize (1000);                      // fewer peaks than levels
    const auto f = findBlocks (r, Detection::voice, unpadded());
    requireSound (f, r);
    REQUIRE (f.blocks.size() == 1);
    REQUIRE_THAT (f.blocks[0].end - f.blocks[0].start, WithinAbs (0.1, 0.002));
    REQUIRE_THAT (f.blocks[0].levelDb, WithinAbs (-8.0, 1.0e-6));

    r.sibilanceDb.assign (r.sibilanceDb.size(), notANumber);
    REQUIRE (findBlocks (r, Detection::voice).blocks.empty());
}

TEST_CASE ("Finder: any curve gives sorted blocks that do not overlap", "[finder]")
{
    myzel::testing::PortableRandom rng (7);
    for (int round = 0; round < 60; ++round)
    {
        const auto rate = round % 3 == 0 ? 44100.0 : 48000.0 * (1 + round % 4);
        const auto samples = 32 << (round % 5);
        auto r = recordingOf (3.0, {}, rate, samples, (std::int64_t) (rng.gaussian() * 1.0e6));
        auto level = -40.0;
        for (auto& s : r.sibilanceDb)
        {
            level = std::clamp (level + (2.0 + round % 7) * rng.gaussian(), -90.0, 20.0);
            s = (float) level;
        }
        FinderTuning t;
        t.padStartMs = round % 11;
        t.padEndMs = round % 23;
        for (const auto detection : { Detection::voice, Detection::allround })
            requireSound (findBlocks (r, detection, t), r);
    }
}

TEST_CASE ("Finder: blocks are Learn's esses", "[finder]")
{
    // Learn's own floor and no median: one block per ess Learn counts, with its peak inside.
    myzel::testing::PortableRandom rng (3);
    auto r = recordingOf (20.0, {});
    auto level = -40.0;
    for (auto& s : r.sibilanceDb)
    {
        level = std::clamp (level + 2.0 * rng.gaussian() - 0.02 * (level + 35.0), -90.0, 10.0);
        s = (float) level;
    }
    const dsp::LearnTuning learn;
    FinderTuning t;
    t.medianMs = 0.0;
    t.floorDb = learn.floorDb;
    t.hangoverMs = learn.hangoverMs;
    t.minLengthMs = learn.minLengthMs;

    dsp::EssCandidates candidates;
    candidates.prepare (32.0 / 48000.0, learn);
    std::vector<float> levels;
    auto peak = 0.0f;
    for (const auto s : r.sibilanceDb)
        if (candidates.push (s, learn.floorDb, 0.0f, peak))
            levels.push_back (peak);
    if (candidates.flush (peak))
        levels.push_back (peak);

    const auto f = findBlocks (r, Detection::voice, t);
    REQUIRE (levels.size() > 10);
    REQUIRE (f.blocks.size() == levels.size());
    for (size_t i = 0; i < levels.size(); ++i)
    {
        auto holdsPeak = false;
        for (size_t k = 0; k < r.sibilanceDb.size(); ++k)
            if (const auto at = ((double) k + 0.5) * 32.0 / 48000.0; at >= f.blocks[i].start && at < f.blocks[i].end)
                holdsPeak = holdsPeak || std::abs (r.sibilanceDb[k] - levels[i]) < 1.0e-6f;
        REQUIRE (holdsPeak);
    }
}

namespace
{
    /** What a scan collects from the chain (the display feed's history) over `in`. */
    Recording scan (const std::vector<float>& in, double rate, LatencyMode latency, int block)
    {
        const juce::ScopedNoDenormals noDenormals;
        auto chain = std::make_unique<dsp::HaliteChain>();
        chain->prepare (rate, block, 1, latency);
        dsp::ChainSettings s;
        s.detector.latency = latency;

        Recording r;
        r.sampleRate = rate;
        r.samplesPerRecord = chain->feed().recordSamples();
        auto audio = in;
        audio.resize (in.size() + 8192, 0.0f);
        std::vector<dsp::HistoryRecord> records (512);
        std::int64_t cursor = 0;
        const auto wanted = in.size() / (size_t) r.samplesPerRecord;
        for (size_t pos = 0; pos < audio.size(); pos += (size_t) block)
        {
            auto* channel = audio.data() + pos;
            chain->process (&channel, 1, (int) std::min ((size_t) block, audio.size() - pos), s);
            const auto n = chain->feed().history().read (cursor, records.data(), (int) records.size());
            for (int i = 0; i < n && r.sibilanceDb.size() < wanted; ++i)
            {
                r.sibilanceDb.push_back (records[(size_t) i].sibilanceDb);
                r.inputPeak.push_back (records[(size_t) i].inputPeak);
            }
        }
        return r;
    }
}

TEST_CASE ("Finder: labelled speech through the chain", "[finder][corpus]")
{
    // A guard on the committed excerpts, 3 s each from a cold start; the gates run on VCTK (HaliteMeasure blocks).
    auto tokens = 0, covered = 0;
    std::vector<float> startMs, endMs;
    for (const auto& entry : corpus::committedTier (juce::File (HALITE_TEST_DATA_DIR).getChildFile ("corpus")))
    {
        corpus::Recording rec;
        juce::String error;
        INFO (entry.id);
        REQUIRE (corpus::load (entry, rec, error));
        const auto r = scan (rec.audio, rec.sampleRate, LatencyMode::normal, 512);
        const auto f = findBlocks (r, Detection::voice);
        requireSound (f, r);
        if (entry.sung)
            REQUIRE (f.blocks.empty());

        for (const auto& seg : rec.labels)
        {
            if (corpus::sibilantIndex (seg.phone) < 0)
                continue;
            ++tokens;
            for (const auto& b : f.blocks)
                if (std::min (b.end, seg.end) - std::max (b.start, seg.start) >= std::min (0.015, 0.5 * (seg.end - seg.start)))
                {
                    ++covered;
                    startMs.push_back ((float) std::abs (1000.0 * (b.start - seg.start)));
                    endMs.push_back ((float) std::abs (1000.0 * (b.end - seg.end)));
                    break;
                }
        }
    }
    const auto median = [] (std::vector<float> v) {
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) (v.size() / 2), v.end());
        return v[v.size() / 2];
    };
    CAPTURE (tokens, covered);
    REQUIRE (tokens == 55);
    REQUIRE (covered >= 50);
    REQUIRE (median (startMs) <= 15.0f);
    REQUIRE (median (endMs) <= 15.0f);
}

TEST_CASE ("Finder: the scan reads the same in both latency modes", "[finder][corpus]")
{
    const auto entries = corpus::committedTier (juce::File (HALITE_TEST_DATA_DIR).getChildFile ("corpus"));
    corpus::Recording rec;
    juce::String error;
    REQUIRE (corpus::load (entries.front(), rec, error));
    const auto a = findBlocks (scan (rec.audio, rec.sampleRate, LatencyMode::normal, 512), Detection::voice);
    const auto b = findBlocks (scan (rec.audio, rec.sampleRate, LatencyMode::live, 480), Detection::voice);
    REQUIRE (! a.blocks.empty());
    REQUIRE (a.blocks.size() == b.blocks.size());
    for (size_t i = 0; i < a.blocks.size(); ++i)
    {
        CAPTURE (i, a.blocks[i].start, b.blocks[i].start);
        REQUIRE_THAT (a.blocks[i].start, WithinAbs (b.blocks[i].start, 0.002));
        REQUIRE_THAT (a.blocks[i].end, WithinAbs (b.blocks[i].end, 0.002));
        REQUIRE_THAT (a.blocks[i].levelDb, WithinAbs (b.blocks[i].levelDb, 0.5));    // one step of a column
    }
}
