// The song's edits (src/dsp/blocks/NOTES.md, Scan, edits, session): what a new scan leaves of the old one, the user's
// edits, the same audio told from another, the plan; and random sequences of it all.

#include "dsp/blocks/SongEdit.h"

#include "common/dsp/FloatCompare.h"
#include "common/testing/PortableRandom.h"
#include "dsp/detector/DetectorProbe.h"
#include "support/Corpus.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <set>

using namespace halite;
using namespace halite::dsp::blocks;
using myzel::testing::PortableRandom;

namespace
{
    constexpr double settled = 0.0;

    struct Ess
    {
        double start = 0.0, end = 0.0;
        float levelDb = -5.0f;
    };

    /** A made-up performance: a peak per column that changes from syllable to syllable, louder by `gainDb`, and its esses. */
    Found scanOf (unsigned seed, double from, double to, const std::vector<Ess>& esses, float gainDb = 0.0f)
    {
        Found f;
        f.stretch.firstColumn = (std::int64_t) std::llround (from / columnSeconds);
        const auto end = (std::int64_t) std::llround (to / columnSeconds);
        for (auto c = f.stretch.firstColumn; c < end; ++c)
        {
            // By place, so that two scans of one song agree wherever they start.
            const auto syllable = c / 24;
            PortableRandom of (seed * 7919u + (unsigned) (syllable + 100000));
            const auto level = -30.0f + 24.0f * of.uniformFloat (0.0f, 1.0f);
            const auto shape = 8.0f * std::abs (std::sin (0.13f * (float) (c % 24) + of.uniformFloat (0.0f, 3.0f)));
            const auto time = ((double) c + 0.5) * columnSeconds;
            auto s = -50.0f;
            for (const auto& e : esses)
                if (time >= e.start && time < e.end)
                    s = e.levelDb;
            f.stretch.columns.push_back ({ toByte (level - shape + gainDb), toByte (s) });
        }
        for (const auto& e : esses)
            if (e.start >= from && e.end <= to)
            {
                Block b;
                b.start = b.foundStart = e.start;
                b.end = b.foundEnd = e.end;
                b.levelDb = e.levelDb;
                f.blocks.push_back (b);
            }
        return f;
    }

    const std::vector<Ess> verse { { 1.0, 1.1, -5.0f }, { 2.0, 2.08, -8.0f }, { 3.5, 3.65, -2.0f }, { 5.0, 5.1, -12.0f }, { 8.0, 8.1, -4.0f } };

    Song scanned (unsigned seed = 1)
    {
        Song song;
        merge (song, scanOf (seed, 0.0, 10.0, verse), {}, settled);
        return song;
    }

    juce::String problemIn (const Song& song)
    {
        std::set<std::uint32_t> ids;
        const Block* before = nullptr;
        for (const auto& b : song.blocks)
        {
            if (b.end - b.start < minBlockSeconds - 1.0e-6)
                return "a block is too short";
            if (before != nullptr && before->end > b.start)
                return "two blocks overlap";
            if (b.id == 0 || b.id >= song.nextId || ! ids.insert (b.id).second)
                return "an id is not unique";
            if (std::abs (b.trimDb) > trimLimitDb || ! std::isfinite (b.levelDb))
                return "a level is out of range";
            for (const auto& s : song.stretches)
                if (const auto columns = columnsIn (s, b.start, b.end);
                    b.start >= s.start() && b.end <= s.end() && ! columns.empty() && ! myzel::dsp::isExactly (levelOf (columns), b.levelDb))
                    return "a level is not its columns'";
            before = &b;
        }
        for (size_t i = 0; i < song.stretches.size(); ++i)
            if (song.stretches[i].columns.empty() || (i > 0 && song.stretches[i - 1].endColumn() >= song.stretches[i].firstColumn))
                return "stretches touch";
        for (size_t i = 0; i < song.outdated.size(); ++i)
            if (song.outdated[i].firstColumn >= song.outdated[i].endColumn || (i > 0 && song.outdated[i - 1].endColumn > song.outdated[i].firstColumn))
                return "outdated ranges overlap";
        return {};
    }
}

