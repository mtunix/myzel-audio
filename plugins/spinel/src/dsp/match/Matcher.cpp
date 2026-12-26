#include "dsp/match/Matcher.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace spinel::match
{

using analysis::Features;
using analysis::framesPerSecond;
using analysis::numCoefficients;

namespace
{
    constexpr double levelLimitDb = 25.0;
    constexpr double floorBelowPeakDb = 45.0;

    double peakOf (const Features& f)
    {
        return f.size() > 0 ? static_cast<double> (*std::max_element (f.levelDb.begin(), f.levelDb.end())) : 0.0;
    }

    /** A take ready to compare: levels against its own peak, and how much each frame counts. */
    struct Take
    {
        explicit Take (const Features& f)
            : features (f), level (static_cast<std::size_t> (f.size())), weight (level.size()), slope (level.size())
        {
            const auto peak = peakOf (f);
            for (int k = 0; k < f.size(); ++k)
            {
                const auto i = static_cast<std::size_t> (k);
                level[i] = std::max (-floorBelowPeakDb, static_cast<double> (f.levelDb[i]) - peak);
                weight[i] = std::clamp ((level[i] + floorBelowPeakDb) / 20.0, 0.0, 1.0);
                const auto before = static_cast<std::size_t> (std::max (0, k - 3)), after = static_cast<std::size_t> (std::min (f.size() - 1, k + 3));
                for (std::size_t c = 0; c < numCoefficients; ++c)
                    slope[i][c] = f.shape[after][c] - f.shape[before][c];
            }
        }
        const Features& features;
        std::vector<double> level, weight;
        std::vector<std::array<float, numCoefficients>> slope;
    };

    double distance (const Take& a, int i, const Take& b, int j, const MatchTuning& t, const std::array<double, numCoefficients>& weights)
    {
        const auto x = static_cast<std::size_t> (i), y = static_cast<std::size_t> (j);
        double shape = 0.0, slope = 0.0;
        for (std::size_t c = 0; c < numCoefficients; ++c)
        {
            const double d = a.features.shape[x][c] - b.features.shape[y][c];
            const double s = a.slope[x][c] - b.slope[y][c];
            shape += weights[c] * d * d;
            slope += weights[c] * s * s;
        }
        const auto level = std::min (levelLimitDb, std::abs (a.level[x] - b.level[y]));
        const auto sounding = std::sqrt (a.weight[x] * b.weight[y]);
        const auto shaped = (shape + t.slopeWeight * slope) / numCoefficients;
        const auto starts = t.onsetWeight * std::abs (static_cast<double> (a.features.onset[x]) - b.features.onset[y]);
        return sounding * shaped + t.levelWeight * level + starts;
    }
}

std::vector<int> matchFrames (const Features& lead, const Features& dbl, const MatchOptions& options, double* costOut)
{
    const auto frames = lead.size();
    const auto range = std::max (1, static_cast<int> (std::lround (options.range * framesPerSecond)));
    const auto width = 2 * range + 1;
    std::vector<int> path (static_cast<std::size_t> (frames), 0);
    if (frames == 0 || dbl.size() == 0)
        return path;

    const auto& t = options.tuning;
    const Take a (lead), b (dbl);
    std::array<double, numCoefficients> weights;
    for (std::size_t c = 0; c < weights.size(); ++c)
        weights[c] = 1.0 + (t.higherWeight - 1.0) * static_cast<double> (c) / (numCoefficients - 1);
    constexpr auto far = std::numeric_limits<double>::max() / 4.0;

    std::vector<double> cost (static_cast<std::size_t> (width), 0.0), next (cost.size());
    std::vector<std::int8_t> from (static_cast<std::size_t> (frames) * static_cast<std::size_t> (width), 0);

    for (int i = 0; i < frames; ++i)
    {
        for (int o = 0; o < width; ++o)
        {
            const auto shift = o - range;
            const auto j = i + shift;
            auto best = i == 0 ? 0.0 : cost[static_cast<std::size_t> (o)];
            std::int8_t step = 0;
            if (i > 0)
            {
                if (o > 0 && cost[static_cast<std::size_t> (o - 1)] + t.stepPenalty < best)
                {
                    best = cost[static_cast<std::size_t> (o - 1)] + t.stepPenalty;
                    step = -1;
                }
                if (o + 1 < width && cost[static_cast<std::size_t> (o + 1)] + t.stepPenalty < best)
                {
                    best = cost[static_cast<std::size_t> (o + 1)] + t.stepPenalty;
                    step = 1;
                }
            }
            const auto inside = j >= 0 && j < dbl.size();
            const auto here = inside ? distance (a, i, b, j, t, weights) : t.levelWeight * levelLimitDb;
            next[static_cast<std::size_t> (o)] = std::min (far, best + here + t.restPenalty * std::abs (shift));
            from[static_cast<std::size_t> (i) * static_cast<std::size_t> (width) + static_cast<std::size_t> (o)] = step;
        }
        std::swap (cost, next);
    }

    if (costOut != nullptr)
        *costOut = *std::min_element (cost.begin(), cost.end());
    auto o = static_cast<int> (std::min_element (cost.begin(), cost.end()) - cost.begin());
    for (int i = frames - 1; i >= 0; --i)
    {
        path[static_cast<std::size_t> (i)] = o - range;
        o += from[static_cast<std::size_t> (i) * static_cast<std::size_t> (width) + static_cast<std::size_t> (o)];
    }
    return path;
}

std::size_t closestVoice (const Features& lead, const std::vector<Features>& dbl, const MatchOptions& options)
{
    std::size_t best = 0;
    auto bestCost = std::numeric_limits<double>::max();
    for (std::size_t v = 0; v < dbl.size(); ++v)
    {
        double cost = 0.0;
        matchFrames (lead, dbl[v], options, &cost);
        if (cost < bestCost)
        {
            bestCost = cost;
            best = v;
        }
    }
    return best;
}

std::vector<Point> matchTakes (const analysis::TakeAnalysis& lead, const analysis::TakeAnalysis& dbl, const MatchOptions& options)
{
    const auto leadFeatures = lead.features (0);
    std::vector<Features> perVoice;
    for (std::size_t v = 0; v < dbl.numVoices(); ++v)
        perVoice.push_back (dbl.features (v));
    if (leadFeatures.size() == 0 || perVoice.front().size() == 0)
        return {};

    constexpr int enough = 60 * framesPerSecond;
    auto voice = std::size_t { 0 };
    if (leadFeatures.size() <= enough)
        voice = closestVoice (leadFeatures, perVoice, options);
    else
    {
        // From half a second before the lead first sounds.
        const auto loud = peakOf (leadFeatures) - 30.0;
        const auto first = std::find_if (leadFeatures.levelDb.begin(), leadFeatures.levelDb.end(), [loud] (float db) { return db > loud; });
        const auto from = std::clamp (static_cast<int> (first - leadFeatures.levelDb.begin()) - framesPerSecond / 2, 0, leadFeatures.size() - enough);
        const auto part = [from] (const Features& f)
        {
            Features p;
            const auto a = std::min (from, f.size()), b = std::min (from + enough, f.size());
            p.shape.assign (f.shape.begin() + a, f.shape.begin() + b);
            p.levelDb.assign (f.levelDb.begin() + a, f.levelDb.begin() + b);
            p.onset.assign (f.onset.begin() + a, f.onset.begin() + b);
            return p;
        };
        std::vector<Features> parts;
        for (const auto& f : perVoice)
            parts.push_back (part (f));
        voice = closestVoice (part (leadFeatures), parts, options);
    }
    return matchPoints (leadFeatures, perVoice[voice], options);
}

std::vector<Point> matchPoints (const Features& lead, const Features& dbl, const MatchOptions& options)
{
    std::vector<Point> points;
    const auto path = matchFrames (lead, dbl, options);
    if (path.empty() || dbl.size() == 0)
        return points;

    const auto range = static_cast<int> (std::lround (options.range * framesPerSecond));
    const auto leadPeak = peakOf (lead), dblPeak = peakOf (dbl);
    const auto leadLevel = [&] (int k) { return k >= 0 && k < lead.size() ? std::max (-floorBelowPeakDb, lead.levelDb[static_cast<std::size_t> (k)] - leadPeak) : -floorBelowPeakDb; };
    const auto dblLevel = [&] (int k) { return k >= 0 && k < dbl.size() ? std::max (-floorBelowPeakDb, dbl.levelDb[static_cast<std::size_t> (k)] - dblPeak) : -floorBelowPeakDb; };
    const auto leadOnset = [&] (int k) { return k >= 0 && k < lead.size() ? static_cast<double> (lead.onset[static_cast<std::size_t> (k)]) : 0.0; };
    const auto dblOnset = [&] (int k) { return k >= 0 && k < dbl.size() ? static_cast<double> (dbl.onset[static_cast<std::size_t> (k)]) : 0.0; };

    // How well the two takes' starts line up with the double `shift` frames later, 60 ms around lead frame i.
    const auto agreement = [&] (int i, int shift)
    {
        double xy = 0.0, xx = 1.0e-3, yy = 1.0e-3;
        for (int k = -6; k <= 6; ++k)
        {
            const auto x = leadOnset (i + k), y = dblOnset (i + k + shift);
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        return xy / std::sqrt (xx * yy);
    };

    // The path moves in whole frames: 35 ms of it averaged.
    std::vector<double> smooth (path.size());
    for (int i = 0; i < lead.size(); ++i)
    {
        double sum = 0.0;
        int count = 0;
        for (int k = std::max (0, i - 3); k <= std::min (lead.size() - 1, i + 3); ++k, ++count)
            sum += path[static_cast<std::size_t> (k)];
        smooth[static_cast<std::size_t> (i)] = sum / count;
    }

    std::vector<std::pair<int, double>> knots;      // lead frame, shift in frames
    const auto add = [&] (int leadFrame, double shift)
    {
        if (knots.empty() || (leadFrame > knots.back().first + 6 && leadFrame + shift > knots.back().first + knots.back().second + 6))
            knots.push_back ({ leadFrame, shift });
    };

    const auto& t = options.tuning;
    const auto snap = static_cast<int> (t.snapFrames);
    for (int i = 1; i + 1 < lead.size(); ++i)
    {
        const auto shift = smooth[static_cast<std::size_t> (i)];
        const auto nearest = static_cast<int> (std::lround (shift));
        const auto here = leadOnset (i);

        // A syllable starts in the lead: its partner is where the path says, settled on the two starts.
        auto isPeak = here > t.onsetThreshold;
        for (int k = 1; k <= 8 && isPeak; ++k)
            isPeak = here >= leadOnset (i - k) && here > leadOnset (i + k);
        if (isPeak && dblLevel (i + nearest + 4) > -floorBelowPeakDb + 8.0)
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
            continue;
        }

        // A phrase ends: the lead falls below −30 dB and stays there for 60 ms.
        auto ends = leadLevel (i - 1) > -30.0 && leadLevel (i) <= -30.0;
        for (int k = 1; k <= 12 && ends; ++k)
            ends = leadLevel (i + k) <= -30.0;
        if (ends)
            add (i, shift);
    }

    // Where the path bends between two points while the lead sounds, a point of its own.
    const auto bend = t.bend * framesPerSecond;
    for (std::size_t n = 1; n < knots.size();)
    {
        const auto [from, fromShift] = knots[n - 1];
        const auto [to, toShift] = knots[n];
        int worst = -1;
        auto worstBy = bend;
        for (int i = from + 7; i < to - 6; ++i)
        {
            const auto line = fromShift + (toShift - fromShift) * (i - from) / (to - from);
            if (const auto by = std::abs (smooth[static_cast<std::size_t> (i)] - line); by > worstBy && leadLevel (i) > -30.0)
            {
                worstBy = by;
                worst = i;
            }
        }
        const auto shift = worst >= 0 ? smooth[static_cast<std::size_t> (worst)] : 0.0;
        if (worst >= 0 && worst + shift > from + fromShift + 2 && worst + shift < to + toShift - 2)
            knots.insert (knots.begin() + static_cast<std::ptrdiff_t> (n), { worst, shift });
        else
            ++n;
    }

    for (const auto& [frame, shift] : knots)
        points.push_back ({ static_cast<double> (frame) / framesPerSecond, (frame + shift) / framesPerSecond });
    return points;
}

} // namespace spinel::match
