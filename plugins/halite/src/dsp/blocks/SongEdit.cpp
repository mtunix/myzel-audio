#include "dsp/blocks/SongEdit.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <utility>

namespace halite::dsp::blocks
{

namespace
{
    // NOTES.md, Scan, edits, session: The same audio.
    constexpr double sameStartSeconds = 0.030;
    constexpr double levelContextSeconds = 2.0, compareContextSeconds = 0.1;
    constexpr float quietDb = -60.0f, largestDifferenceDb = 20.0f, sameAudioDb = 2.5f;
    constexpr size_t enoughColumns = 60;

    // Times to the microsecond and levels to 0.01 dB: what the session's text holds, so a restored song is the saved one.
    double rounded (double seconds) noexcept { return std::round (seconds * 1.0e6) / 1.0e6; }
    float rounded (float db) noexcept { return (float) (std::round ((double) db * 100.0) / 100.0); }

    using Range = std::pair<std::int64_t, std::int64_t>;    // columns, the end not included

    /** The first column whose centre lies at or after `seconds`. */
    std::int64_t columnFrom (double seconds) noexcept { return (std::int64_t) std::ceil (seconds / columnSeconds - 0.5); }
    std::int64_t columnAt (double seconds) noexcept { return (std::int64_t) std::floor (seconds / columnSeconds); }

    const Stretch* stretchAt (const std::vector<Stretch>& stretches, std::int64_t column) noexcept
    {
        const auto after = std::upper_bound (stretches.begin(), stretches.end(), column,
                                             [] (std::int64_t c, const Stretch& s) { return c < s.firstColumn; });
        return after != stretches.begin() && std::prev (after)->endColumn() > column ? &*std::prev (after) : nullptr;
    }

    const Column* columnOf (const std::vector<Stretch>& stretches, std::int64_t column) noexcept
    {
        const auto* s = stretchAt (stretches, column);
        return s != nullptr ? &s->columns[(size_t) (column - s->firstColumn)] : nullptr;
    }

    bool isOfOtherUnit (const std::vector<Outdated>& outdated, std::int64_t column) noexcept
    {
        return std::any_of (outdated.begin(), outdated.end(),
                            [=] (const Outdated& o) { return o.otherUnit && column >= o.firstColumn && column < o.endColumn; });
    }

    /** The block's level from its columns, by the song's guard; as it is where nothing is scanned. */
    void measure (const Song& song, Block& b) noexcept
    {
        if (const auto* s = stretchAt (song.stretches, columnAt (0.5 * (b.start + b.end))))
            if (const auto columns = columnsIn (*s, b.start, b.end); ! columns.empty())
                b.levelDb = levelOf (columns, song.options.guardMs);
    }

    double overlap (const Block& a, const Block& b) noexcept { return std::min (a.end, b.end) - std::max (a.start, b.start); }

    /** Two blocks on one ess, not neighbours whose edges moved a little. */
    bool coverOneEss (const Block& a, const Block& b) noexcept
    {
        return overlap (a, b) >= 0.5 * std::min (a.end - a.start, b.end - b.start);
    }

    void sort (std::vector<Block>& blocks)
    {
        std::sort (blocks.begin(), blocks.end(), [] (const Block& a, const Block& b) { return a.start < b.start; });
    }

    bool isLongEnough (const Block& b) noexcept { return b.end - b.start >= minBlockSeconds - 1.0e-9; }

    /** Sets blocks apart: of two that overlap, the user's edges stand and the other gives way; what is left too short goes. */
    void setApart (std::vector<Block>& blocks, MergeReport& report)
    {
        sort (blocks);
        std::vector<Block> apart;
        apart.reserve (blocks.size());
        const auto drop = [&] (const Block& b)
        {
            if (b.touched())
            {
                --report.kept;
                ++report.lost;
            }
        };
        const auto weight = [] (const Block& b) { return b.byHand || b.edgesByHand ? 2 : b.touched() ? 1 : 0; };

        for (auto b : blocks)
        {
            auto gone = false;
            while (! gone && ! apart.empty() && apart.back().end > b.start)
            {
                auto& before = apart.back();
                if (weight (before) >= weight (b))
                {
                    b.start = before.end;
                    gone = ! isLongEnough (b);
                }
                else
                {
                    before.end = b.start;
                    if (isLongEnough (before))
                        break;
                    drop (before);
                    apart.pop_back();
                }
            }
            if (gone)
                drop (b);
            else
                apart.push_back (b);
        }
        blocks = std::move (apart);
    }