TEST_CASE ("SongEdit: a scan is what was found, and the same scan again changes nothing", "[blocks][songedit]")
{
    auto song = scanned();
    REQUIRE (song.blocks.size() == verse.size());
    REQUIRE (song.stretches.size() == 1);
    CHECK (problemIn (song) == juce::String());

    song.blocks[1].trimDb = -2.0f;
    song.blocks[2].off = true;
    REQUIRE (setEdges (song, song.blocks[3].id, 4.95, 5.2));
    const auto drawn = add (song, 6.0, 6.2);
    REQUIRE (drawn != 0);

    const auto before = song;
    const auto report = merge (song, scanOf (1, 0.0, 10.0, verse), {}, settled);
    CHECK ((song == before));
    CHECK (report.found == 6);
    CHECK (report.kept == 4);
    CHECK (report.lost == 0);
}

TEST_CASE ("SongEdit: a new scan replaces its own stretch only", "[blocks][songedit]")
{
    auto song = scanned();
    const auto first = song.blocks.front().id, last = song.blocks.back().id;
    merge (song, scanOf (2, 1.5, 6.0, { { 2.5, 2.6 }, { 4.0, 4.2 } }), {}, settled);

    REQUIRE (song.blocks.size() == 4);
    CHECK (song.blocks[0].id == first);
    CHECK (song.blocks[3].id == last);
    CHECK (song.blocks[1].start == Catch::Approx (2.5));
    CHECK (song.stretches.size() == 1);
    CHECK (problemIn (song) == juce::String());

    // Another stretch, apart; then the gap between them filled: one stretch.
    merge (song, scanOf (1, 12.0, 14.0, { { 13.0, 13.1 } }), {}, settled);
    CHECK (song.stretches.size() == 2);
    merge (song, scanOf (1, 10.0, 12.0, {}), {}, settled);
    CHECK (song.stretches.size() == 1);
    CHECK (song.stretches[0].columns.size() == 2800);
}

TEST_CASE ("SongEdit: edits survive a new take of the scan, and not another take of the song", "[blocks][songedit]")
{
    auto song = scanned();
    const auto ids = [&] { std::vector<std::uint32_t> v; for (const auto& b : song.blocks) v.push_back (b.id); return v; }();
    song.blocks[0].trimDb = -3.0f;
    song.blocks[1].off = true;
    REQUIRE (setEdges (song, ids[2], 3.45, 3.7));
    const auto drawn = add (song, 6.0, 6.2);
    auto elsewhere = song;

    // The same audio, 5 dB louder, its edges found 8 ms later, one ess not found any more.
    auto moved = verse;
    for (auto& e : moved)
    {
        e.start += 0.008;
        e.end += 0.008;
    }
    moved.erase (moved.begin() + 1);
    const auto report = merge (song, scanOf (1, 0.0, 10.0, moved, 5.0f), {}, settled);
    CHECK (report.kept == 4);
    CHECK (report.lost == 0);
    REQUIRE (song.blocks.size() == 6);
    CHECK (find (song, ids[0])->trimDb == Catch::Approx (-3.0f));
    CHECK (find (song, ids[0])->start == Catch::Approx (1.008));
    CHECK (find (song, ids[1])->off);
    CHECK (find (song, ids[2])->start == Catch::Approx (3.45));
    CHECK (find (song, ids[2])->foundStart == Catch::Approx (3.508));
    CHECK (find (song, ids[4]) != nullptr);
    CHECK (find (song, drawn)->byHand);
    CHECK (problemIn (song) == juce::String());

    const auto other = merge (elsewhere, scanOf (99, 0.0, 10.0, verse), {}, settled);
    CHECK (other.kept == 0);
    CHECK (other.lost == 4);
    CHECK (elsewhere.blocks.size() == verse.size());
    CHECK (std::none_of (elsewhere.blocks.begin(), elsewhere.blocks.end(), [] (const Block& b) { return b.touched(); }));
    CHECK (problemIn (elsewhere) == juce::String());
}

