// The network and the matcher around it, without the plugin (src/dsp/net/NOTES.md, src/dsp/match/NOTES.md).

#include "support/Singer.h"

#include "SpinelNet.h"
#include "dsp/learn/Learned.h"
#include "dsp/match/Matcher.h"
#include "dsp/net/Net.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace spinel;
using namespace spinel::testing;
using analysis::TakeAnalysis;

namespace
{
    TakeAnalysis analysed (const std::vector<float>& audio, double rate, TakeAnalysis::Kind kind)
    {
        TakeAnalysis take (rate, kind);
        take.push (audio.data(), static_cast<int> (audio.size()));
        take.finish();
        return take;
    }

    double worst (const net::Vectors& a, const net::Vectors& b)
    {
        double most = 0.0;
        for (std::size_t i = 0; i < std::min (a.values.size(), b.values.size()); ++i)
            most = std::max (most, std::abs (static_cast<double> (a.values[i]) - b.values[i]));
        return most;
    }
}

TEST_CASE ("Net: the shipped weights load, damaged ones never do", "[net]")
{
    REQUIRE (net::Net::shipped().valid());
    CHECK (net::Net::shipped().run ({}).numFrames() == 0);

    const auto* data = SpinelNet::spinel_net;
    const auto size = static_cast<std::size_t> (SpinelNet::spinel_netSize);
    for (std::size_t length = 0; length < size; length += 1 + size / 97)
        CHECK_FALSE (net::Net (data, length).valid());
    std::vector<char> longer (data, data + size);
    longer.push_back (0);
    CHECK_FALSE (net::Net (longer.data(), longer.size()).valid());
    for (std::size_t byte = 0; byte < 28; ++byte)
    {
        std::vector<char> wrong (data, data + size);
        wrong[byte] = static_cast<char> (wrong[byte] ^ 0x55);
        CHECK_FALSE (net::Net (wrong.data(), wrong.size()).valid());
    }
}

TEST_CASE ("Net: one frame depends on what is near it, not on how long the take is", "[net]")
{
    const auto line = makeLine (0.3, 9.0, 5);
    const auto take = analysed (sing (line, 9.0, 48000.0), 48000.0, TakeAnalysis::Kind::lead);
    const auto bands = net::prepared (take.bands());
    const auto whole = net::Net::shipped().run (bands);
    REQUIRE (whole.numFrames() == take.numFrames());

    const auto part = net::Net::shipped().run ({ bands.begin(), bands.begin() + 1200 });
    auto same = part, start = whole;
    same.values.resize (static_cast<std::size_t> (900 * part.size));
    start.values.resize (same.values.size());
    CHECK (worst (same, start) < 1.0e-4);
}

TEST_CASE ("Match: finds every syllable at every rate, and leaves room in vowels only", "[match]")
{
    const auto line = makeLine (0.4, 11.0, 8);
    const auto loose = loosen (line, 0.120, 21);
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto lead = analysed (sing (line, 11.0, rate), rate, TakeAnalysis::Kind::lead);
        const auto dbl = analysed (sing (loose, 11.0, rate, 0.2f), rate, TakeAnalysis::Kind::dbl);
        const auto match = match::matchTakes (lead, dbl, {});
        REQUIRE (match.points.size() > 5);
        REQUIRE (match.room.size() == static_cast<std::size_t> (lead.numFrames()));

        int close = 0;
        double atStarts = 0.0, inVowels = 0.0;
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            const auto t = line[i].start;
            auto b = std::find_if (match.points.begin(), match.points.end(), [t] (const match::Point& p) { return p.lead > t; });
            auto late = b == match.points.end() ? match.points.back().late() : b->late();
            if (b != match.points.begin() && b != match.points.end())
            {
                const auto a = std::prev (b);
                late = a->late() + (b->late() - a->late()) * (t - a->lead) / (b->lead - a->lead);
            }
            close += std::abs (late - (loose[i].start - t)) < 0.020 ? 1 : 0;
            const auto roomAt = [&match] (double seconds) { const auto& r = match.room[static_cast<std::size_t> (seconds * analysis::framesPerSecond)]; return r.earlier + r.later; };
            atStarts += roomAt (t);
            inVowels += roomAt (t + 0.6 * line[i].length);
        }
        CAPTURE (rate, close, line.size(), atStarts, inVowels);
        CHECK (close >= static_cast<int> (line.size()) - 2);
        CHECK (inVowels > atStarts);
    }
}

// Other words need real voices to tell (src/dsp/match/NOTES.md, Doubt): this singer's five vowels are too alike.
TEST_CASE ("Match: a passage the double leaves out is doubtful, one it sings is not", "[match]")
{
    const auto line = makeLine (0.4, 12.0, 8);
    // Loose, or the matcher needs no points between the ends.
    const auto loose = loosen (line, 0.08, 3);
    auto missing = loose;
    std::erase_if (missing, [] (const Syllable& s) { return s.start > 5.0 && s.start < 8.0; });
    const auto lead = analysed (sing (line, 12.0, 48000.0), 48000.0, TakeAnalysis::Kind::lead);
    const auto doubtIn = [&lead] (const std::vector<float>& audio, double from, double to)
    {
        double sum = 0.0;
        int count = 0;
        for (const auto& p : match::matchTakes (lead, analysed (audio, 48000.0, TakeAnalysis::Kind::dbl), {}).points)
            if (p.lead > from && p.lead < to)
            {
                sum += p.doubt;
                ++count;
            }
        REQUIRE (count > 0);
        return sum / count;
    };
    const auto same = doubtIn (sing (loose, 12.0, 48000.0, 0.3f), 5.3, 7.7), without = doubtIn (sing (missing, 12.0, 48000.0), 5.3, 7.7);
    CAPTURE (same, without);
    CHECK (same < 3.0);
    CHECK (without >= 4.0);
}

