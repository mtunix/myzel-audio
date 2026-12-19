#include "dsp/player/ZonePlayer.h"

#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace agate::player
{

namespace
{
    using Lanes = lanes::NativeLanes;

    // Only to keep the fixed-point arithmetic finite (NOTES.md, Ratio and control).
    double clampRatio (double r) noexcept
    {
        constexpr double lowest = 1.0 / 16777216.0, highest = 4096.0;
        return r > lowest ? std::min (r, highest) : lowest;
    }

    double ratioOf (Pos p) noexcept { return (double) p * (1.0 / 4294967296.0); }

    float raisedCosine (double t) noexcept { return (float) (0.5 - 0.5 * std::cos (std::numbers::pi * t)); }

    float lookup (const float* table, double t) noexcept
    {
        const double x = std::clamp (t, 0.0, 1.0) * KernelSet::gainPoints;
        const auto i = (int) x;
        const auto f = (float) (x - i);
        return table[i] + f * (table[i + 1] - table[i]);
    }
} // namespace

ZonePlayer::ZonePlayer (const KernelSet& k) : kernels (k), spliceFrames (std::make_unique<SpliceFrames>()) {}

//==============================================================================
void ZonePlayer::start (const StartParams& params) noexcept
{
    startAt (params, 0);
}

void ZonePlayer::startAt (const StartParams& params, Pos fraction) noexcept
{
    view = params.view;
    const auto* data = view.sample();
    numChannels = data != nullptr ? std::clamp (data->channels, 1, 2) : 1;
    tier = params.tier;

    // Positions are 32.32 in an int64: a zone plays at most its first 2^31 − 2P frames (NOTES.md, Position).
    region = params.region;
    constexpr std::int64_t longest = (std::int64_t (1) << 31) - 2 * stream::padFrames;
    region.start = std::clamp<std::int64_t> (region.start, 0, longest);
    region.end = std::clamp<std::int64_t> (region.end, region.start, data != nullptr ? std::min (data->frames, longest) : region.start);

    reversed = region.reverse;
    qStart = wholePos (region.start);
    qEnd = wholePos (region.end);
    mirror = wholePos (region.start + region.end - 1);
    q = qStart + wholePos (std::clamp<std::int64_t> (params.offset, 0, longest)) + std::clamp<Pos> (fraction, 0, posOne - 1);
    dir = 1;

    inc = target = toPos (clampRatio (params.ratio));
    step = 0;
    tickPhase = tickSamples;
    current = previous = choosePath (ratioOf (inc));
    switching = false;
    if (tier != Tier::draft)
        setup = kernels.scaled (tier).prepare (ratioOf (inc));
    updateReach();

    const auto length = region.end - region.start;
    const auto fadeIn = std::clamp<std::int64_t> (region.fadeIn, 0, length);
    const auto fadeOut = std::clamp<std::int64_t> (region.fadeOut, 0, length);
    fadeInEnd = qStart + wholePos (fadeIn);
    fadeOutStart = qEnd - wholePos (fadeOut);
    invFadeIn = fadeIn > 0 ? 1.0 / ((double) fadeIn * 4294967296.0) : 0.0;
    invFadeOut = fadeOut > 0 ? 1.0 / ((double) fadeOut * 4294967296.0) : 0.0;

    leave = hasPending = false;
    seam = {};
    splice.active = false;
    spliceHeld = false;
    Loop first;
    if (! latch (region.loop, first))
        first = {};
    adopt (first);
    if (inLoop && q >= loop.le)
        inLoop = false;     // a start past the loop plays out

    runValid = {};
    hungry = false;
    done = data == nullptr || ! data->isReady() || q >= qEnd;
    if (! done)
        settle();
    publishStream (ratioOf (inc));
}

void ZonePlayer::beginTick (double ratio) noexcept
{
    inc = target;
    target = toPos (clampRatio (ratio));
    step = (target - inc) / tickSamples;
    tickPhase = 0;

    // The tick's larger end ratio picks the path; back to the 2× path only below rx · 2^(−1/12).
    if (tier != Tier::draft)
    {
        const double larger = ratioOf (std::max (inc, target));
        const auto next = current == Path::scaled ? (larger < kernels.returnRatio() ? Path::twoX : Path::scaled)
                                                  : (larger > kernels.switchRatio() ? Path::scaled : Path::twoX);
        previous = current;
        current = next;
        switching = previous != current;
        if (current == Path::scaled || previous == Path::scaled)
            setup = kernels.scaled (tier).prepare (larger);
    }
    updateReach();

    if (view.streamRing() != nullptr)
        runValid = {};
    publishStream (ratioOf (target));
}

void ZonePlayer::setLoop (const LoopSpec& spec) noexcept
{
    if (leave || done)
        return;

    Loop next;
    if (! latch (spec, next))
        return;

    // Before the voice reaches either loop nothing is latched yet; anywhere else the change waits for the seam.
    const bool runUp = dir > 0 && ! decided && (! inLoop || q < loop.ls) && (next.mode == LoopMode::off || q < firstEvent (next));
    if (runUp)
    {
        adopt (next);
        hasPending = false;
    }
    else
    {
        pending = next;
        hasPending = true;
    }
}

void ZonePlayer::release() noexcept
{
    if (region.playToEnd)
        leave = true;
}

LoopSpec ZonePlayer::loopInForce() const noexcept
{
    LoopSpec spec;
    if (! inLoop)
        return spec;

    spec.mode = loop.mode;
    const auto ls = intOf (loop.ls), le = intOf (loop.le);
    spec.start = reversed ? region.start + region.end - le : ls;
    spec.end = reversed ? region.start + region.end - ls : le;
    spec.crossfade = intOf (loop.xfade);
    spec.shape = loop.shape;
    spec.correlation = loop.correlation;
    return spec;
}

//==============================================================================
ZonePlayer::Path ZonePlayer::choosePath (double ratio) const noexcept
{
    if (tier == Tier::draft)
        return Path::linear2x;
    return ratio > kernels.switchRatio() ? Path::scaled : Path::twoX;
}

int ZonePlayer::reachOf (Path p) const noexcept
{
    switch (p)
    {
        case Path::linear2x: return 2;
        case Path::twoX: return 8;
        case Path::scaled: return kernels.scaled (tier).reach (setup.stretch);
    }
    return stream::padFrames;
}

void ZonePlayer::updateReach() noexcept
{
    reach = reachOf (current);
    if (switching)
        reach = std::max (reach, reachOf (previous));
}

bool ZonePlayer::latch (const LoopSpec& spec, Loop& out) const noexcept
{
    out = {};
    if (spec.mode == LoopMode::off)
        return true;

    const auto* data = view.sample();
    if (data == nullptr)
        return false;

    // Into the timeline: a reversed zone's loop is mirrored (NOTES.md, Reverse).
    const auto sum = region.start + region.end;
    auto ls = std::max (spec.start, region.start);
    auto le = std::min (spec.end, region.end);
    if (reversed)
    {
        const auto a = sum - le, b = sum - ls;
        ls = a;
        le = b;
    }
    if (le - ls < 1)
        return false;

    // The crossfade reads one loop length away: before ls going forward, after le going backwards.
    std::int64_t x = spec.mode == LoopMode::alternate ? 0 : std::max<std::int64_t> (0, spec.crossfade);
    auto limitCrossfade = [&] (std::int64_t lo, std::int64_t hi)
    {
        x = std::min (x, le - ls);
        if (spec.mode == LoopMode::forward)
            x = std::min (x, ls - lo);
        else if (spec.mode == LoopMode::reverse)
            x = std::min (x, hi - le);
        x = std::max<std::int64_t> (x, 0);
    };
    limitCrossfade (region.start, region.end);

    auto span = [&] (std::int64_t& first, std::int64_t& end)
    {
        auto lo = spec.mode == LoopMode::forward ? ls - x : ls;
        auto hi = spec.mode == LoopMode::reverse ? le + x : le;
        first = reversed ? sum - hi : lo;
        end = reversed ? sum - lo : hi;
    };

    // Clamped to the frames the view holds resident: the region holding most of the loop.
    std::int64_t first = 0, end = 0;
    span (first, end);
    int best = -1;
    std::int64_t bestOverlap = 0;
    for (int i = 0; i < data->numRegions; ++i)
    {
        const auto& r = data->regions[(size_t) i];
        const auto overlap = std::min (end, r.first + r.count) - std::max (first, r.first);
        if (overlap > bestOverlap)
        {
            best = i;
            bestOverlap = overlap;
        }
    }
    if (best < 0)
        return false;

    if (bestOverlap < end - first)
    {
        const auto& r = data->regions[(size_t) best];
        const auto lo = reversed ? sum - (r.first + r.count) : r.first;
        const auto hi = reversed ? sum - r.first : r.first + r.count;
        ls = std::max (ls, lo);
        le = std::min (le, hi);
        if (le - ls < 1)
            return false;
        limitCrossfade (std::max (lo, region.start), std::min (hi, region.end));
        span (first, end);
    }

    out.mode = spec.mode;
    out.ls = wholePos (ls);
    out.le = wholePos (le);
    out.last = out.le - posOne;
    out.length = out.le - out.ls;
    out.xfade = wholePos (x);
    out.shape = spec.shape;
    out.correlation = std::clamp (spec.correlation, -0.5f, 1.0f);
    out.spanFirst = first;
    out.spanEnd = end;
    return true;
}

void ZonePlayer::adopt (const Loop& next) noexcept
{
    loop = next;
    inLoop = loop.mode != LoopMode::off;
    decided = adoptAtWrap = false;

    if (inLoop && loop.shape == LoopCrossfadeShape::correlated && ! myzel::dsp::isExactly (loop.correlation, tableCorrelation))
    {
        // Fink, Holters & Zölzer's eq. 17 (NOTES.md, Loops); built when an edit changes the correlation.
        const double r = loop.correlation;
        for (int i = 0; i <= KernelSet::gainPoints; ++i)
        {
            const double t = (double) i / KernelSet::gainPoints;
            correlatedGain[(size_t) i] = (float) (t / std::sqrt (1.0 - 2.0 * (1.0 - r) * t * (1.0 - t)));
        }
        correlatedGain[KernelSet::gainPoints + 1] = correlatedGain[KernelSet::gainPoints];
        tableCorrelation = loop.correlation;
    }
}

void ZonePlayer::adoptPending() noexcept
{
    if (hasPending)
    {
        hasPending = false;
        adopt (pending);
    }
}

Pos ZonePlayer::firstEvent (const Loop& l) const noexcept
{
    return l.mode == LoopMode::forward ? l.le - lead (l) : l.last + 1;
}

Pos ZonePlayer::lead (const Loop& l) const noexcept
{
    // A seam without a crossfade is decided where the seam buffer's reads begin.
    return l.xfade > 0 ? l.xfade : spliceZone();
}

Pos ZonePlayer::spliceZone() const noexcept
{
    // The kernel's window crosses the join, or its plane-O taps read values remade across it (±48 frames).
    return wholePos (reach + halfBandTaps + 5);
}

//==============================================================================
// A seam is decided where its crossfade begins: whether it wraps and where it lands (NOTES.md, The pass).

bool ZonePlayer::decisionReached() const noexcept
{
    if (loop.mode == LoopMode::forward)
        return q >= loop.le - lead (loop);
    if (loop.mode == LoopMode::reverse)
        return dir < 0 && q < loop.ls + lead (loop);
    return false;
}

void ZonePlayer::decide() noexcept
{
    const bool forward = loop.mode == LoopMode::forward;
    Seam s;
    s.at = forward ? loop.le : loop.ls;
    s.land = forward ? loop.ls : loop.le;
    auto x = loop.xfade;
    bool wraps = ! leave;
    bool adoptLater = false;

    if (wraps && hasPending)
    {
        if (pending.mode == LoopMode::off)
        {
            hasPending = false;
            wraps = false;
        }
        else if (pending.mode == loop.mode)
        {
            if (forward ? q < pending.le - lead (pending) : q >= pending.ls + lead (pending))
            {
                adoptPending();
                return;
            }
            s.land = forward ? pending.ls : pending.le;
            x = std::min (x, pending.xfade);
            adoptLater = true;
        }
        else
        {
            adoptLater = true;
        }
    }

    // Decided late (a start inside the region, a loop taken on the way): the crossfade begins here, at t = 0.
    x = wraps ? std::max<Pos> (0, std::min (x, forward ? s.at - q : q - s.at)) : 0;
    s.x = x;
    s.invX = x > 0 ? 1.0 / (double) x : 0.0;

    seam = s;
    decided = true;
    crossWraps = wraps;
    adoptAtWrap = adoptLater;

    splice.active = false;
    if (wraps && x == 0)
        buildSplice();
}

void ZonePlayer::buildSplice() noexcept
{
    // In file frames: the side beyond the seam, in the direction of travel, is read `shift` frames away (NOTES.md, Reverse).
    const bool forwardSeam = loop.mode == LoopMode::forward;
    const auto tAt = intOf (seam.at), tLand = intOf (seam.land);
    const auto join = reversed ? region.start + region.end - tAt : tAt;
    const bool beyondHigh = forwardSeam != reversed;
    const auto shift = reversed ? tAt - tLand : tLand - tAt;

    const auto half = std::clamp ((2 * reach + 64 + 7) / 8 * 8, 104, spliceHalf);
    const auto first = join - half, end = join + half;
    auto& frames = *spliceFrames;
    const auto last = (size_t) (numChannels - 1);

    const SpliceKey key { join, shift, half, beyondHigh };
    if (spliceHeld && key == spliceBuilt)
    {
        splice.run = { { frames.even[0].data(), frames.even[last].data() }, { frames.odd[0].data(), frames.odd[last].data() }, first, first, end };
        splice.at = seam.at;
        splice.shift = seam.at - seam.land;
        splice.wrapped = false;
        splice.active = true;
        return;
    }
    spliceHeld = false;

    for (int side = 0; side < 2; ++side)
    {
        const auto lo = side == 0 ? first : join, hi = side == 0 ? join : end;
        const auto offset = (side == 1) == beyondHigh ? shift : std::int64_t (0);
        for (auto f = lo; f < hi; f += 512)
        {
            const auto n = std::min<std::int64_t> (512, hi - f);
            stream::FrameRun from;
            if (! view.findWindow (f + offset, f + offset + n, from))
                return;
            for (int c = 0; c < numChannels; ++c)
            {
                std::copy_n (from.evenAt (c, f + offset), n, frames.even[(size_t) c].data() + (f - first));
                std::copy_n (from.oddAt (c, f + offset), n, frames.odd[(size_t) c].data() + (f - first));
            }
        }
    }

    // O[i] reads E[i − 47 … i + 48]: the values whose taps straddle the join are remade from the joined frames.
    for (int c = 0; c < numChannels; ++c)
        for (auto i = join - halfBandTaps; i < join + halfBandTaps - 1; ++i)
            frames.odd[(size_t) c][(size_t) (i - first)] = halfBandOdd (kernels.halfBand(), frames.even[(size_t) c].data() + (i - first));

    spliceBuilt = key;
    spliceHeld = true;
    splice.run = { { frames.even[0].data(), frames.even[last].data() }, { frames.odd[0].data(), frames.odd[last].data() }, first, first, end };
    splice.at = seam.at;
    splice.shift = seam.at - seam.land;
    splice.wrapped = false;
    splice.active = true;
}

bool ZonePlayer::spliceRead (Pos t, Pos& p) const noexcept
{
    const auto u = splice.wrapped ? t + splice.shift : t;
    const auto zone = spliceZone();
    if (u < splice.at - zone || u >= splice.at + zone)
        return false;

    p = toFile (u);
    const auto x = intOf (p);
    return x - reach >= splice.run.first && x + reach + 1 <= splice.run.end;
}

bool ZonePlayer::pastSeam() const noexcept
{
    if (! decided)
        return false;
    return loop.mode == LoopMode::forward ? q >= seam.at : dir < 0 && q < seam.at;
}

void ZonePlayer::wrap() noexcept
{
    decided = false;
    if (! crossWraps)
    {
        inLoop = false;
        return;
    }

    if (loop.mode == LoopMode::forward)
        q -= seam.at - seam.land;
    else
        q += seam.land - seam.at;
    splice.wrapped = true;

    if (adoptAtWrap)
    {
        const auto landed = q;
        const auto heading = dir;
        adoptPending();
        normalise();
        if (q != landed || dir != heading)
            splice.active = false;
    }

    // A loop shorter than one step wraps more than once; the seam buffer no longer lies where the voice is.
    if (inLoop && loop.mode == LoopMode::forward && q >= loop.le)
    {
        q -= loop.length * ((q - loop.le) / loop.length + 1);
        splice.active = false;
    }
    else if (inLoop && loop.mode == LoopMode::reverse && dir < 0 && q < loop.ls)
    {
        q += loop.length * ((loop.ls - q - 1) / loop.length + 1);
        splice.active = false;
    }
}

bool ZonePlayer::turnReached() const noexcept
{
    if (loop.mode == LoopMode::reverse)
        return dir > 0 && q > loop.last;
    if (loop.mode == LoopMode::alternate)
        return dir > 0 ? q > loop.last : q < loop.ls;
    return false;
}

void ZonePlayer::turn() noexcept
{
    const auto mode = loop.mode;
    const auto ls = loop.ls, last = loop.last;

    if (dir > 0 && mode == LoopMode::alternate && leave)
    {
        inLoop = false;
        return;
    }

    if (hasPending)
    {
        adoptPending();
        if (! inLoop || loop.mode != mode)
        {
            normalise();
            return;
        }

        // The loop moved on past this turn: the voice goes on to it.
        if (dir > 0 ? q <= loop.last : q >= loop.ls)
            return;
    }

    // The turning frames play once (NOTES.md, Loops).
    if (dir > 0)
    {
        q = 2 * last - q;
        dir = -1;
    }
    else
    {
        q = 2 * ls - q;
        dir = 1;
    }
}

void ZonePlayer::normalise() noexcept
{
    // A loop that changed mode, taken at a pass: the voice turns where it is, or jumps in when it lies past the loop.
    decided = false;
    if (! inLoop)
        return;

    switch (loop.mode)
    {
        case LoopMode::forward:
            dir = 1;
            if (q >= loop.le)
                q -= loop.length * ((q - loop.le) / loop.length + 1);
            break;

        case LoopMode::reverse:
            if (dir > 0 && q > loop.last)
                dir = -1;
            else if (dir < 0 && q < loop.ls)
                q += loop.length * ((loop.ls - q - 1) / loop.length + 1);
            break;

        case LoopMode::alternate:
            if (dir > 0 && q > loop.last)
                dir = -1;
            else if (dir < 0 && q < loop.ls)
                dir = 1;
            break;

        case LoopMode::off:
            break;
    }
}

void ZonePlayer::settle() noexcept
{
    constexpr int maxPasses = 8;
    int pass = 0;
    for (; pass < maxPasses && inLoop; ++pass)
    {
        if (! decided && decisionReached())
            decide();
        else if (pastSeam())
            wrap();
        else if (turnReached())
            turn();
        else
            break;
    }

    // An alternate loop shorter than one step can turn more often than the passes allow.
    if (pass == maxPasses && inLoop && loop.mode == LoopMode::alternate)
        q = std::clamp (q, loop.ls, loop.last);

    done = dir > 0 ? q >= qEnd : q < qStart;
}

void ZonePlayer::publishStream (double ratio) noexcept
{
    auto* ring = view.streamRing();
    if (ring == nullptr || done)
        return;

    ring->rate.store ((float) (ratio * kernels.hostRate()), std::memory_order_relaxed);

    // P behind the position: the widest kernel at the stretch cap reads less (NOTES.md, Padding).
    const auto x = intOf (toFile (q));
    view.keep (x - stream::padFrames, x + stream::padFrames + 1);
}

std::int64_t ZonePlayer::framesAhead() const noexcept
{
    if (done)
        return 0;

    const auto x = intOf (toFile (q));
    const auto end = x - reach + view.availableFrom (x - reach, 1);
    const auto first = x + reach + 1 - view.availableFrom (x + reach, -1);

    if (inLoop && ! leave && first <= loop.spanFirst - reach && end >= loop.spanEnd + reach)
        return unlimited;

    const auto ahead = fileDirection() > 0 ? end - reach - 1 - x : x - (first + reach);
    return std::max<std::int64_t> (0, ahead);
}

//==============================================================================
bool ZonePlayer::window (int slot, std::int64_t frame) noexcept
{
    auto& run = runs[(size_t) slot];
    if (runValid[(size_t) slot] && frame - reach >= run.first && frame + reach + 1 <= run.end)
        return true;

    runValid[(size_t) slot] = view.findWindow (frame - reach, frame + reach + 1, run);
    return runValid[(size_t) slot];
}

template <bool stereo>
void ZonePlayer::readPath (Path p, const stream::FrameRun& run, Pos at, float* v) const noexcept
{
    switch (p)
    {
        case Path::linear2x: readLinear2x<stereo> (run, at, v); break;
        case Path::twoX: readTwoX<Lanes, stereo> (kernels.twoX(), run, at, v); break;
        case Path::scaled: readScaled<Lanes, stereo> (kernels.scaled (tier), setup, run, at, v); break;
    }
}

void ZonePlayer::readAt (Pos t, int slot, float* v) noexcept
{
    Pos p = 0;
    const bool joined = splice.active && slot == 0 && spliceRead (t, p);
    if (! joined)
        p = toFile (t);
    const auto x = intOf (p);
    if (! joined && ! window (slot, x))
    {
        v[0] = v[1] = 0.0f;
        hungry = true;
        return;
    }

    const auto& run = joined ? splice.run : runs[(size_t) slot];
    if (step == 0 && inc == posOne && fractionOf (p) == 0)
    {
        for (int c = 0; c < numChannels; ++c)
            v[c] = *run.evenAt (c, x);
        return;
    }

    auto read = [&] (Path path, float* into)
    {
        if (numChannels == 2)
            readPath<true> (path, run, p, into);
        else
            readPath<false> (path, run, p, into);
    };

    if (! switching)
    {
        read (current, v);
        return;
    }

    // Crossing rx: this tick on both paths, linearly over its 16 samples (NOTES.md, Ratio and control).
    float a[2] {}, b[2] {};
    read (previous, a);
    read (current, b);
    const auto w = (float) (tickPhase + 1) * (1.0f / (float) tickSamples);
    for (int c = 0; c < numChannels; ++c)
        v[c] = (1.0f - w) * a[c] + w * b[c];
}

void ZonePlayer::crossfadeGains (double t, float& gOut, float& gIn) const noexcept
{
    switch (loop.shape)
    {
        case LoopCrossfadeShape::equalGain:
            gIn = (float) t;
            gOut = (float) (1.0 - t);
            break;
        case LoopCrossfadeShape::equalPower:
            gIn = lookup (kernels.equalPower().data(), t);
            gOut = lookup (kernels.equalPower().data(), 1.0 - t);
            break;
        case LoopCrossfadeShape::correlated:
            gIn = lookup (correlatedGain.data(), t);
            gOut = lookup (correlatedGain.data(), 1.0 - t);
            break;
    }
}

//==============================================================================
void ZonePlayer::finishRun (int samples) noexcept
{
    if (tickPhase < tickSamples)
    {
        tickPhase += samples;
        if (tickPhase >= tickSamples)
        {
            tickPhase = tickSamples;
            inc = target;
            step = 0;
            if (switching)
            {
                switching = false;
                updateReach();
            }
        }
    }
    settle();
}

void ZonePlayer::render (float* const* out, int numSamples) noexcept
{
    int k = 0;
    while (k < numSamples)
    {
        if (done)
        {
            for (int c = 0; c < numChannels; ++c)
                std::fill (out[c] + k, out[c] + numSamples, 0.0f);
            return;
        }

        auto count = numSamples - k;
        if (tickPhase < tickSamples)
            count = std::min (count, tickSamples - tickPhase);

        const auto rendered = switching ? 0 : renderRun (out, k, count);
        if (rendered > 0)
        {
            k += rendered;
        }
        else
        {
            renderOne (out, k);
            ++k;
        }
    }
}

void ZonePlayer::renderOne (float* const* out, int offset) noexcept
{
    float v[2] {};
    readAt (q, 0, v);

    if (inLoop && decided && crossWraps && seam.x > 0)
    {
        // The crossfade toward the material the seam lands on (NOTES.md, Loops).
        bool inRegion = false;
        double t = 0.0;
        Pos other = 0;
        if (loop.mode == LoopMode::forward && q >= seam.at - seam.x)
        {
            inRegion = true;
            t = (double) (q - (seam.at - seam.x)) * seam.invX;
            other = q - (seam.at - seam.land);
        }
        else if (loop.mode == LoopMode::reverse && dir < 0 && q <= seam.at + seam.x)
        {
            inRegion = true;
            t = (double) (seam.at + seam.x - q) * seam.invX;
            other = q + (seam.land - seam.at);
        }

        if (inRegion)
        {
            float w[2] {}, gOut = 1.0f, gIn = 0.0f;
            readAt (other, 1, w);
            crossfadeGains (t, gOut, gIn);
            for (int c = 0; c < numChannels; ++c)
                v[c] = gOut * v[c] + gIn * w[c];
        }
    }

    // Fades by position; outside them the gain is skipped, not multiplied (Gate 1).
    if (q < fadeInEnd)
    {
        const auto g = raisedCosine ((double) (q - qStart) * invFadeIn);
        for (int c = 0; c < numChannels; ++c)
            v[c] *= g;
    }
    if (q >= fadeOutStart && invFadeOut > 0.0)
    {
        const auto g = raisedCosine ((double) (qEnd - q) * invFadeOut);
        for (int c = 0; c < numChannels; ++c)
            v[c] *= g;
    }

    for (int c = 0; c < numChannels; ++c)
        out[c][offset] = v[c];

    q += dir > 0 ? inc : -inc;
    inc += step;
    finishRun (1);
}

//==============================================================================
template <int fileDir, bool stereo, typename Read>
int ZonePlayer::runLoop (float* const* out, int offset, int count, Pos stop, Read&& read) noexcept
{
    auto p = toFile (q);
    auto i = inc;
    const auto s = step;
    auto* left = out[0] + offset;
    auto* right = out[stereo ? 1 : 0] + offset;

    int j = 0;
    for (; j < count; ++j)
    {
        if constexpr (fileDir > 0)
        {
            if (p >= stop)
                break;
        }
        else
        {
            if (p < stop)
                break;
        }

        float v[2];
        read (p, v);
        left[j] = v[0];
        if constexpr (stereo)
            right[j] = v[1];

        if constexpr (fileDir > 0)
            p += i;
        else
            p -= i;
        i += s;
    }

    q = toFile (p);
    inc = i;
    if (j > 0)
        finishRun (j);
    return j;
}

template <int fileDir>
int ZonePlayer::runCopy (float* const* out, int offset, int count, Pos stop) noexcept
{
    const auto p = toFile (q);
    std::int64_t n = 0;
    if constexpr (fileDir > 0)
        n = p < stop ? (stop - p + posOne - 1) / posOne : 0;
    else
        n = p >= stop ? (p - stop) / posOne + 1 : 0;

    const auto samples = (int) std::min<std::int64_t> (n, count);
    const auto& run = runs[0];
    const auto x = intOf (p);
    for (int c = 0; c < numChannels; ++c)
    {
        const auto* src = run.evenAt (c, x);
        auto* dst = out[c] + offset;
        if constexpr (fileDir > 0)
            std::copy (src, src + samples, dst);
        else
            for (int j = 0; j < samples; ++j)
                dst[j] = src[-j];
    }

    q = toFile (p + (Pos) fileDir * (Pos) samples * posOne);
    if (samples > 0)
        finishRun (samples);
    return samples;
}

int ZonePlayer::renderRun (float* const* out, int offset, int count) noexcept
{
    // The plain stretch of the timeline: no fade, and no loop decision, seam, crossfade or turn ahead in this direction.
    auto qa = invFadeIn > 0.0 ? fadeInEnd : qStart;
    auto qb = invFadeOut > 0.0 ? fadeOutStart : qEnd;
    if (inLoop)
    {
        switch (loop.mode)
        {
            case LoopMode::forward:
                if (! decided)
                    qb = std::min (qb, loop.le - lead (loop));
                else
                    qb = std::min (qb, seam.x > 0 ? seam.at - seam.x : seam.at);
                break;
            case LoopMode::reverse:
                if (dir > 0)
                    qb = std::min (qb, loop.last + 1);
                else if (! decided)
                    qa = std::max (qa, loop.ls + lead (loop));
                else
                    qa = std::max (qa, seam.x > 0 ? seam.at + seam.x + 1 : seam.at);
                break;
            case LoopMode::alternate:
                if (dir > 0)
                    qb = std::min (qb, loop.last + 1);
                else
                    qa = std::max (qa, loop.ls);
                break;
            case LoopMode::off:
                break;
        }
    }
    if (splice.active)
    {
        // The seam buffer's zone, in the voice's timeline: one sample at a time through readAt.
        const auto centre = splice.wrapped ? splice.at - splice.shift : splice.at;
        const auto zone = spliceZone();
        if (dir > 0)
        {
            if (q < centre - zone)
                qb = std::min (qb, centre - zone);
            else if (q < centre + zone)
                return 0;
            else if (splice.wrapped)
                splice.active = false;
        }
        else
        {
            if (q >= centre + zone)
                qa = std::max (qa, centre + zone);
            else if (q >= centre - zone)
                return 0;
            else if (splice.wrapped)
                splice.active = false;
        }
    }

    if (q < qa || q >= qb)
        return 0;

    const auto p = toFile (q);
    if (! window (0, intOf (p)))
        return 0;

    // Where the timeline leaves [qa, qb) or the kernel's window leaves the run, mapped to the file.
    const auto& run = runs[0];
    const int fd = fileDirection();
    Pos stop = 0;
    if (fd > 0)
        stop = std::min (reversed ? mirror - qa + 1 : qb, wholePos (run.end - reach));
    else
        stop = std::max (reversed ? mirror - qb + 1 : qa, wholePos (run.first + reach));

    if (step == 0 && inc == posOne && fractionOf (p) == 0)
        return fd > 0 ? runCopy<1> (out, offset, count, stop) : runCopy<-1> (out, offset, count, stop);

    auto go = [&] (auto read, auto stereoTag) -> int
    {
        constexpr bool stereo = decltype (stereoTag)::value;
        return fd > 0 ? runLoop<1, stereo> (out, offset, count, stop, read)
                      : runLoop<-1, stereo> (out, offset, count, stop, read);
    };

    const auto& table = kernels.twoX();
    const auto& scaled = kernels.scaled (tier);
    const auto k = setup;

    if (numChannels == 2)
    {
        const std::true_type stereo;
        switch (current)
        {
            case Path::linear2x: return go ([&run] (Pos at, float* v) { readLinear2x<true> (run, at, v); }, stereo);
            case Path::twoX: return go ([&run, &table] (Pos at, float* v) { readTwoX<Lanes, true> (table, run, at, v); }, stereo);
            case Path::scaled: return go ([&run, &scaled, k] (Pos at, float* v) { readScaled<Lanes, true> (scaled, k, run, at, v); }, stereo);
        }
    }

    const std::false_type mono;
    switch (current)
    {
        case Path::linear2x: return go ([&run] (Pos at, float* v) { readLinear2x<false> (run, at, v); }, mono);
        case Path::twoX: return go ([&run, &table] (Pos at, float* v) { readTwoX<Lanes, false> (table, run, at, v); }, mono);
        case Path::scaled: return go ([&run, &scaled, k] (Pos at, float* v) { readScaled<Lanes, false> (scaled, k, run, at, v); }, mono);
    }
    return 0;
}

//==============================================================================
std::unique_ptr<PlayerFactory> makePlayerFactory()
{
    return std::make_unique<ZonePlayerFactory>();
}

} // namespace agate::player