TEST_CASE ("SongEdit: while the detector settles, and at a cut-off end, the earlier scan stays", "[blocks][songedit]")
{
    auto song = scanned();
    const auto before = song;

    // Starts just before the ess at 2.0 and stops in the middle of the one at 3.5: half an ess and a wrong one.
    auto part = scanOf (1, 1.9, 3.55, { { 1.98, 2.02, 20.0f } });
    Block cut;
    cut.start = cut.foundStart = 3.5;
    cut.end = cut.foundEnd = 3.55;
    cut.levelDb = -20.0f;
    part.blocks.push_back (cut);
    merge (song, std::move (part), {}, 0.3);
    CHECK ((song.blocks == before.blocks));
    CHECK (problemIn (song) == juce::String());

    // An ess the song's end had cut off is whole once a scan hears on, settled or not; its trim stays.
    Song cutOff;
    merge (cutOff, scanOf (1, 0.0, 3.55, { { 1.0, 1.1 }, { 3.5, 3.55 } }), {}, settled);
    cutOff.blocks[1].trimDb = -2.0f;
    const auto id = cutOff.blocks[1].id;
    merge (cutOff, scanOf (1, 3.3, 6.0, verse), {}, 0.5);
    REQUIRE (find (cutOff, id) != nullptr);
    CHECK (find (cutOff, id)->end == Catch::Approx (3.65));
    CHECK (find (cutOff, id)->trimDb == Catch::Approx (-2.0f));

    // Where nothing was known, what the settling detector found counts.
    Song fresh;
    merge (fresh, scanOf (1, 0.9, 5.0, verse), {}, 0.3);
    CHECK (fresh.blocks.front().start == Catch::Approx (1.0));

    // And so where the audio is another one now: the earlier scan's columns would tell the player it had changed for ever.
    const auto other = scanOf (2, 1.9, 5.0, { { 1.95, 2.05, -3.0f } });
    merge (song, other, {}, 0.3);
    const auto now = columnsIn (song.stretches[0], 1.9, 2.2), sung = columnsIn (other.stretch, 1.9, 2.2);
    CHECK (std::equal (now.begin(), now.end(), sung.begin(), sung.end()));
    CHECK (std::any_of (song.blocks.begin(), song.blocks.end(), [] (const Block& b) { return b.start > 1.94 && b.start < 1.96; }));
}

TEST_CASE ("SongEdit: other settings mark the rest of the song, the other Detection silences it", "[blocks][songedit]")
{
    ScanConditions wider;
    wider.detectLowHz = 3000.0f;
    auto song = scanned();
    song.blocks[4].trimDb = -2.0f;
    merge (song, scanOf (1, 0.0, 4.0, verse), wider, settled);
    REQUIRE (song.outdated.size() == 1);
    CHECK (song.outdated[0].firstColumn == 800);
    CHECK_FALSE (song.outdated[0].otherUnit);
    CHECK (song.blocks[4].levelDb == Catch::Approx (-4.0f));
    CHECK (makePlan (song)->stretches.size() == 1);
    merge (song, scanOf (1, 4.0, 10.0, verse), wider, settled);
    CHECK (song.outdated.empty());

    auto allround = wider;
    allround.detection = Detection::allround;
    merge (song, scanOf (1, 2.5, 6.0, verse), allround, settled);
    REQUIRE (song.outdated.size() == 2);
    CHECK (song.outdated[0].otherUnit);
    CHECK (song.blocks[0].levelDb == Catch::Approx (-96.0f));
    CHECK (song.blocks[2].levelDb == Catch::Approx (-2.0f));
    CHECK (song.blocks[4].trimDb == Catch::Approx (-2.0f));
    const auto plan = makePlan (song);
    REQUIRE (plan->stretches.size() == 1);
    CHECK (plan->stretches[0].firstColumn == 500);
    CHECK (plan->stretches[0].endColumn() == 1200);
    CHECK (plan->detection == Detection::allround);
    CHECK (problemIn (song) == juce::String());

    // Scanned again, everything has its level back, and the edit is still there.
    merge (song, scanOf (1, 0.0, 10.0, verse), allround, settled);
    CHECK (song.outdated.empty());
    CHECK (song.blocks[0].levelDb == Catch::Approx (-5.0f));
    CHECK (song.blocks[4].trimDb == Catch::Approx (-2.0f));

    // What a session's text or a parameter's range rounds is no other setting.
    auto rounded = allround;
    rounded.detectLowHz += 0.01f;
    CHECK (alike (allround, rounded));
    rounded.detectLowHz += 5.0f;
    CHECK_FALSE (alike (allround, rounded));
}