    /** The new columns over the old ones but where `keepsOld`, and stretches that then touch joined. */
    template <typename KeepsOld>
    void splice (std::vector<Stretch>& stretches, Stretch fresh, KeepsOld&& keepsOld)
    {
        std::vector<Stretch> result;
        for (auto& s : stretches)
        {
            if (s.endColumn() < fresh.firstColumn || s.firstColumn > fresh.endColumn())
            {
                result.push_back (std::move (s));
                continue;
            }

            for (auto c = std::max (s.firstColumn, fresh.firstColumn); c < std::min (s.endColumn(), fresh.endColumn()); ++c)
                if (keepsOld (c))
                    fresh.columns[(size_t) (c - fresh.firstColumn)] = s.columns[(size_t) (c - s.firstColumn)];

            if (s.firstColumn < fresh.firstColumn)
            {
                fresh.columns.insert (fresh.columns.begin(), s.columns.begin(), s.columns.begin() + (std::ptrdiff_t) (fresh.firstColumn - s.firstColumn));
                fresh.firstColumn = s.firstColumn;
            }
            if (s.endColumn() > fresh.endColumn())
                fresh.columns.insert (fresh.columns.end(), s.columns.begin() + (std::ptrdiff_t) (fresh.endColumn() - s.firstColumn), s.columns.end());
        }
        result.push_back (std::move (fresh));
        std::sort (result.begin(), result.end(), [] (const Stretch& a, const Stretch& b) { return a.firstColumn < b.firstColumn; });
        stretches = std::move (result);
    }

    /** Hands `keep` what of `range` lies outside [first, end). */
    template <typename Keep>
    void cutOut (const Range& range, std::int64_t first, std::int64_t end, Keep&& keep)
    {
        if (range.first < first)
            keep (Range { range.first, std::min (range.second, first) });
        if (range.second > end)
            keep (Range { std::max (range.first, end), range.second });
    }

    void takeOffOutdated (std::vector<Outdated>& outdated, std::int64_t first, std::int64_t end)
    {
        std::vector<Outdated> left;
        for (const auto& o : outdated)
            cutOut ({ o.firstColumn, o.endColumn }, first, end, [&] (const Range& r) { left.push_back ({ r.first, r.second, o.otherUnit }); });
        outdated = std::move (left);
    }

    /** What the song holds becomes an earlier scan's; of the other Detection, its levels mean nothing now. */
    void outdate (Song& song, const ScanConditions& now)
    {
        const auto otherUnit = song.conditions.detection != now.detection;
        const auto before = std::exchange (song.outdated, {});

        for (auto& s : song.stretches)
        {
            for (auto c = s.firstColumn; c < s.endColumn();)
            {
                const auto first = c;
                const auto other = otherUnit || isOfOtherUnit (before, c);
                while (c < s.endColumn() && (otherUnit || isOfOtherUnit (before, c)) == other)
                    ++c;
                song.outdated.push_back ({ first, c, other });
            }
            if (otherUnit)
                for (auto& column : s.columns)
                    column.sibilance = 0;
        }
        if (otherUnit)
            for (auto& b : song.blocks)
                b.levelDb = toDb (0);
        song.conditions = now;
    }

    struct Pair
    {
        size_t old = 0, fresh = 0;
        double overlap = 0.0, distance = 0.0;
    };

    /** Which new block is which old one: by overlap, then by starts close together, each at most once. For every new one the old one's index, or -1. */
    std::vector<int> matches (const std::vector<Block>& old, const std::vector<Block>& fresh)
    {
        std::vector<Pair> pairs;
        for (size_t f = 0, from = 0; f < fresh.size(); ++f)
        {
            // Both are sorted and apart, so their ends rise with their starts.
            while (from < old.size() && old[from].end < fresh[f].start && old[from].start < fresh[f].start - sameStartSeconds)
                ++from;
            for (auto o = from; o < old.size() && old[o].start < std::max (fresh[f].end, fresh[f].start + sameStartSeconds); ++o)
            {
                const auto over = std::max (0.0, overlap (old[o], fresh[f]));
                const auto distance = std::abs (old[o].start - fresh[f].start);
                if (over > 0.0 || distance <= sameStartSeconds)
                    pairs.push_back ({ o, f, over, distance });
            }
        }
        std::stable_sort (pairs.begin(), pairs.end(), [] (const Pair& a, const Pair& b)
                          { return a.overlap > b.overlap || (a.overlap >= b.overlap && a.distance < b.distance); });

        std::vector<int> oldOf (fresh.size(), -1);
        std::vector<bool> taken (old.size(), false);
        for (const auto& p : pairs)
            if (! taken[p.old] && oldOf[p.fresh] < 0)
            {
                taken[p.old] = true;
                oldOf[p.fresh] = (int) p.old;
            }
        return oldOf;
    }

