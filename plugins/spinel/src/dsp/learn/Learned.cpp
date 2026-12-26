#include "dsp/learn/Learned.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace spinel::learn
{

using analysis::framesPerSecond;

namespace
{
    constexpr double replacesWithin = 0.080;        // seconds of the double an edited point stands for
    constexpr double leastApart = 0.030;
    constexpr std::uint32_t formatVersion = 1;
    constexpr double mostSeconds = 3600.0;

    /** The frames from `from` up to `to` of a region, as a region. */
    Region cut (const Region& r, int from, int to)
    {
        Region out;
        out.sampleRate = r.sampleRate;
        out.start = r.start + analysis::frameCentre (from, r.sampleRate);
        out.frames.assign (r.frames.begin() + from, r.frames.begin() + to);
        out.leadLevels.assign (r.leadLevels.begin() + std::min<std::ptrdiff_t> (from, std::ssize (r.leadLevels)),
                               r.leadLevels.begin() + std::min<std::ptrdiff_t> (to, std::ssize (r.leadLevels)));
        const auto shift = static_cast<double> (from) / framesPerSecond;
        for (const auto& p : r.points)
            if (p.lead > shift && p.dbl > shift && std::max (p.lead, p.dbl) < static_cast<double> (to) / framesPerSecond)
                out.points.push_back ({ p.lead - shift, p.dbl - shift });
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
        if (! clashes)
            points.push_back (p);
    }
    std::sort (points.begin(), points.end(), [] (const match::Point& a, const match::Point& b) { return a.lead < b.lead; });

    std::vector<match::Point> ordered;
    for (const auto& p : points)
        if (ordered.empty() || (p.lead >= ordered.back().lead + leastApart && p.dbl >= ordered.back().dbl + leastApart * 0.5))
            ordered.push_back (p);
    return ordered;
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
        f.shortLag = static_cast<std::uint16_t> (std::lround (f.shortLag * ratio));
        f.longLag = static_cast<std::uint16_t> (std::lround (f.longLag * ratio));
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
    }
    const auto column = [&] (auto get) { for (const auto& f : region.frames) w.bytes.push_back (static_cast<std::uint8_t> (get (f))); };
    column ([] (const auto& f) { return f.shortLag & 0xff; });
    column ([] (const auto& f) { return f.shortLag >> 8; });
    column ([] (const auto& f) { return f.longLag & 0xff; });
    column ([] (const auto& f) { return f.longLag >> 8; });
    column ([] (const auto& f) { return f.shortMatch; });
    column ([] (const auto& f) { return f.longMatch; });
    column ([] (const auto& f) { return f.level; });
    column ([] (const auto& f) { return f.change; });
    column ([] (const auto& f) { return f.noise; });
    for (std::size_t i = 0; i < region.frames.size(); ++i)
        w.bytes.push_back (i < region.leadLevels.size() ? region.leadLevels[i] : std::uint8_t { 0 });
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
        || static_cast<double> (frames) > mostSeconds * framesPerSecond || points > frames || r.left != points * 16 + frames * 10)
        return {};

    const auto length = static_cast<double> (frames) / framesPerSecond;
    for (std::size_t i = 0; i < points; ++i)
    {
        const auto lead = r.f64();
        const auto dbl = r.f64();
        if (! (lead >= 0.0 && lead <= length + 1.0 && dbl >= 0.0 && dbl <= length + 1.0)
            || (! region.points.empty() && lead <= region.points.back().lead))
            return {};
        region.points.push_back ({ lead, dbl });
    }
    region.frames.resize (frames);
    const auto column = [&] (auto set) { for (auto& f : region.frames) set (f, r.u8()); };
    column ([] (auto& f, int v) { f.shortLag = static_cast<std::uint16_t> (v); });
    column ([] (auto& f, int v) { f.shortLag = static_cast<std::uint16_t> (f.shortLag | (v << 8)); });
    column ([] (auto& f, int v) { f.longLag = static_cast<std::uint16_t> (v); });
    column ([] (auto& f, int v) { f.longLag = static_cast<std::uint16_t> (f.longLag | (v << 8)); });
    column ([] (auto& f, std::uint8_t v) { f.shortMatch = v; });
    column ([] (auto& f, std::uint8_t v) { f.longMatch = v; });
    column ([] (auto& f, std::uint8_t v) { f.level = v; });
    column ([] (auto& f, std::uint8_t v) { f.change = v; });
    column ([] (auto& f, std::uint8_t v) { f.noise = v; });
    region.leadLevels.resize (frames);
    for (auto& v : region.leadLevels)
        v = r.u8();
    return r.ok ? std::optional (std::move (region)) : std::nullopt;
}

} // namespace spinel::learn