TEST_CASE ("SongEdit: edges keep apart, in the stretch, and measure the level again", "[blocks][songedit]")
{
    auto song = scanned();
    const auto id = song.blocks[1].id;

    REQUIRE (setEdges (song, id, 0.5, 9.0));
    CHECK (find (song, id)->start == Catch::Approx (1.1));
    CHECK (find (song, id)->end == Catch::Approx (3.5));
    CHECK (find (song, id)->edgesByHand);
    CHECK (find (song, id)->levelDb == Catch::Approx (-8.0f));

    // Off the ess, the level falls; an edge drawn past the other stops short of it.
    REQUIRE (setEdges (song, id, 2.5, 3.5));
    CHECK (find (song, id)->levelDb == Catch::Approx (-50.0f));
    REQUIRE (setEdges (song, id, 3.9, 3.5));
    CHECK (find (song, id)->end == Catch::Approx (3.5));
    CHECK (find (song, id)->start == Catch::Approx (3.5 - minBlockSeconds));
    CHECK (problemIn (song) == juce::String());

    resetToScan (song, id);
    CHECK (find (song, id)->start == Catch::Approx (2.0));
    CHECK_FALSE (find (song, id)->touched());
    CHECK (find (song, id)->levelDb == Catch::Approx (-8.0f));

    REQUIRE (setEdges (song, song.blocks.back().id, 8.0, 50.0));
    CHECK (song.blocks.back().end == Catch::Approx (10.0));
    CHECK_FALSE (setEdges (song, 4711, 1.0, 2.0));
    CHECK_FALSE (setEdges (song, id, std::nan (""), 2.0));
}

TEST_CASE ("SongEdit: blocks drawn, removed and turned off", "[blocks][songedit]")
{
    auto song = scanned();
    CHECK (add (song, 1.05, 1.06) == 0);        // in a block
    CHECK (add (song, 20.0, 20.1) == 0);        // where nothing is scanned
    const auto id = add (song, 1.15, 1.1);      // against its neighbour, drawn backwards
    REQUIRE (id != 0);
    CHECK (find (song, id)->start == Catch::Approx (1.1));
    const auto small = add (song, 6.0, 6.0);
    CHECK (find (song, small)->end - find (song, small)->start == Catch::Approx (minBlockSeconds));

    remove (song, id);
    CHECK (find (song, id) == nullptr);
    const auto found = song.blocks.front().id;
    remove (song, found);
    REQUIRE (find (song, found) != nullptr);
    CHECK (find (song, found)->off);
    CHECK (add (song, 7.0, 7.1) > small);       // no id twice
}

TEST_CASE ("SongEdit: a scan merged in pieces keeps the edits a scan in one keeps", "[blocks][songedit]")
{
    for (const auto same : { true, false })
    {
        auto whole = scanned();
        for (auto& b : whole.blocks)
            b.trimDb = -2.0f;
        auto pieces = whole;
        const auto seed = same ? 1u : 99u;
        const auto all = scanOf (seed, 0.0, 10.0, verse, 6.0f);
        const auto report = merge (whole, all, {}, settled);
        CHECK (report.kept == (same ? 5 : 0));

        const auto before = pieces.stretches;
        for (const auto [from, to] : { std::pair { 0.0, 1.6 }, { 1.59, 3.0 }, { 2.99, 4.0 }, { 3.99, 10.0 } })
        {
            const auto heard = scanOf (seed, 0.0, to, verse, 6.0f).stretch;
            const Comparison comparison { before, heard };
            merge (pieces, scanOf (seed, from, to, verse, 6.0f), {}, settled, &comparison);
        }
        CHECK ((pieces.blocks == whole.blocks));
        CHECK ((pieces.stretches == whole.stretches));
    }
}