    bool soundsAlike (const std::vector<Stretch>& before, const Stretch& fresh, double from, double to)
    {
        const auto difference = [&] (std::int64_t c) -> std::optional<float>
        {
            const auto* was = columnOf (before, c);
            if (was == nullptr || c < fresh.firstColumn || c >= fresh.endColumn())
                return {};
            const auto a = toDb (was->peak), b = toDb (fresh.columns[(size_t) (c - fresh.firstColumn)].peak);
            if (std::max (a, b) <= quietDb)
                return {};
            return std::max (b, quietDb) - std::max (a, quietDb);
        };

        std::vector<float> around;
        for (auto c = columnFrom (from - levelContextSeconds); c < columnFrom (to + levelContextSeconds); ++c)
            if (const auto d = difference (c))
                around.push_back (*d);
        if (around.size() < enoughColumns)
            return true;
        const auto middle = around.begin() + (std::ptrdiff_t) (around.size() / 2);
        std::nth_element (around.begin(), middle, around.end());
        const auto level = *middle;

        auto sum = 0.0f;
        auto n = 0;
        for (auto c = columnFrom (from - compareContextSeconds); c < columnFrom (to + compareContextSeconds); ++c)
            if (const auto d = difference (c))
            {
                sum += std::min (std::abs (*d - level), largestDifferenceDb);
                ++n;
            }
        return n == 0 || sum / (float) n <= sameAudioDb;
    }

