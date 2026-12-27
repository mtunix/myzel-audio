#include "dsp/learn/Learned.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace spinel::learn
{

using analysis::framesPerSecond;

namespace
{
    constexpr double leastApart = 0.030;
    constexpr double sameWithin = 0.010;        // both sides: nearer than two matches ever are
    constexpr std::uint32_t formatVersion = 3;
    constexpr double mostSeconds = 3600.0;
    constexpr double doubtSteps = 16.0;
    constexpr std::size_t bytesPerFrame = 3 * analysis::numLags + 6;     // lags and matches, level, change, noise, lead level, room

    /** The frames from `from` up to `to` of a region, as a region. */
    Region cut (const Region& r, int from, int to)
    {
        Region out;
        out.sampleRate = r.sampleRate;
        out.start = r.start + analysis::frameCentre (from, r.sampleRate);
        out.frames.assign (r.frames.begin() + from, r.frames.begin() + to);
        out.leadLevels.assign (r.leadLevels.begin() + std::min<std::ptrdiff_t> (from, std::ssize (r.leadLevels)),
                               r.leadLevels.begin() + std::min<std::ptrdiff_t> (to, std::ssize (r.leadLevels)));
        out.room.assign (r.room.begin() + std::min<std::ptrdiff_t> (from, std::ssize (r.room)), r.room.begin() + std::min<std::ptrdiff_t> (to, std::ssize (r.room)));
        const auto shift = static_cast<double> (from) / framesPerSecond;
        for (const auto& p : r.points)
            if (p.lead > shift && p.dbl > shift && std::max (p.lead, p.dbl) < static_cast<double> (to) / framesPerSecond)
                out.points.push_back ({ p.lead - shift, p.dbl - shift, p.doubt });
        return out;
    }

    struct Writer
    {
        std::vector<std::uint8_t> bytes;
        void u32 (std::uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back (static_cast<std::uint8_t> (v >> (8 * i))); }
        void u64 (std::uint64_t v) { u32 (static_cast<std::uint32_t> (v)); u32 (static_cast<std::uint32_t> (v >> 32)); }
        void f64 (double v) { u64 (std::bit_cast<std::uint64_t> (v)); }
    };

    struct Reader
    {
        const std::uint8_t* data;
        std::size_t left;
        bool ok = true;

        std::uint8_t u8()
        {
            if (left == 0)
            {
                ok = false;
                return 0;
            }
            --left;
            return *data++;
        }
        std::uint32_t u32()
        {
            std::uint32_t v = 0;
            for (int i = 0; i < 4; ++i)
                v |= static_cast<std::uint32_t> (u8()) << (8 * i);
            return v;
        }
        std::uint64_t u64()
        {
            const std::uint64_t low = u32();
            return low | (static_cast<std::uint64_t> (u32()) << 32);
        }
        double f64() { return std::bit_cast<double> (u64()); }
    };
}

void insertRegion (std::vector<Region>& regions, Region region)
{
    std::vector<Region> kept;
    const auto from = region.startSeconds(), to = region.endSeconds();
    for (const auto& r : regions)
    {
        const auto count = static_cast<int> (r.frames.size());
        const auto before = std::clamp (static_cast<int> (std::floor ((from - r.startSeconds()) * framesPerSecond)), 0, count);
        const auto after = std::clamp (static_cast<int> (std::ceil ((to - r.startSeconds()) * framesPerSecond)), 0, count);
        if (before == count || after == 0)
        {
            kept.push_back (r);
            continue;
        }
        // Less than half a second left over is not worth keeping.
        if (before >= framesPerSecond / 2)
            kept.push_back (cut (r, 0, before));
        if (count - after >= framesPerSecond / 2)
            kept.push_back (cut (r, after, count));
    }
    kept.push_back (std::move (region));
    std::sort (kept.begin(), kept.end(), [] (const Region& a, const Region& b) { return a.startSeconds() < b.startSeconds(); });
    regions = std::move (kept);
}

std::vector<match::Point> pointsWithEdits (const Region& region, const Edits& edits)
{
    const auto start = region.startSeconds();
    std::vector<match::Point> mine;
    for (const auto& p : edits.points)
        if (p.lead > start && p.dbl > start && std::max (p.lead, p.dbl) < region.endSeconds())
            mine.push_back ({ p.lead - start, p.dbl - start });
    std::sort (mine.begin(), mine.end(), [] (const match::Point& a, const match::Point& b) { return a.lead < b.lead; });

    auto points = mine;
    for (const auto& p : region.points)
    {
        // A learned point gives way beside a moved one, and wherever keeping it would cross their order.
        const auto clashes = std::any_of (mine.begin(), mine.end(), [&p] (const match::Point& m)
        {
            return std::abs (p.dbl - m.dbl) < replacesWithin || std::abs (p.lead - m.lead) < replacesWithin || (p.lead < m.lead) != (p.dbl < m.dbl);
        });
        if (! clashes && ! Edits::holds (edits.removed, { p.lead + start, p.dbl + start }))
            points.push_back (p);
    }
    std::sort (points.begin(), points.end(), [] (const match::Point& a, const match::Point& b) { return a.lead < b.lead; });

    // A point put exactly leastApart from its neighbour stays, whatever the region's start does to the last digit.
    constexpr auto rounding = 1.0e-6;
    std::vector<match::Point> ordered;
    for (const auto& p : points)
        if (ordered.empty() || (p.lead >= ordered.back().lead + leastApart - rounding && p.dbl >= ordered.back().dbl + leastApart * 0.5 - rounding))
            ordered.push_back (p);
    return ordered;
}

bool Edits::holds (const std::vector<match::Point>& points, const match::Point& at) noexcept
{
    return std::any_of (points.begin(), points.end(), [&at] (const auto& p) { return std::abs (p.dbl - at.dbl) < sameWithin && std::abs (p.lead - at.lead) < sameWithin; });
}

bool sameEdits (const Edits& a, const Edits& b) noexcept
{
    const auto close = [] (double x, double y) { return std::abs (x - y) < 1.0e-9; };
    const auto same = [&] (const std::vector<match::Point>& x, const std::vector<match::Point>& y)
    {
        return std::equal (x.begin(), x.end(), y.begin(), y.end(), [&] (const auto& p, const auto& q) { return close (p.lead, q.lead) && close (p.dbl, q.dbl); });
    };
    return same (a.points, b.points) && same (a.kept, b.kept) && same (a.removed, b.removed)
        && std::equal (a.leftAlone.begin(), a.leftAlone.end(), b.leftAlone.begin(), b.leftAlone.end(), [&] (const auto& p, const auto& q) { return close (p.from, q.from) && close (p.to, q.to); });
}

bool Edits::leavesAlone (double dbl) const noexcept
{
    return std::any_of (leftAlone.begin(), leftAlone.end(), [dbl] (const edit::Protected& s) { return dbl >= s.from && dbl <= s.to; });
}

int numToCheck (const Learned& known)
{
    std::ptrdiff_t count = 0;
    for (const auto& r : known.regions)
    {
        const auto points = pointsWithEdits (r, known.edits);
        const auto start = r.startSeconds();
        count += std::count_if (points.begin(), points.end(), [&] (const match::Point& p)
        {
            return p.unsure() && ! known.edits.leavesAlone (p.dbl + start) && ! Edits::holds (known.edits.kept, { p.lead + start, p.dbl + start });
        });
    }
    return static_cast<int> (count);
}

std::vector<match::Room> roomWithEdits (const Region& region, const Edits& edits)
{
    auto room = region.room;
    const auto points = pointsWithEdits (region, edits);
    const auto isLearned = [&region] (const match::Point& p)
    {
        return std::any_of (region.points.begin(), region.points.end(), [&p] (const match::Point& q) { return ! (p.lead < q.lead) && ! (q.lead < p.lead) && ! (p.dbl < q.dbl) && ! (q.dbl < p.dbl); });
    };
    const auto clear = [&room] (double from, double to)
    {
        const auto last = std::min (room.size(), static_cast<std::size_t> (std::max (0.0, to) * framesPerSecond) + 1);
        for (auto k = static_cast<std::size_t> (std::max (0.0, from) * framesPerSecond); k < last; ++k)
            room[k] = {};
    };
    for (std::size_t n = 0; n < points.size(); ++n)
        if (! isLearned (points[n]))
            clear (n > 0 ? points[n - 1].lead : 0.0, n + 1 < points.size() ? points[n + 1].lead : region.seconds());
    // Room was measured about the way through the match that is gone.
    for (const auto& p : region.points)
        if (Edits::holds (edits.removed, { p.lead + region.startSeconds(), p.dbl + region.startSeconds() }))
        {
            const auto next = std::find_if (points.begin(), points.end(), [&p] (const match::Point& q) { return q.lead > p.lead; });
            clear (next == points.begin() ? 0.0 : std::prev (next)->lead, next == points.end() ? region.seconds() : next->lead);
        }
    return room;
}

Region atSampleRate (const Region& region, double sampleRate)
{
    auto r = region;
    const auto ratio = sampleRate / region.sampleRate;
    if (std::abs (ratio - 1.0) < 1.0e-9)
        return r;
    r.sampleRate = sampleRate;
    r.start = std::llround (static_cast<double> (region.start) * ratio);
    for (auto& f : r.frames)
    {
        for (auto& lag : f.lag)
            lag = static_cast<std::uint16_t> (std::lround (lag * ratio));
    }
    return r;
}

std::vector<std::uint8_t> toBytes (const Region& region)
{
    Writer w;
    w.u32 (formatVersion);
    w.f64 (region.sampleRate);
    w.u64 (static_cast<std::uint64_t> (region.start));
    w.u32 (static_cast<std::uint32_t> (region.frames.size()));
    w.u32 (static_cast<std::uint32_t> (region.points.size()));
    for (const auto& p : region.points)
    {
        w.f64 (p.lead);
        w.f64 (p.dbl);
        w.bytes.push_back (static_cast<std::uint8_t> (std::clamp (p.doubt * doubtSteps, 0.0, 255.0) + 0.5));
    }
    const auto column = [&] (auto get) { for (const auto& f : region.frames) w.bytes.push_back (static_cast<std::uint8_t> (get (f))); };
    for (std::size_t i = 0; i < analysis::numLags; ++i)
    {
        column ([i] (const auto& f) { return f.lag[i] & 0xff; });
        column ([i] (const auto& f) { return f.lag[i] >> 8; });
        column ([i] (const auto& f) { return f.match[i]; });
    }
    column ([] (const auto& f) { return f.level; });
    column ([] (const auto& f) { return f.change; });
    column ([] (const auto& f) { return f.noise; });
    for (std::size_t i = 0; i < region.frames.size(); ++i)
        w.bytes.push_back (i < region.leadLevels.size() ? region.leadLevels[i] : std::uint8_t { 0 });
    for (std::size_t i = 0; i < region.frames.size(); ++i)
        w.bytes.push_back (i < region.room.size() ? region.room[i].earlier : std::uint8_t { 0 });
    for (std::size_t i = 0; i < region.frames.size(); ++i)
        w.bytes.push_back (i < region.room.size() ? region.room[i].later : std::uint8_t { 0 });
    return w.bytes;
}

std::optional<Region> fromBytes (const std::uint8_t* data, std::size_t size)
{
    Reader r { data, size };
    if (r.u32() != formatVersion)
        return {};
    Region region;
    region.sampleRate = r.f64();
    region.start = static_cast<std::int64_t> (r.u64());
    const std::size_t frames = r.u32(), points = r.u32();
    if (! r.ok || ! (region.sampleRate >= 8000.0 && region.sampleRate <= 1.0e6) || std::abs (static_cast<double> (region.start)) > 1.0e14
        || static_cast<double> (frames) > mostSeconds * framesPerSecond || points > frames || r.left != points * 17 + frames * bytesPerFrame)
        return {};

    const auto length = static_cast<double> (frames) / framesPerSecond;
    for (std::size_t i = 0; i < points; ++i)
    {
        const auto lead = r.f64();
        const auto dbl = r.f64();
        const auto doubt = r.u8() / doubtSteps;
        if (! (lead >= 0.0 && lead <= length + 1.0 && dbl >= 0.0 && dbl <= length + 1.0)
            || (! region.points.empty() && lead <= region.points.back().lead))
            return {};
        region.points.push_back ({ lead, dbl, doubt });
    }
    region.frames.resize (frames);
    const auto column = [&] (auto set) { for (auto& f : region.frames) set (f, r.u8()); };
    for (std::size_t i = 0; i < analysis::numLags; ++i)
    {
        column ([i] (auto& f, int v) { f.lag[i] = static_cast<std::uint16_t> (v); });
        column ([i] (auto& f, int v) { f.lag[i] = static_cast<std::uint16_t> (f.lag[i] | (v << 8)); });
        column ([i] (auto& f, std::uint8_t v) { f.match[i] = v; });
    }
    column ([] (auto& f, std::uint8_t v) { f.level = v; });
    column ([] (auto& f, std::uint8_t v) { f.change = v; });
    column ([] (auto& f, std::uint8_t v) { f.noise = v; });
    region.leadLevels.resize (frames);
    for (auto& v : region.leadLevels)
        v = r.u8();
    region.room.resize (frames);
    for (auto& v : region.room)
        v.earlier = r.u8();
    for (auto& v : region.room)
        v.later = r.u8();
    return r.ok ? std::optional (std::move (region)) : std::nullopt;
}

} // namespace spinel::learn
