#include "dsp/edit/Plan.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace spinel::edit
{

using analysis::framesPerSecond;
using analysis::SpliceFrame;

namespace
{
    constexpr double loosenessAtHalf = 0.060;       // seconds
    constexpr double leastLooseness = 0.004;        // nobody hears less, and following it costs joins
    constexpr double strayBeyond = 0.030;           // how far outside the looseness the search still looks

    constexpr double gapBelowPeakDb = 38.0;
    constexpr double gapFade = 0.010, longestFade = 0.020, shortestFade = 0.004;
    constexpr int dwell = 5;                        // frames from one join to the next, at least

    /** Joins by lag n go forward as 2 n, back as 2 n + 1. */
    using Move = std::int8_t;
    constexpr Move stay = -1, gap = 100;
    constexpr Move lastLagMove = 2 * static_cast<Move> (analysis::numLags) - 1;

    /** Finds the offsets for one stretch (frames `begin` … `end` of song time) that starts and ends at none. */
    class Search
    {
    public:
        Search (const std::vector<match::Point>& pointsIn, const std::vector<match::Room>& roomIn, const std::vector<SpliceFrame>& framesIn, double rate, double loosenessIn, double shareIn, double rangeIn, const PlanTuning& tuningIn)
            : tuning (tuningIn), points (pointsIn), room (roomIn), frames (framesIn), sampleRate (rate), hop (rate / framesPerSecond), perMs (rate / 1000.0),
              looseness (loosenessIn * 1000.0), share (shareIn), reach (static_cast<int> (std::ceil (rangeIn * 1000.0))),
              quietFrom (framesIn.size(), -1), quietTo (framesIn.size(), -1)
        {
            int peak = 0;
            for (const auto& f : frames)
                peak = std::max (peak, static_cast<int> (f.level));
            gapLevel = std::max (12, peak - static_cast<int> (gapBelowPeakDb));

            const auto count = static_cast<int> (frames.size());
            for (int k = 0; k < count;)
            {
                auto end = k;
                while (end < count && frames[static_cast<std::size_t> (end)].level <= gapLevel)
                    ++end;
                // Two frames in from both edges: the joins' fades stay in the quiet.
                for (int q = k + 2; q < end - 2; ++q)
                {
                    quietFrom[static_cast<std::size_t> (q)] = k + 2;
                    quietTo[static_cast<std::size_t> (q)] = end - 3;
                }
                k = std::max (end, k + 1);
            }
        }

        void run (int begin, int end, Plan& plan) const
        {
            const auto length = end - begin;
            if (length <= 2 * dwell)
                return;

            struct Cell
            {
                double cost = std::numeric_limits<double>::infinity();
                int offset = 0;             // samples, exact
                std::int16_t from = -1;     // the bucket it came from
                Move move = stay;
            };
            struct Step
            {
                std::int16_t from;
                Move move;
            };
            struct Row
            {
                int first = 0;
                std::vector<Step> steps;
            };

            // Buckets of 1 ms, each holding the cheapest way to be about there.
            const auto width = static_cast<std::size_t> (2 * reach + 1);
            std::vector<std::vector<Cell>> ahead (dwell + 1, std::vector<Cell> (width));
            std::vector<Row> rows (static_cast<std::size_t> (length));
            const auto bucketOf = [&] (int offset) { return static_cast<int> (std::lround (offset / perMs)) + reach; };
            ahead[0][static_cast<std::size_t> (reach)].cost = 0.0;

            // Costs summed over the frames so far, so a join can pay for its whole dwell at once.
            std::vector<Cell> now;
            std::size_t point = 0;
            const auto wishAt = [&] (int frame, std::size_t& hint)
            {
                const auto t = static_cast<double> (frame) / framesPerSecond;
                if (points.empty())
                    return 0.0;
                while (hint + 1 < points.size() && points[hint + 1].lead <= t)
                    ++hint;
                const auto& a = points[hint];
                if (t <= a.lead || hint + 1 >= points.size())
                    return share * a.late() * 1000.0;
                const auto& b = points[hint + 1];
                return share * (a.late() + (b.late() - a.late()) * (t - a.lead) / (b.lead - a.lead)) * 1000.0;
            };
            std::vector<double> wish (static_cast<std::size_t> (length));
            for (int i = 0; i < length; ++i)
                wish[static_cast<std::size_t> (i)] = std::clamp (wishAt (begin + i, point), -static_cast<double> (reach), static_cast<double> (reach));

            const auto frameCost = [&] (int i, int offset)
            {
                const auto source = sourceFrame (begin + i, offset);
                const auto loud = loudness (source);
                const auto shifted = offset / perMs - wish[static_cast<std::size_t> (i)];
                const auto away = std::abs (shifted);
                const auto outside = std::max (0.0, away - allowed (begin + i, shifted > 0.0)) / 10.0;
                return (loud * tuning.stray * outside * outside + (0.1 + loud) * tuning.offCentre * away) / framesPerSecond;
            };

            for (int i = 0; i < length; ++i)
            {
                now.swap (ahead[0]);
                for (std::size_t d = 0; d < dwell; ++d)
                    ahead[d].swap (ahead[d + 1]);
                ahead[dwell].assign (width, {});

                const auto centre = wish[static_cast<std::size_t> (i)];
                auto low = static_cast<int> (std::floor (centre - allowed (begin + i, false) - strayBeyond * 1000.0)) + reach;
                auto high = static_cast<int> (std::ceil (centre + allowed (begin + i, true) + strayBeyond * 1000.0)) + reach;
                // Both ends of the stretch hold no shift, so no shift stays within reach everywhere.
                low = std::clamp (std::min (low, reach), 0, 2 * reach);
                high = std::clamp (std::max (high, reach), 0, 2 * reach);

                auto& row = rows[static_cast<std::size_t> (i)];
                row.first = low;
                row.steps.resize (static_cast<std::size_t> (high - low + 1));

                // The cheapest way into every quiet run a state's source stands in: from it to anywhere in the run.
                struct Way { int run = -1; double cost = 0.0; int bucket = 0; };
                std::vector<Way> ways;
                for (int b = low; b <= high; ++b)
                {
                    const auto& c = now[static_cast<std::size_t> (b)];
                    row.steps[static_cast<std::size_t> (b - low)] = { c.from, c.move };
                    if (! std::isfinite (c.cost))
                        continue;
                    const auto run = quietRun (sourceFrame (begin + i, c.offset));
                    if (run < 0)
                        continue;
                    auto way = std::find_if (ways.begin(), ways.end(), [run] (const Way& w) { return w.run == run; });
                    if (way == ways.end())
                        ways.push_back ({ run, c.cost, b });
                    else if (c.cost < way->cost)
                        *way = { run, c.cost, b };
                }

                const auto offer = [&] (int steps, int offset, double cost, int fromBucket, Move move)
                {
                    const auto b = bucketOf (offset);
                    if (b < 0 || b > 2 * reach || i + steps >= length)
                        return;
                    auto& cell = ahead[static_cast<std::size_t> (steps - 1)][static_cast<std::size_t> (b)];
                    if (cost < cell.cost)
                        cell = { cost, offset, static_cast<std::int16_t> (fromBucket), move };
                };

                for (int b = low; b <= high; ++b)
                {
                    const auto c = now[static_cast<std::size_t> (b)];
                    if (! std::isfinite (c.cost))
                        continue;
                    offer (1, c.offset, c.cost + frameCost (i, c.offset), b, stay);
                    for (Move move = 0; move <= lastLagMove; ++move)
                    {
                        int offset = 0;
                        double cost = 0.0;
                        if (i > 0 && join (begin + i, c.offset, move, offset, cost))
                        {
                            cost += c.cost;
                            // Nearly every join ends where another way already stands for less; no need to sum its lateness.
                            const auto to = bucketOf (offset);
                            if (to < 0 || to > 2 * reach || cost >= now[static_cast<std::size_t> (to)].cost)
                                continue;
                            for (int d = 0; d < dwell && i + d < length; ++d)
                                cost += frameCost (i + d, offset);
                            offer (dwell, offset, cost, b, move);
                        }
                    }
                }

                if (i > 0 && ! ways.empty())
                    for (int b = low; b <= high; ++b)
                    {
                        const auto offset = gapOffset (b, wish[static_cast<std::size_t> (i)]);
                        const auto run = quietRun (sourceFrame (begin + i, offset));
                        const auto way = std::find_if (ways.begin(), ways.end(), [run] (const Way& w) { return w.run == run; });
                        if (run < 0 || way == ways.end() || way->bucket == b)
                            continue;
                        auto cost = way->cost + tuning.gapJoin;
                        for (int d = 0; d < dwell && i + d < length; ++d)
                            cost += frameCost (i + d, offset);
                        offer (dwell, offset, cost, way->bucket, gap);
                    }
                now.assign (width, {});
            }

            finish (begin, length, rows, wish, plan);
        }

    private:
        int sourceFrame (int songFrame, int offset) const { return songFrame + static_cast<int> (std::lround (offset / hop)); }
        const SpliceFrame* at (int k) const { return k >= 0 && k < static_cast<int> (frames.size()) ? &frames[static_cast<std::size_t> (k)] : nullptr; }
        int quietRun (int k) const { return k >= 0 && k < static_cast<int> (quietFrom.size()) ? quietFrom[static_cast<std::size_t> (k)] : -1; }

        double loudness (int k) const
        {
            const auto* f = at (k);
            return f == nullptr ? 0.0 : std::clamp ((static_cast<double> (f->level) - gapLevel) / 25.0, 0.0, 1.0);
        }

        /** What a frame may be off by at no cost, in ms: the user's looseness, or more where nobody could tell. */
        double allowed (int frame, bool later) const noexcept
        {
            const auto k = static_cast<std::size_t> (frame);
            return k < room.size() ? std::max (looseness, static_cast<double> (later ? room[k].later : room[k].earlier)) : looseness;
        }

        int gapOffset (int bucket, double wished) const
        {
            const auto ms = std::abs (bucket - reach - wished) <= 0.5 ? wished : static_cast<double> (bucket - reach);
            return static_cast<int> (std::lround (ms * perMs));
        }

        /** The offset after a join at a song frame, and what the join costs. */
        bool join (int songFrame, int offset, Move move, int& after, double& cost) const
        {
            const auto which = static_cast<std::size_t> (move / 2);
            const auto forward = move % 2 == 0;
            auto k = sourceFrame (songFrame, offset);
            const auto lagAt = [&] (int frame) { const auto* f = at (frame); return f == nullptr ? 0 : static_cast<int> (f->lag[which]); };
            auto lag = lagAt (k);
            if (! forward)
            {
                // The lag belongs to the earlier of the two places: one lag back from here.
                k -= static_cast<int> (std::lround (lag / hop));
                lag = lagAt (k);
            }
            const auto* here = at (k);
            if (here == nullptr || lag == 0)
                return false;

            auto change = 0;
            for (int n = k - 1; n <= k + static_cast<int> (std::lround (lag / hop)) + 1; ++n)
                if (const auto* f = at (n))
                    change = std::max (change, static_cast<int> (f->change));
            const auto mismatch = 1.0 - here->match[which] / 255.0;
            const auto tonal = 1.0 - 0.8 * here->noise / 255.0;
            // From a quiet place into a loud one is as plain as the loud one.
            const auto loud = std::max (loudness (k), loudness (k + static_cast<int> (std::lround (lag / hop))));
            cost = tuning.join + (tuning.mismatch * mismatch * tonal + tuning.change * change / 255.0) * (0.15 + loud);
            after = offset + (forward ? lag : -lag);
            return true;
        }

        template <typename Rows>
        void finish (int begin, int length, const Rows& rows, const std::vector<double>& wish, Plan& plan) const
        {
            // The cheapest end is the state the last row holds nearest to no shift that was reached at all.
            struct Taken { int frame, bucket; Move move; };
            std::vector<Taken> taken;
            int bucket = reach, i = length - 1;
            const auto stepAt = [&] (int row, int b) { return rows[static_cast<std::size_t> (row)].steps[static_cast<std::size_t> (b - rows[static_cast<std::size_t> (row)].first)]; };
            for (int away = 0; away <= reach; ++away)
            {
                const auto reached = [&] (int b)
                {
                    const auto& row = rows[static_cast<std::size_t> (i)];
                    return b >= row.first && b < row.first + static_cast<int> (row.steps.size()) && stepAt (i, b).from >= 0;
                };
                if (reached (reach + away) || reached (reach - away))
                {
                    bucket = reached (reach + away) ? reach + away : reach - away;
                    break;
                }
            }
            while (i > 0)
            {
                const auto step = stepAt (i, bucket);
                if (step.from < 0)
                    break;
                const auto back = step.move == stay ? 1 : dwell;
                if (step.move != stay)
                    taken.push_back ({ i - back, bucket, step.move });
                bucket = step.from;
                i -= back;
            }
            std::reverse (taken.begin(), taken.end());

            int offset = 0;
            for (const auto& t : taken)
            {
                const auto at64 = static_cast<std::int64_t> (std::llround ((begin + t.frame) * hop));
                int after = 0;
                auto fade = static_cast<int> (gapFade * sampleRate);
                auto equalPower = true;
                if (t.move == gap)
                    after = gapOffset (t.bucket, wish[static_cast<std::size_t> (t.frame)]);
                else
                {
                    double cost = 0.0;
                    if (! join (begin + t.frame, offset, t.move, after, cost))
                        continue;
                    const auto lag = std::abs (after - offset);
                    fade = std::clamp (lag, static_cast<int> (shortestFade * sampleRate), static_cast<int> (std::min (longestFade, 0.012 * (1 + t.move / 4)) * sampleRate));
                    const auto* here = this->at (sourceFrame (begin + t.frame, std::min (offset, after)));
                    equalPower = here == nullptr || here->match[static_cast<std::size_t> (t.move / 2)] < 128;
                }
                if (after != offset)
                    plan.push_back ({ at64, offset, after, fade, equalPower });
                offset = after;
            }
            if (offset != 0)
            {
                const auto fade = static_cast<int> (gapFade * sampleRate);
                plan.push_back ({ static_cast<std::int64_t> (std::llround ((begin + length) * hop)) - fade, offset, 0, fade, true });
            }
        }

        const PlanTuning& tuning;
        const std::vector<match::Point>& points;
        const std::vector<match::Room>& room;
        const std::vector<SpliceFrame>& frames;
        double sampleRate, hop, perMs, looseness, share;
        int reach, gapLevel = 0;
        std::vector<int> quietFrom, quietTo;
    };
}

double allowedLooseness (double tightness) noexcept
{
    return tightness <= 0.0 ? 1.0e9 : loosenessAtHalf * (1.0 - std::min (1.0, tightness)) / tightness;
}

double correction (double late, double tightness) noexcept
{
    const auto allowed = allowedLooseness (tightness);
    return late - std::clamp (late, -allowed, allowed);
}

Plan makePlan (const std::vector<match::Point>& points, const std::vector<match::Room>& room, const std::vector<SpliceFrame>& frames,
               const std::vector<Protected>& leftAlone, double sampleRate, const PlanOptions& options)
{
    Plan plan;
    if (frames.empty() || points.empty() || options.tightness <= 0.0)
        return plan;

    const auto looseness = options.proportional ? leastLooseness : std::clamp (allowedLooseness (options.tightness), leastLooseness, options.range);
    const Search search (points, room, frames, sampleRate, looseness, options.proportional ? options.tightness : 1.0, options.range, options.tuning);

    // Every stretch between what is left alone starts and ends with no shift.
    auto alone = leftAlone;
    std::sort (alone.begin(), alone.end(), [] (const Protected& a, const Protected& b) { return a.from < b.from; });
    const auto count = static_cast<int> (frames.size());
    // Half of a join's fade lies either side of it: none may reach into what is left alone.
    const auto clear = 0.5 * longestFade;
    int begin = 0;
    for (const auto& p : alone)
    {
        const auto from = std::clamp (static_cast<int> (std::floor ((p.from - clear) * framesPerSecond)), begin, count);
        search.run (begin, from, plan);
        begin = std::clamp (static_cast<int> (std::ceil ((p.to + clear) * framesPerSecond)), from, count);
    }
    search.run (begin, count, plan);
    return plan;
}

} // namespace spinel::edit