TEST_CASE ("SongEdit: random edits and scans leave a song in order", "[blocks][songedit]")
{
    for (unsigned seed = 1; seed <= 60; ++seed)
    {
        PortableRandom rng (seed);
        const auto pick = [&rng] (int n) { return std::min (n - 1, (int) rng.uniform (0.0, (double) n)); };
        Song song;
        std::uint32_t highest = 0;

        for (int step = 0; step < 150; ++step)
        {
            const auto id = song.blocks.empty() ? 0 : song.blocks[(size_t) pick ((int) song.blocks.size())].id;
            const auto at = rng.uniform (-2.0, 30.0);
            const auto what = pick (9);
            switch (what)
            {
                case 0:
                case 1:
                {
                    std::vector<Ess> esses;
                    for (auto t = at + rng.uniform (0.0, 0.3); t < at + 6.0;)
                    {
                        const auto length = rng.uniform (0.005, 0.3);
                        esses.push_back ({ t, t + length, rng.uniformFloat (-30.0f, 10.0f) });
                        t += length + rng.uniform (0.0, 0.5);
                    }
                    ScanConditions c;
                    c.focus = pick (4) == 0 ? 0.5f : 0.0f;
                    c.detection = pick (6) == 0 ? Detection::allround : Detection::voice;
                    merge (song, scanOf ((unsigned) pick (3), at, at + rng.uniform (0.0, 6.0), esses), c, rng.uniform (0.0, 0.4));
                    break;
                }
                case 2: setEdges (song, id, at, at + rng.uniform (-1.0, 1.0)); break;
                case 3:
                    if (const auto* b = find (song, id))
                        setEdges (song, id, b->start + rng.uniform (-0.1, 0.1), b->end + rng.uniform (-0.1, 0.1));
                    break;
                case 4:
                case 5: add (song, at, at + rng.uniform (0.0, 0.4)); break;
                case 6: remove (song, id); break;
                case 7: resetToScan (song, id); break;
                default:
                    if (auto* b = find (song, id))
                        b->trimDb = rng.uniformFloat (-trimLimitDb, trimLimitDb);
                    break;
            }
            INFO ("seed " << seed << ", step " << step << ", edit " << what);
            REQUIRE (problemIn (song) == juce::String());
            REQUIRE (song.nextId >= highest);
            highest = song.nextId;

            const auto plan = makePlan (song);
            REQUIRE ((plan->blocks == song.blocks));
        }
    }
}

namespace
{
    /** A recording's columns as a scan takes them: records of 32 samples that start `shift` samples into the first, `gain` applied. */
    Stretch columnsOf (const corpus::Recording& r, int shift, float gain)
    {
        Recording scan;
        scan.sampleRate = r.sampleRate;
        scan.samplesPerRecord = 32;
        scan.firstSample = shift;
        for (auto i = (size_t) shift; i + 32 <= r.audio.size(); i += 32)
        {
            auto peak = 0.0f;
            for (size_t k = i; k < i + 32; ++k)
                peak = std::max (peak, std::abs (gain * r.audio[k]));
            scan.inputPeak.push_back (peak);
            scan.sibilanceDb.push_back (-96.0f);
        }
        return findBlocks (scan, Detection::voice).stretch;
    }
}