TEST_CASE ("Match: takes with nothing in them", "[match]")
{
    const std::vector<float> silence (48000, 0.0f), nothing;
    for (const auto* a : { &silence, &nothing })
        for (const auto* b : { &silence, &nothing })
        {
            const auto match = match::matchTakes (analysed (*a, 48000.0, TakeAnalysis::Kind::lead), analysed (*b, 48000.0, TakeAnalysis::Kind::dbl), {});
            for (const auto& p : match.points)
                CHECK (std::abs (p.late()) < 0.010);
        }
}

TEST_CASE ("Room: none around a point the user moved, and it survives the session", "[match][state]")
{
    learn::Region region;
    region.sampleRate = 48000.0;
    region.start = 48000;
    region.frames.resize (1000);
    region.leadLevels.resize (1000, 80);
    region.points = { { 1.0, 1.05 }, { 2.0, 2.1 }, { 3.0, 3.02, 4.5 }, { 4.0, 4.0 } };
    region.room.assign (1000, { 20, 35 });

    learn::Edits edits;
    edits.points.push_back ({ 3.0, 3.15 });       // song seconds: 2.0 in the region
    const auto room = learn::roomWithEdits (region, edits);
    CHECK (room[100].later == 35);
    CHECK (room[210].later == 0);
    CHECK (room[590].earlier == 0);
    CHECK (room[700].earlier == 20);

    const auto bytes = learn::toBytes (region);
    const auto back = learn::fromBytes (bytes.data(), bytes.size());
    REQUIRE (back);
    CHECK (back->points[2].unsure());
    CHECK_FALSE (back->points[1].unsure());

    // Two points put as near as a drag allows both stay, wherever the region starts.
    for (int i = 0; i < 2000; ++i)
    {
        learn::Region far;
        far.sampleRate = 48000.0;
        far.start = 4801 * i;
        far.frames.resize (600);
        const auto lead = far.startSeconds() + 1.0 + 0.0013 * i / 3.0;
        CHECK (learn::pointsWithEdits (far, { { { lead, lead }, { lead + 0.030, lead + 0.030 } }, {}, {}, {} }).size() == 2);
    }

    learn::Learned known;
    known.regions.push_back (*back);
    CHECK (learn::numToCheck (known) == 1);
    known.edits.leftAlone.push_back ({ back->points[2].dbl - 0.1 + back->startSeconds(), back->points[2].dbl + 0.1 + back->startSeconds() });
    CHECK (learn::numToCheck (known) == 0);
    known.edits = {};
    known.edits.points.push_back ({ back->points[2].lead + back->startSeconds(), back->points[2].dbl + 0.01 + back->startSeconds() });
    CHECK (learn::numToCheck (known) == 0);
    CHECK (back->room[500].earlier == 20);
    CHECK (back->room[999].later == 35);
}

TEST_CASE ("Keep and Remove: a match is the same one after another Learn, and a removed one leaves no room", "[match][edits]")
{
    learn::Region region;
    region.sampleRate = 48000.0;
    region.start = 48000;
    region.frames.resize (1000);
    region.leadLevels.resize (1000, 80);
    region.points = { { 1.0, 1.05 }, { 2.0, 2.1, 5.0 }, { 3.0, 3.02, 4.5 }, { 4.0, 4.0 } };
    region.room.assign (1000, { 20, 35 });
    learn::Learned known { { region }, {} };
    REQUIRE (learn::numToCheck (known) == 2);

    known.edits.kept.push_back ({ 3.0, 3.1 });
    CHECK (learn::numToCheck (known) == 1);
    known.edits.removed.push_back ({ 4.0, 4.02 });
    CHECK (learn::numToCheck (known) == 0);
    CHECK (learn::pointsWithEdits (region, known.edits).size() == 3);
    const auto room = learn::roomWithEdits (region, known.edits);
    CHECK (room[300].later == 35);      // before the match in front of it
    CHECK (room[500].later == 0);
    CHECK (room[700].later == 0);
    CHECK (room[900].later == 35);

    // Learned again, every match lands some milliseconds away.
    for (auto& p : known.regions[0].points)
        p = { p.lead + 0.004, p.dbl - 0.003, p.doubt };
    CHECK (learn::numToCheck (known) == 0);
    CHECK (learn::pointsWithEdits (known.regions[0], known.edits).size() == 3);
    // Another word at the same time of the double is another match.
    known.regions[0].points[1].lead += 0.05;
    CHECK (learn::numToCheck (known) == 1);

    auto other = known.edits;
    CHECK (learn::sameEdits (known.edits, other));
    other.kept[0].lead += 1.0;
    CHECK_FALSE (learn::sameEdits (known.edits, other));
}