    /** The room around a place that no other block takes, inside the scanned stretch it lies in. */
    std::pair<double, double> roomAround (const Song& song, double seconds, std::uint32_t except) noexcept
    {
        std::pair room { -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity() };
        if (const auto* s = stretchAt (song.stretches, columnAt (seconds)))
            room = { s->start(), s->end() };
        for (const auto& b : song.blocks)
        {
            if (b.id == except)
                continue;
            if (0.5 * (b.start + b.end) < seconds)
                room.first = std::max (room.first, b.end);
            else
                room.second = std::min (room.second, b.start);
        }
        return room;
    }
}

bool alike (const ScanConditions& a, const ScanConditions& b) noexcept
{
    const auto close = [] (float x, float y) { return std::abs (x - y) <= 1.0e-4f * std::max ({ 1.0f, std::abs (x), std::abs (y) }); };
    return a.detection == b.detection && a.stereo == b.stereo && a.key == b.key && close (a.detectLowHz, b.detectLowHz)
           && close (a.detectHighHz, b.detectHighHz) && close (a.focus, b.focus) && close (a.keyHpfHz, b.keyHpfHz);
}

bool sameAudio (const Song& song, const Stretch& fresh, double from, double to)
{
    return soundsAlike (song.stretches, fresh, from, to);
}

MergeReport merge (Song& song, Found found, const ScanConditions& conditions, double settle, const Comparison* comparison)
{
    MergeReport report;
    if (found.stretch.columns.empty())
        return report;

    const auto start = found.stretch.start(), end = found.stretch.end();
    const auto firstColumn = found.stretch.firstColumn, endColumn = found.stretch.endColumn();
    const auto settled = firstColumn + (std::int64_t) std::ceil (std::max (settle, 0.0) / columnSeconds);

    const auto& audioBefore = comparison != nullptr ? comparison->before : song.stretches;
    const auto& audioNow = comparison != nullptr ? comparison->heard : found.stretch;
    std::vector<bool> same (song.blocks.size(), true);
    for (size_t i = 0; i < song.blocks.size(); ++i)
        if (const auto& b = song.blocks[i]; b.end > start && b.start < end)
            same[i] = soundsAlike (audioBefore, audioNow, b.start, b.end);

    if (! song.empty() && ! alike (song.conditions, conditions))
        outdate (song, conditions);
    song.conditions = conditions;

    // Only while the detector settled: what is known there, if it is known in this unit and of this audio.
    const auto settlesOnSame = soundsAlike (audioBefore, audioNow, start, (double) std::min (settled, endColumn) * columnSeconds);
    std::vector<bool> keptOld;
    for (auto c = firstColumn; c < std::min (settled, endColumn); ++c)
        keptOld.push_back (settlesOnSame && columnOf (song.stretches, c) != nullptr && ! isOfOtherUnit (song.outdated, c));
    const auto keepsOld = [&] (std::int64_t c)
    { return c >= firstColumn && c - firstColumn < (std::int64_t) keptOld.size() && keptOld[(size_t) (c - firstColumn)]; };

    // An ess the earlier scan's end cut off, and this one heard on: even while the detector settled, the whole one counts.
    const auto wasCutOff = [&] (const Block& b)
    {
        const auto* s = stretchAt (song.stretches, columnAt (b.start));
        return s != nullptr && ! b.byHand && ! b.edgesByHand && b.start >= start && b.end > s->end() - columnSeconds && s->endColumn() < endColumn;
    };
    std::vector<Block> cutOffEsses;
    std::copy_if (song.blocks.begin(), song.blocks.end(), std::back_inserter (cutOffEsses), wasCutOff);
    const auto isWholeNow = [&] (const Block& b)
    { return std::any_of (cutOffEsses.begin(), cutOffEsses.end(), [&] (const Block& was) { return coverOneEss (was, b); }); };

    // What this scan has nothing to say about stays: outside it, cut by its ends, in the time it took to settle.
    std::vector<Block> result, old;
    std::vector<bool> oldSame;
    for (size_t i = 0; i < song.blocks.size(); ++i)
    {
        const auto& b = song.blocks[i];
        const auto outside = b.end <= start || b.start >= end;
        if (outside || b.start < start || (b.end > end && same[i]) || (keepsOld (columnAt (b.start)) && ! wasCutOff (b)))
        {
            result.push_back (b);
            report.kept += ! outside && b.touched() ? 1 : 0;
        }
        else
        {
            old.push_back (b);
            oldSame.push_back (same[i]);
        }
    }

    std::vector<Block> fresh;
    for (auto b : found.blocks)
    {
        b.start = rounded (b.start);
        b.end = rounded (b.end);
        b.foundStart = rounded (b.foundStart);
        b.foundEnd = rounded (b.foundEnd);
        b.levelDb = rounded (b.levelDb);
        if (isLongEnough (b) && (! keepsOld (columnAt (b.start)) || isWholeNow (b))
            && std::none_of (result.begin(), result.end(), [&] (const Block& stays) { return coverOneEss (stays, b); }))
            fresh.push_back (b);
    }
    sort (fresh);

    splice (song.stretches, std::move (found.stretch), keepsOld);
    takeOffOutdated (song.outdated, firstColumn, endColumn);

    const auto oldOf = matches (old, fresh);
    std::vector<bool> matched (old.size(), false);
    for (size_t f = 0; f < fresh.size(); ++f)
    {
        auto b = fresh[f];
        if (oldOf[f] < 0)
        {
            b.id = song.nextId++;
            result.push_back (b);
            continue;
        }

        const auto o = (size_t) oldOf[f];
        const auto& was = old[o];
        matched[o] = true;
        b.id = was.id;
        if (was.touched() && oldSame[o])
        {
            ++report.kept;
            b.trimDb = was.trimDb;
            b.off = was.off;
            b.byHand = was.byHand;
            b.edgesByHand = was.edgesByHand;
            if (was.byHand || was.edgesByHand)
            {
                b.start = was.start;
                b.end = was.end;
            }
            if (was.byHand)
            {
                b.foundStart = was.foundStart;
                b.foundEnd = was.foundEnd;
            }
        }
        else if (was.touched())
        {
            ++report.lost;
        }
        result.push_back (b);
    }

    for (size_t o = 0; o < old.size(); ++o)
    {
        if (matched[o] || ! old[o].touched())
            continue;
        ++(oldSame[o] ? report.kept : report.lost);
        if (oldSame[o])
            result.push_back (old[o]);
    }

    setApart (result, report);
    song.blocks = std::move (result);
    for (auto& b : song.blocks)
        if (b.end > start && b.start < end)
        {
            measure (song, b);
            ++report.found;
        }
    return report;
}

const Block* find (const Song& song, std::uint32_t id) noexcept
{
    const auto at = std::find_if (song.blocks.begin(), song.blocks.end(), [id] (const Block& b) { return b.id == id; });
    return id != 0 && at != song.blocks.end() ? &*at : nullptr;
}

Block* find (Song& song, std::uint32_t id) noexcept
{
    return const_cast<Block*> (find (std::as_const (song), id));
}

bool setEdges (Song& song, std::uint32_t id, double start, double end)
{
    auto* b = find (song, id);
    if (b == nullptr || ! std::isfinite (start) || ! std::isfinite (end))
        return false;

    const auto [low, high] = roomAround (song, 0.5 * (b->start + b->end), id);
    if (high - low < minBlockSeconds)
        return false;

    // The edge that moved gives way to the one that stands.
    const auto startMoves = std::abs (start - b->start) > std::abs (end - b->end);
    start = std::clamp (start, low, high);
    end = std::clamp (end, low, high);
    if (end - start < minBlockSeconds)
    {
        start = startMoves ? std::max (low, end - minBlockSeconds) : std::min (start, high - minBlockSeconds);
        end = start + minBlockSeconds;
    }

    b->start = rounded (start);
    b->end = rounded (end);
    b->edgesByHand = ! b->byHand && (std::abs (start - b->foundStart) > 1.0e-9 || std::abs (end - b->foundEnd) > 1.0e-9);
    measure (song, *b);
    return true;
}

std::uint32_t add (Song& song, double start, double end)
{
    if (! std::isfinite (start) || ! std::isfinite (end))
        return 0;
    if (end < start)
        std::swap (start, end);

    const auto middle = 0.5 * (start + end);
    if (stretchAt (song.stretches, columnAt (middle)) == nullptr
        || std::any_of (song.blocks.begin(), song.blocks.end(), [=] (const Block& b) { return middle >= b.start && middle < b.end; }))
        return 0;

    const auto [low, high] = roomAround (song, middle, 0);
    if (high - low < minBlockSeconds)
        return 0;

    Block b;
    b.start = std::clamp (std::min (start, middle - 0.5 * minBlockSeconds), low, high - minBlockSeconds);
    b.end = std::clamp (std::max (end, middle + 0.5 * minBlockSeconds), b.start + minBlockSeconds, high);
    b.start = b.foundStart = rounded (b.start);
    b.end = b.foundEnd = rounded (b.end);
    b.byHand = true;
    measure (song, b);
    b.id = song.nextId++;
    song.blocks.insert (std::upper_bound (song.blocks.begin(), song.blocks.end(), b, [] (const Block& x, const Block& y) { return x.start < y.start; }), b);
    return b.id;
}

void remove (Song& song, std::uint32_t id)
{
    auto* b = find (song, id);
    if (b == nullptr)
        return;
    if (b->byHand)
        song.blocks.erase (song.blocks.begin() + (b - song.blocks.data()));
    else
        b->off = true;
}

void resetToScan (Song& song, std::uint32_t id)
{
    if (auto* b = find (song, id))
    {
        b->trimDb = 0.0f;
        b->off = false;
        setEdges (song, id, b->foundStart, b->foundEnd);
    }
}

void setOptions (Song& song, const Options& options)
{
    const auto before = std::exchange (song.options, options.valid());
    if (song.options.guardMs != before.guardMs)
        for (auto& b : song.blocks)
            measure (song, b);
}

std::unique_ptr<Plan> makePlan (const Song& song)
{
    auto plan = std::make_unique<Plan>();
    plan->detection = song.conditions.detection;
    plan->blocks = song.blocks;
    plan->options = song.options;

    for (const auto& s : song.stretches)
    {
        // Where the levels are of the other unit the live detector works (NOTES.md, Changed settings).
        std::vector<Range> parts { { s.firstColumn, s.endColumn() } };
        for (const auto& o : song.outdated)
            if (o.otherUnit)
            {
                std::vector<Range> left;
                for (const auto& p : parts)
                    cutOut (p, o.firstColumn, o.endColumn, [&] (const Range& r) { left.push_back (r); });
                parts = std::move (left);
            }
        for (const auto& [first, end] : parts)
            plan->stretches.push_back ({ first, { s.columns.begin() + (std::ptrdiff_t) (first - s.firstColumn),
                                                  s.columns.begin() + (std::ptrdiff_t) (end - s.firstColumn) } });
    }
    return plan;
}

} // namespace halite::dsp::blocks