TEST_CASE ("SongEdit: the same speech is the same whatever its gain and grid, other speech is not", "[blocks][songedit]")
{
    std::vector<corpus::Recording> recordings;
    for (const auto& e : corpus::committedTier (juce::File (HALITE_TEST_DATA_DIR).getChildFile ("corpus")))
    {
        corpus::Recording r;
        juce::String error;
        REQUIRE (corpus::load (e, r, error));
        recordings.push_back (std::move (r));
    }

    int same = 0, sameTotal = 0, other = 0, otherTotal = 0;
    for (size_t i = 0; i < recordings.size(); ++i)
    {
        Song song;
        song.stretches.push_back (columnsOf (recordings[i], 0, 1.0f));
        for (const auto& s : recordings[i].labels)
        {
            if (corpus::sibilantIndex (s.phone) < 0)
                continue;
            for (const auto shift : { 0, 7, 16, 25 })
                for (const auto gain : { 1.0f, 0.25f, 2.0f })
                {
                    ++sameTotal;
                    same += sameAudio (song, columnsOf (recordings[i], shift, gain), s.start, s.end) ? 1 : 0;
                }
            for (size_t j = 0; j < recordings.size(); ++j)
                if (j != i)
                {
                    const auto fresh = columnsOf (recordings[j], 0, 1.0f);
                    if (fresh.end() < s.end)
                        continue;
                    ++otherTotal;
                    other += sameAudio (song, fresh, s.start, s.end) ? 1 : 0;
                }
        }
    }
    INFO ("same audio told as the same: " << same << " of " << sameTotal << "; other audio taken for it: " << other << " of " << otherTotal);
    CHECK (same == sameTotal);
    CHECK (other * 50 < otherTotal);
    REQUIRE (sameTotal > 100);
}

// How long after a transport start S is the one it would have been had the song played from before: ScanControl::settleSeconds.
TEST_CASE ("SongEdit: the detector has settled when a scan's blocks count", "[blocks][songedit][settle]")
{
    constexpr double settle = 0.5;      // ScanControl::settleSeconds
    std::array<double, 10> worst {}, sum {};
    std::array<int, 10> count {};
    std::vector<double> late;

    for (const auto& e : corpus::committedTier (juce::File (HALITE_TEST_DATA_DIR).getChildFile ("corpus")))
    {
        corpus::Recording r;
        juce::String error;
        REQUIRE (corpus::load (e, r, error));
        const auto blocksFrom = [&] (int from)
        {
            const auto* channel = r.audio.data() + from;
            const auto result = dsp::probe::run (&channel, 1, (int) r.audio.size() - from, r.sampleRate, dsp::DetectorSettings {});
            Recording scan;
            scan.sampleRate = r.sampleRate;
            scan.samplesPerRecord = result.hopSize;
            scan.firstSample = from;
            for (const auto& h : result.hops)
                scan.sibilanceDb.push_back (h.reductions[0].sibilanceDb);
            scan.inputPeak.resize (scan.sibilanceDb.size());
            return findBlocks (scan, Detection::voice).blocks;
        };

        const auto whole = blocksFrom (0);
        for (int k = 1; k < 60; ++k)
        {
            const auto from = (int) (0.041 * k * r.sampleRate);
            if (from + (int) r.sampleRate > (int) r.audio.size())
                break;
            const auto start = from / r.sampleRate;
            const auto part = blocksFrom (from);
            for (const auto& b : whole)
            {
                const auto lead = b.start - start;
                if (lead < 0.0 || lead >= 1.0 || b.levelDb < -17.0f)
                    continue;
                const auto at = std::max_element (part.begin(), part.end(), [&] (const Block& x, const Block& y)
                                                  { return std::min (x.end, b.end) - std::max (x.start, b.start) < std::min (y.end, b.end) - std::max (y.start, b.start); });
                const auto found = at != part.end() && at->end > b.start && at->start < b.end;
                const auto off = found ? std::abs ((double) at->levelDb - b.levelDb) : 24.0;
                const auto bin = (size_t) (lead * 10.0);
                worst[bin] = std::max (worst[bin], off);
                sum[bin] += off;
                ++count[bin];
                if (lead >= settle)
                    late.push_back (off);
            }
        }
    }

    juce::String table;
    for (size_t i = 0; i < worst.size(); ++i)
        table << "from " << juce::String (0.1 * (double) i, 1) << " s: " << count[i] << " esses, level off by " << juce::String (sum[i] / std::max (1, count[i]), 2) << " dB, at most " << juce::String (worst[i], 2) << "\n";
    INFO (table);
    REQUIRE (late.size() > 50);
    std::sort (late.begin(), late.end());
    // Levels are whole steps of half a dB: two at most, one for nine in ten.
    CHECK (late.back() <= 1.0);
    CHECK (late[late.size() * 9 / 10] <= 0.5);
}
