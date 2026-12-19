#include "dsp/flex/Timeline.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace agate::flex
{

namespace
{
    using player::LoopCrossfadeShape;
    using player::LoopMode;

    constexpr std::int64_t forever = std::int64_t (1) << 62;

    double raisedCosine (double t) noexcept { return 0.5 - 0.5 * std::cos (std::numbers::pi * t); }

    /** The player's crossfade laws (../player/NOTES.md, Loops), computed exactly rather than from its tables. */
    void crossfadeGains (LoopCrossfadeShape shape, float correlation, double t, double& gOut, double& gIn) noexcept
    {
        switch (shape)
        {
            case LoopCrossfadeShape::equalGain:
                gIn = t;
                gOut = 1.0 - t;
                break;
            case LoopCrossfadeShape::equalPower:
                gIn = std::sin (0.5 * std::numbers::pi * t);
                gOut = std::sin (0.5 * std::numbers::pi * (1.0 - t));
                break;
            case LoopCrossfadeShape::correlated:
            {
                const auto r = (double) correlation;
                auto g = [r] (double x) { return x / std::sqrt (1.0 - 2.0 * (1.0 - r) * x * (1.0 - x)); };
                gIn = g (t);
                gOut = g (1.0 - t);
                break;
            }
        }
    }

    /** The first frame of a backward pass after the turn at le − 1 (the turning frame plays once). */
    std::int64_t turnOf (std::int64_t ls, std::int64_t le) noexcept { return le - ls >= 2 ? le - 2 : le - 1; }

    /** Reads plane E of one file frame through a cached run. */
    struct Frames
    {
        const stream::SampleView& view;
        stream::FrameRun run {};
        bool valid = false;

        /** Makes `run` hold f; false when f is not readable now. */
        bool locate (std::int64_t f) noexcept
        {
            if (! valid || ! run.contains (f))
                valid = view.find (f, run);
            return valid;
        }

        bool get (std::int64_t f, int channels, float* out) noexcept
        {
            if (! locate (f))
                return false;

            for (int c = 0; c < channels; ++c)
                out[c] = *run.evenAt (c, f);
            return true;
        }
    };
} // namespace

//==============================================================================
Timeline::Loop Timeline::toQ (const player::LoopSpec& spec) const noexcept
{
    Loop l;
    if (spec.mode == LoopMode::off || qEnd - qStart < 1)
        return l;

    l.mode = spec.mode;
    l.ls = reversed ? region.start + region.end - spec.end : spec.start;
    l.le = reversed ? region.start + region.end - spec.start : spec.end;
    l.ls = std::clamp (l.ls, qStart, qEnd - 1);
    l.le = std::clamp (l.le, l.ls + 1, qEnd);

    // In q, as the player clamps it: no crossfade reads before the zone, nor (reverse) after it.
    auto x = std::clamp<std::int64_t> (spec.crossfade, 0, std::min (l.le - l.ls, l.ls - qStart));
    if (l.mode == LoopMode::reverse)
        x = std::min (x, qEnd - l.le);
    l.x = l.mode == LoopMode::alternate ? 0 : x;
    l.shape = spec.shape;
    l.correlation = std::clamp (spec.correlation, -0.5f, 1.0f);
    return l;
}

void Timeline::start (const player::PlayRegion& r, std::int64_t offset) noexcept
{
    region = r;
    reversed = r.reverse;
    qStart = r.start;
    qEnd = std::max (r.start, r.end);

    const auto length = qEnd - qStart;
    const auto fadeIn = std::clamp<std::int64_t> (r.fadeIn, 0, length);
    const auto fadeOut = std::clamp<std::int64_t> (r.fadeOut, 0, length);
    fadeInEnd = qStart + fadeIn;
    fadeOutStart = qEnd - fadeOut;
    invFadeIn = fadeIn > 0 ? 1.0 / (double) fadeIn : 0.0;
    invFadeOut = fadeOut > 0 ? 1.0 / (double) fadeOut : 0.0;

    first = count = 0;
    readStart = readEnd = 0;
    endU = unknown;

    Generator g;
    g.loop = toQ (r.loop);
    g.next = Next::runUp;
    g.nextQ = qStart + std::clamp<std::int64_t> (offset, 0, std::max<std::int64_t> (0, length - 1));
    const auto p = make (0, g);
    after = g;
    keep (p);
}

//==============================================================================
Timeline::Piece Timeline::runToEnd (std::int64_t u0, std::int64_t q0, int dir, Generator& g) const noexcept
{
    Piece p;
    p.u0 = u0;
    p.q0 = q0;
    p.dir = dir;
    p.n = dir > 0 ? qEnd - q0 : q0 - qStart + 1;
    g.next = Next::end;

    if (p.n <= 0)
    {
        p.n = forever;
        p.silent = true;
    }
    return p;
}

Timeline::Piece Timeline::forwardRun (std::int64_t u0, std::int64_t q0, Generator& g, bool canLeave) const noexcept
{
    if (canLeave && g.leave)
        return runToEnd (u0, q0, 1, g);

    if (q0 >= g.loop.le)
        return runToEnd (u0, q0, 1, g);

    Piece p;
    p.u0 = u0;
    p.q0 = q0;
    p.dir = 1;
    p.n = g.loop.le - q0;

    if (g.moving && g.moved.mode != LoopMode::forward)
    {
        // A mode change: this pass ends where it would have, unblended, and the new loop starts there.
        g.loop = g.moved;
        g.moving = false;
        g.next = Next::runUp;
        g.nextQ = q0 + p.n;
        return p;
    }

    if (g.moving)
    {
        const auto& m = g.moved;

        // The new seam still ahead and unread: take it at once (../player/NOTES.md, Loops, The pass).
        if (q0 < m.le - m.x && u0 + (m.le - m.x - q0) >= readEnd)
        {
            g.loop = m;
            g.moving = false;
            p.n = m.le - q0;
            p.x = m.x;
            p.partner = m.ls - m.le;
            p.shape = m.shape;
            p.correlation = m.correlation;
            g.next = Next::forwardPass;
            return p;
        }

        // This seam lands on the new loop, crossfaded over what both allow.
        p.x = std::min ({ g.loop.x, m.x, m.ls - qStart });
        p.partner = m.ls - g.loop.le;
        p.shape = m.shape;
        p.correlation = m.correlation;
        g.loop = m;
        g.moving = false;
        g.next = Next::forwardPass;
        return p;
    }

    p.x = g.loop.x;
    p.partner = g.loop.ls - g.loop.le;
    p.shape = g.loop.shape;
    p.correlation = g.loop.correlation;
    g.next = Next::forwardPass;
    return p;
}

Timeline::Piece Timeline::make (std::int64_t u0, Generator& g) const noexcept
{
    const auto entry = g;
    Piece p;

    switch (g.next)
    {
        case Next::end:
            p.u0 = u0;
            p.n = forever;
            p.silent = true;
            break;

        case Next::runUp:
        {
            const auto q0 = g.nextQ;
            if (g.moving)
            {
                // Nothing of the old loop has been reached: the new one stands from here.
                g.loop = g.moved;
                g.moving = false;
            }

            const auto& l = g.loop;
            if (l.mode == LoopMode::off || q0 >= l.le)
                p = runToEnd (u0, q0, 1, g);
            else if (l.mode == LoopMode::forward)
                p = forwardRun (u0, q0, g, true);
            else if (l.mode == LoopMode::alternate && g.leave)
                p = runToEnd (u0, q0, 1, g);        // alternate leaves on its way up to le − 1
            else
            {
                p.u0 = u0;
                p.q0 = q0;
                p.n = l.le - q0;
                g.next = Next::backwardPass;
                g.nextQ = turnOf (l.ls, l.le);
            }
            break;
        }

        case Next::forwardPass:
            p = forwardRun (u0, g.loop.ls, g, true);
            break;

        case Next::backwardPass:
        {
            const auto q0 = g.nextQ;
            const auto l = g.loop;
            p.u0 = u0;
            p.q0 = q0;
            p.dir = -1;
            p.n = q0 - l.ls + 1;

            if (l.mode == LoopMode::reverse && g.leave)
            {
                p = runToEnd (u0, q0, -1, g);       // reverse leaves at ls and plays on down to the start
                break;
            }

            if (g.moving && g.moved.mode != l.mode)
            {
                g.loop = g.moved;
                g.moving = false;
                g.next = Next::runUp;
                g.nextQ = l.ls < g.loop.le ? l.ls : g.loop.ls;
                break;
            }

            if (l.mode == LoopMode::reverse)
            {
                const auto& target = g.moving ? g.moved : l;
                p.x = g.moving ? std::min ({ l.x, target.x, qEnd - target.le }) : l.x;
                p.partner = target.le - l.ls;
                p.shape = target.shape;
                p.correlation = target.correlation;
                g.loop = target;
                g.moving = false;
                g.next = Next::backwardPass;
                g.nextQ = target.le - 1;
                break;
            }

            // Alternate on its way down: a changed loop is taken at the turn.
            g.next = Next::upPass;
            if (g.moving)
            {
                g.loop = g.moved;
                g.moving = false;
            }
            const auto up = l.le - l.ls >= 2 ? l.ls + 1 : l.ls;
            g.nextQ = up < g.loop.le && up >= g.loop.ls ? up : (g.loop.le - g.loop.ls >= 2 ? g.loop.ls + 1 : g.loop.ls);
            break;
        }

        case Next::upPass:
        {
            const auto q0 = g.nextQ;
            if (g.leave)
            {
                p = runToEnd (u0, q0, 1, g);
                break;
            }

            if (g.moving && g.moved.mode != g.loop.mode)
            {
                p.u0 = u0;
                p.q0 = q0;
                p.n = std::max<std::int64_t> (1, g.loop.le - q0);
                g.loop = g.moved;
                g.moving = false;
                g.next = Next::runUp;
                g.nextQ = q0 + p.n;
                break;
            }

            if (g.moving)
            {
                g.loop = g.moved;
                g.moving = false;
            }

            const auto& l = g.loop;
            p.u0 = u0;
            p.q0 = q0;
            p.n = std::max<std::int64_t> (1, l.le - q0);
            g.next = Next::backwardPass;
            g.nextQ = turnOf (l.ls, l.le);
            break;
        }
    }

    p.before = entry;
    return p;
}

//==============================================================================
void Timeline::keep (const Piece& p) noexcept
{
    if (p.silent)
        endU = std::min (endU, p.u0);

    if (count < maxPieces)
    {
        pieces[(size_t) ((first + count) % maxPieces)] = p;
        ++count;
    }
}

template <typename Change>
void Timeline::change (Change&& apply) noexcept
{
    for (int i = 0; i < count; ++i)
    {
        auto& p = at (i);
        if (p.silent)
            return;

        if (landing (p) < readEnd)
            continue;

        // Its frames before the landing are made the same way again; from the landing on, the change.
        auto g = p.before;
        apply (g);
        p = make (p.u0, g);
        count = i + 1;
        after = g;
        endU = p.silent ? p.u0 : unknown;
        return;
    }

    // Every kept landing has been read: the change applies to the pieces still to be made.
    apply (after);
}

void Timeline::release() noexcept
{
    if (! region.playToEnd || region.loop.mode == LoopMode::off)
        return;

    change ([] (Generator& g) { g.leave = true; });
}

void Timeline::setLoop (const player::LoopSpec& spec) noexcept
{
    const auto l = toQ (spec);
    change ([&l] (Generator& g)
    {
        if (g.loop == l)
        {
            g.moving = false;
            return;
        }
        g.moving = true;
        g.moved = l;
    });
}

//==============================================================================
float Timeline::gainAt (std::int64_t q) const noexcept
{
    auto g = 1.0;
    if (invFadeIn > 0.0 && q < fadeInEnd)
        g *= raisedCosine ((double) (q - qStart) * invFadeIn);
    if (invFadeOut > 0.0 && q >= fadeOutStart)
        g *= raisedCosine ((double) (qEnd - q) * invFadeOut);
    return (float) g;
}

bool Timeline::read (const stream::SampleView& source, std::int64_t u, int n, const std::array<float*, 2>& dst, int channels,
                     ReadResult& result) noexcept
{
    result = {};
    channels = std::clamp (channels, 1, 2);

    while (count > 1 && at (0).u0 + at (0).n <= u)
    {
        first = (first + 1) % maxPieces;
        --count;
    }

    const auto head = (int) std::clamp<std::int64_t> (-u, 0, n);
    for (int c = 0; c < channels; ++c)
        std::fill (dst[(size_t) c], dst[(size_t) c] + head, 0.0f);
    result.muteHead = head;

    Frames main { source }, partner { source };
    int index = 0;
    auto p = at (0);
    bool kept = true;
    Generator transient;
    result.lowest = std::numeric_limits<std::int64_t>::max();
    result.highest = std::numeric_limits<std::int64_t>::min();

    for (int k = head; k < n;)
    {
        const auto uk = u + k;
        while (p.u0 + p.n <= uk)
        {
            if (kept && index + 1 < count)
            {
                p = at (++index);
            }
            else if (kept && count < maxPieces)
            {
                p = make (p.u0 + p.n, after);
                keep (p);
                ++index;
            }
            else
            {
                // A loop shorter than a read's width over maxPieces passes: made again, not kept (NOTES.md).
                if (kept)
                    transient = after;
                kept = false;
                p = make (p.u0 + p.n, transient);
                if (p.silent)
                    endU = std::min (endU, p.u0);
            }
        }

        if (p.silent)
        {
            for (int c = 0; c < channels; ++c)
                std::fill (dst[(size_t) c] + k, dst[(size_t) c] + n, 0.0f);
            result.muteTail = n - k;
            break;
        }

        const auto j0 = uk - p.u0;
        const auto m = (int) std::min<std::int64_t> (p.n - j0, n - k);
        const auto blendFrom = p.n - std::min (p.x, p.n);
        const auto fileDir = reversed ? -p.dir : p.dir;

        for (int i = 0; i < m; ++i)
        {
            const auto j = j0 + i;
            const auto q = p.q0 + p.dir * j;
            const auto f = fileOf (q);

            // Outside the blend and the fades a frame is the file's own: the run it lies in, copied at once.
            if (j < blendFrom && ! (invFadeIn > 0.0 && q < fadeInEnd) && ! (invFadeOut > 0.0 && q >= fadeOutStart) && main.locate (f))
            {
                auto plain = std::min<std::int64_t> (m - i, blendFrom - j);
                if (p.dir > 0 && invFadeOut > 0.0)
                    plain = std::min (plain, fadeOutStart - q);
                if (p.dir < 0 && invFadeIn > 0.0)
                    plain = std::min (plain, q - fadeInEnd + 1);
                plain = std::min (plain, fileDir > 0 ? main.run.end - f : f - main.run.first + 1);

                const auto last = f + fileDir * (plain - 1);
                result.lowest = std::min ({ result.lowest, f, last });
                result.highest = std::max ({ result.highest, f, last });
                for (int c = 0; c < channels; ++c)
                {
                    const auto* from = main.run.evenAt (c, f);
                    auto* to = dst[(size_t) c] + k + i;
                    if (fileDir > 0)
                        std::copy (from, from + plain, to);
                    else
                        for (std::int64_t t = 0; t < plain; ++t)
                            to[t] = from[-t];
                }
                i += (int) plain - 1;
                continue;
            }

            std::array<float, 2> v {};
            if (! main.get (f, channels, v.data()))
            {
                result.want = { f, fileDir, (std::int64_t) (n - k - i) };
                return false;
            }
            result.lowest = std::min (result.lowest, f);
            result.highest = std::max (result.highest, f);

            if (j >= blendFrom)
            {
                const auto fp = fileOf (q + p.partner);
                std::array<float, 2> w {};
                if (! partner.get (fp, channels, w.data()))
                {
                    result.want = { fp, fileDir, (std::int64_t) (n - k - i) };
                    return false;
                }
                result.lowest = std::min (result.lowest, fp);
                result.highest = std::max (result.highest, fp);

                double gOut = 1.0, gIn = 0.0;
                crossfadeGains (p.shape, p.correlation, (double) (j - (p.n - p.x)) / (double) p.x, gOut, gIn);
                for (int c = 0; c < channels; ++c)
                    v[(size_t) c] = (float) (gOut * (double) v[(size_t) c] + gIn * (double) w[(size_t) c]);
            }

            if ((invFadeIn > 0.0 && q < fadeInEnd) || (invFadeOut > 0.0 && q >= fadeOutStart))
            {
                const auto g = gainAt (q);
                for (int c = 0; c < channels; ++c)
                    v[(size_t) c] *= g;
            }

            for (int c = 0; c < channels; ++c)
                dst[(size_t) c][k + i] = v[(size_t) c];
        }

        k += m;
    }

    readStart = std::max<std::int64_t> (0, u);
    readEnd = std::max (readEnd, u + n - result.muteTail);
    return true;
}

std::int64_t Timeline::fileFrame (std::int64_t u) const noexcept
{
    if (count == 0)
        return region.start;

    for (int i = 0; i < count; ++i)
    {
        const auto& p = at (i);
        if (u < p.u0 + p.n || i == count - 1)
        {
            if (p.silent)
                return fileOf (qEnd - 1);
            const auto j = std::clamp<std::int64_t> (u - p.u0, 0, p.n - 1);
            return fileOf (p.q0 + p.dir * j);
        }
    }
    return region.start;
}

} // namespace agate::flex
