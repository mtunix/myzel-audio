#include "dsp/match/Matcher.h"

#include "dsp/match/Evidence.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace spinel::match
{

using analysis::framesPerSecond;

namespace
{
    constexpr float floorBelowPeakDb = 45.0f, phraseDb = -30.0f;
    constexpr int phraseGap = 12;           // frames below phraseDb between two phrases
    constexpr int beyondEnds = 100;         // frames an outermost point speaks for
    constexpr int doubtReach = 30;          // frames on either side of a point

    /** Levels against the take's peak, and where sounds start. */
    struct Take
    {
        explicit Take (const analysis::TakeAnalysis& a) : level (a.windowLevelsDb()), onset (a.onsets())
        {
            const auto peak = level.empty() ? 0.0f : *std::max_element (level.begin(), level.end());
            for (auto& v : level)
                v = std::max (-floorBelowPeakDb, v - peak);
        }
        int size() const noexcept { return static_cast<int> (level.size()); }
        float levelAt (int k) const noexcept { return k >= 0 && k < size() ? level[static_cast<std::size_t> (k)] : -floorBelowPeakDb; }
        double onsetAt (int k) const noexcept { return k >= 0 && k < size() ? static_cast<double> (onset[static_cast<std::size_t> (k)]) : 0.0; }

        std::vector<float> level, onset;
    };

    struct Knot
    {
        int frame = 0;          // of the lead
        double shift = 0.0;     // frames
    };

    /** The likeliest shift for every lead frame, moving at most one frame each. */
    std::vector<int> bestPath (const Evidence& evidence, const Take& lead, const Take& dbl, const MatchTuning& t)
    {
        const auto frames = evidence.frames(), range = evidence.range();
        const auto width = static_cast<std::size_t> (2 * range + 1);
        std::vector<int> path (static_cast<std::size_t> (frames), 0);
        std::vector<double> cost (width, 0.0), next (width);
        std::vector<std::int8_t> from (static_cast<std::size_t> (frames) * width, 0);
        for (int i = 0; i < frames; ++i)
        {
            for (std::size_t o = 0; o < width; ++o)
            {
                auto best = cost[o];
                std::int8_t step = 0;
                if (i > 0 && o > 0 && cost[o - 1] + t.stepPenalty < best)
                {
                    best = cost[o - 1] + t.stepPenalty;
                    step = -1;
                }
                if (i > 0 && o + 1 < width && cost[o + 1] + t.stepPenalty < best)
                {
                    best = cost[o + 1] + t.stepPenalty;
                    step = 1;
                }
                const auto shift = static_cast<int> (o) - range;
                const auto starts = std::abs (lead.onsetAt (i) - dbl.onsetAt (i + shift));
                next[o] = best + static_cast<double> (evidence.at (i, shift)) + t.onsetWeight * starts + t.restPenalty * std::abs (shift);
                from[static_cast<std::size_t> (i) * width + o] = step;
            }
            std::swap (cost, next);
        }
        auto o = std::min_element (cost.begin(), cost.end()) - cost.begin();
        for (int i = frames - 1; i >= 0; --i)
        {
            path[static_cast<std::size_t> (i)] = static_cast<int> (o) - range;
            o += from[static_cast<std::size_t> (i) * width + static_cast<std::size_t> (o)];
        }
        return path;
    }

    /** A point at every syllable start, phrase start and phrase end of the lead, and wherever the path bends between two. */
    std::vector<Knot> placeKnots (const std::vector<int>& path, const Take& lead, const Take& dbl, int range, const MatchTuning& t)
    {
        // How well the two takes' starts line up with the double `shift` frames later, 60 ms around lead frame i.
        const auto agreement = [&] (int i, int shift)
        {
            double xy = 0.0, xx = 1.0e-3, yy = 1.0e-3;
            for (int k = -6; k <= 6; ++k)
            {
                const auto x = lead.onsetAt (i + k), y = dbl.onsetAt (i + k + shift);
                xy += x * y;
                xx += x * x;
                yy += y * y;
            }
            return xy / std::sqrt (xx * yy);
        };

        // The path moves in whole frames: 35 ms of it averaged.
        const auto frames = static_cast<int> (path.size());
        std::vector<double> smooth (path.size());
        for (int i = 0; i < frames; ++i)
        {
            const auto from = std::max (0, i - 3), to = std::min (frames - 1, i + 3);
            for (int k = from; k <= to; ++k)
                smooth[static_cast<std::size_t> (i)] += path[static_cast<std::size_t> (k)];
            smooth[static_cast<std::size_t> (i)] /= to - from + 1;
        }
        const auto smoothAt = [&] (int i) { return smooth[static_cast<std::size_t> (std::clamp (i, 0, frames - 1))]; };

        std::vector<Knot> knots;
        const auto add = [&knots] (int frame, double shift)
        {
            if (knots.empty() || (frame > knots.back().frame + 6 && frame + shift > knots.back().frame + knots.back().shift + 6))
                knots.push_back ({ frame, shift });
        };
        const auto snap = static_cast<int> (t.snapFrames);
        for (int i = 1; i + 1 < frames; ++i)
        {
            auto quietBefore = true, quietAfter = true;
            for (int k = 1; k <= phraseGap; ++k)
            {
                quietBefore = quietBefore && lead.levelAt (i - k) <= phraseDb;
                quietAfter = quietAfter && lead.levelAt (i + k) <= phraseDb;
            }
            if (quietBefore && lead.levelAt (i) > phraseDb)
            {
                add (i, smoothAt (i + 1));
                continue;
            }

            // A syllable starts in the lead: its partner is where the path says, settled on the two starts.
            const auto shift = smoothAt (i);
            const auto nearest = static_cast<int> (std::lround (shift));
            const auto here = lead.onsetAt (i);
            auto isPeak = here > t.onsetThreshold;
            for (int k = 1; k <= 8 && isPeak; ++k)
                isPeak = here >= lead.onsetAt (i - k) && here > lead.onsetAt (i + k);
            if (isPeak && dbl.levelAt (i + nearest + 4) > -floorBelowPeakDb + 8.0f)
            {
                auto best = nearest;
                auto bestValue = agreement (i, nearest);
                for (int s = std::max (-range, nearest - snap); s <= std::min (range, nearest + snap); ++s)
                    if (const auto v = agreement (i, s) - t.snapPenalty * std::abs (s - shift); v > bestValue)
                    {
                        bestValue = v;
                        best = s;
                    }
                add (i, best == nearest ? shift : best);
            }
            else if (quietAfter && lead.levelAt (i - 1) > phraseDb && lead.levelAt (i) <= phraseDb)
                add (i, shift);
        }

        const auto bend = t.bend * framesPerSecond;
        for (std::size_t n = 1; n < knots.size();)
        {
            const auto a = knots[n - 1], b = knots[n];
            int worst = -1;
            auto worstBy = bend;
            for (int i = a.frame + 7; i < b.frame - 6; ++i)
            {
                const auto line = a.shift + (b.shift - a.shift) * (i - a.frame) / (b.frame - a.frame);
                if (const auto by = std::abs (smoothAt (i) - line); by > worstBy && lead.levelAt (i) > phraseDb)
                {
                    worstBy = by;
                    worst = i;
                }
            }
            const auto shift = smoothAt (std::max (0, worst));
            if (worst >= 0 && worst + shift > a.frame + a.shift + 2 && worst + shift < b.frame + b.shift - 2)
                knots.insert (knots.begin() + static_cast<std::ptrdiff_t> (n), { worst, shift });
            else
                ++n;
        }
        return knots;
    }

    /** Moves every point to where the evidence along the lines beside it is best, and drops those that explain little. */
    class Settling
    {
    public:
        Settling (std::vector<Knot>& k, const Evidence& e, double cost) : knots (k), evidence (e), pointCost (cost) {}

        void run()
        {
            for (int round = 0; round < 2; ++round)
            {
                for (std::size_t n = 0; n < knots.size(); ++n)
                    settle (n);
                drop();
            }
        }

    private:
        double line (Knot a, Knot b) const
        {
            double sum = 0.0;
            for (int i = std::max (0, a.frame); i < std::min (b.frame, evidence.frames()); ++i)
                sum += static_cast<double> (evidence.between (i, static_cast<float> (a.shift + (b.shift - a.shift) * (i - a.frame) / (b.frame - a.frame))));
            return sum;
        }

        /** The evidence on both sides of point n, were it at `shift`. */
        double beside (std::size_t n, double shift) const
        {
            const Knot here { knots[n].frame, shift };
            const auto before = n > 0 ? knots[n - 1] : Knot { here.frame - beyondEnds, shift };
            const auto after = n + 1 < knots.size() ? knots[n + 1] : Knot { here.frame + beyondEnds, shift };
            return line (before, here) + line (here, after);
        }

        bool fits (std::size_t n, double shift) const
        {
            const auto at = [] (const Knot& k) { return k.frame + k.shift; };
            const auto here = knots[n].frame + shift;
            return std::abs (shift) <= evidence.range() && (n == 0 || here >= at (knots[n - 1]) + 3.0)
                && (n + 1 >= knots.size() || here <= at (knots[n + 1]) - 3.0);
        }

        void settle (std::size_t n)
        {
            auto best = beside (n, knots[n].shift);
            for (const auto step : { 2.0, 1.0, 0.5 })
                for (auto moved = true; moved;)
                {
                    moved = false;
                    for (const auto shift : { knots[n].shift - step, knots[n].shift + step })
                        if (const auto cost = fits (n, shift) ? beside (n, shift) : best; cost < best - 1.0e-6)
                        {
                            best = cost;
                            knots[n].shift = shift;
                            moved = true;
                            break;
                        }
                }
        }

        /** What the evidence loses without point n; the outermost two always stay. */
        double worth (std::size_t n) const
        {
            if (n == 0 || n + 1 >= knots.size())
                return std::numeric_limits<double>::max();
            return line (knots[n - 1], knots[n + 1]) - line (knots[n - 1], knots[n]) - line (knots[n], knots[n + 1]);
        }

        void drop()
        {
            std::vector<double> worths;
            for (std::size_t n = 0; n < knots.size(); ++n)
                worths.push_back (worth (n));
            while (! worths.empty())
            {
                const auto least = std::min_element (worths.begin(), worths.end());
                if (*least >= pointCost)
                    break;
                const auto n = static_cast<std::size_t> (least - worths.begin());
                knots.erase (knots.begin() + static_cast<std::ptrdiff_t> (n));
                worths.erase (least);
                settle (n - 1);
                settle (n);
                for (auto k = n < 3 ? 0 : n - 3; k < std::min (n + 3, knots.size()); ++k)
                    worths[k] = worth (k);
            }
        }

        std::vector<Knot>& knots;
        const Evidence& evidence;
        double pointCost;
    };

    /** The shift at every lead frame: straight lines between the points, and the outermost ones' beyond them. */
    std::vector<double> shiftsAlong (const std::vector<Knot>& knots, int frames)
    {
        std::vector<double> shifts;
        std::size_t n = 0;
        for (int i = 0; i < frames; ++i)
        {
            while (n + 1 < knots.size() && knots[n + 1].frame <= i)
                ++n;
            const auto& a = knots[n];
            const auto between = i > a.frame && n + 1 < knots.size();
            shifts.push_back (between ? a.shift + (knots[n + 1].shift - a.shift) * (i - a.frame) / (knots[n + 1].frame - a.frame) : a.shift);
        }
        return shifts;
    }

    std::vector<double> costAlong (const std::vector<Knot>& knots, const Evidence& evidence)
    {
        auto along = shiftsAlong (knots, evidence.frames());
        for (int i = 0; i < evidence.frames(); ++i)
            along[static_cast<std::size_t> (i)] = static_cast<double> (evidence.between (i, static_cast<float> (along[static_cast<std::size_t> (i)])));
        return along;
    }

    std::vector<Room> findRoom (const std::vector<Knot>& knots, const Evidence& evidence, const MatchTuning& t)
    {
        std::vector<Room> room (static_cast<std::size_t> (evidence.frames()));
        const auto most = static_cast<int> (t.mostRoom * framesPerSecond);
        constexpr auto msPerFrame = 1000 / framesPerSecond;
        const auto shifts = shiftsAlong (knots, evidence.frames());
        for (int i = 0; i < evidence.frames(); ++i)
        {
            const auto centre = std::clamp (static_cast<int> (std::lround (shifts[static_cast<std::size_t> (i)])), -evidence.range(), evidence.range());
            const auto limit = evidence.at (i, centre) + static_cast<float> (t.roomCost);
            const auto reach = [&] (int direction)
            {
                int steps = 0;
                while (steps < most && std::abs (centre + (steps + 1) * direction) <= evidence.range() && evidence.at (i, centre + (steps + 1) * direction) <= limit)
                    ++steps;
                return static_cast<std::uint8_t> (steps * msPerFrame);
            };
            room[static_cast<std::size_t> (i)] = { reach (-1), reach (1) };
        }
        return room;
    }
}

Match matchTakes (const analysis::TakeAnalysis& leadTake, const analysis::TakeAnalysis& dblTake, const MatchOptions& options)
{
    if (leadTake.numFrames() == 0 || dblTake.numFrames() == 0)
        return {};
    const auto range = std::max (1, static_cast<int> (std::lround (options.range * framesPerSecond)));
    const Evidence evidence (leadTake, dblTake, range);
    const Take lead (leadTake), dbl (dblTake);
    auto knots = placeKnots (bestPath (evidence, lead, dbl, options.tuning), lead, dbl, evidence.range(), options.tuning);
    if (knots.empty())
        return { {}, std::vector<Room> (static_cast<std::size_t> (evidence.frames())) };
    Settling (knots, evidence, options.tuning.pointCost).run();

    Match match;
    match.room = findRoom (knots, evidence, options.tuning);
    const auto along = costAlong (knots, evidence);
    for (const auto& k : knots)
    {
        const auto from = along.begin() + std::clamp (k.frame - doubtReach, 0, evidence.frames()), to = along.begin() + std::clamp (k.frame + doubtReach, 0, evidence.frames());
        match.points.push_back ({ static_cast<double> (k.frame) / framesPerSecond, (k.frame + k.shift) / framesPerSecond,
                                  from == to ? 0.0 : std::accumulate (from, to, 0.0) / static_cast<double> (to - from) });
    }
    return match;
}

} // namespace spinel::match
