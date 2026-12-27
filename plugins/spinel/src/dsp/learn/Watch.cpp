#include "dsp/learn/Watch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace spinel::learn
{

using analysis::frameCentre;
using analysis::framesPerSecond;

namespace
{
    // Measured on real takes (NOTES.md, Watching).
    constexpr int blockFrames = 50, around = 75;        // a verdict every 0.25 s, from 1 s of sound
    constexpr int leastSounding = 60, furthestMove = 60, leastMove = 3;
    constexpr int quiet = 45;                           // -55 dBFS: below it neither side says anything
    constexpr float largestOff = 20.0f;
    constexpr float movedAbove = 1.2f, movedFits = 1.5f;
    constexpr int leastBlocks = 3;                      // shorter differences are chance
    constexpr int movement = 2, otherWithin = 12;       // frames to either side; blocks to either side: 6 s
    constexpr int leastMoving = 400, largestMovement = 12;
    constexpr float otherBelow = 0.3f;
    constexpr double joinedWithin = 1.0;                // seconds: one edit, not two

    /** How far two level curves are apart, their overall difference taken out; negative where too little sounds. */
    float distance (const std::uint8_t* live, const std::uint8_t* learned, int count)
    {
        std::array<int, 512> hist {};                   // of the differences, which are whole dB
        int sounding = 0;
        for (int i = 0; i < count; ++i)
        {
            const int l = live[i], o = learned[i];
            // Digital silence is a muted track or a gap in a clip, not another take.
            if (l == 0 || o == 0 || (l <= quiet && o <= quiet))
                continue;
            ++hist[static_cast<std::size_t> (l - o + 256)];
            ++sounding;
        }
        if (sounding < leastSounding)
            return -1.0f;
        int seen = 0, median = 0;
        while ((seen += hist[static_cast<std::size_t> (median)]) * 2 < sounding)
            ++median;
        auto sum = 0.0f;
        for (int d = 0; d < static_cast<int> (hist.size()); ++d)
            sum += static_cast<float> (hist[static_cast<std::size_t> (d)]) * std::min (largestOff, static_cast<float> (std::abs (d - median)));
        return sum / static_cast<float> (sounding);
    }
}

void Watch::setLearned (std::vector<Stretch> stretches)
{
    endRun();
    std::vector<Part> next;
    for (auto& s : stretches)
    {
        Part p { std::move (s), {} };
        const auto count = static_cast<int> (p.learned.levels.size());
        p.blocks.resize (static_cast<std::size_t> (count / blockFrames));
        for (int b = 0; b < static_cast<int> (p.blocks.size()); ++b)
            for (const auto& old : parts)
            {
                // Learning one part again cuts the stretches, so their blocks no longer line up: the nearest one's verdict.
                const auto shift = static_cast<int> (std::lround ((p.learned.start - old.learned.start) * framesPerSecond));
                const auto from = b * blockFrames + shift;
                const auto oldBlock = (from + blockFrames / 2) / blockFrames;
                if (from < 0 || from + blockFrames > static_cast<int> (old.learned.levels.size()) || oldBlock >= static_cast<int> (old.blocks.size()))
                    continue;
                const auto at = p.learned.levels.begin() + b * blockFrames;
                if (std::equal (at, at + blockFrames, old.learned.levels.begin() + from))
                    p.blocks[static_cast<std::size_t> (b)] = old.blocks[static_cast<std::size_t> (oldBlock)];
            }
        next.push_back (std::move (p));
    }
    parts = std::move (next);
    findSpans();
}

void Watch::enter (std::int64_t position)
{
    part = -1;
    for (int i = 0; i < static_cast<int> (parts.size()); ++i)
    {
        const auto& learned = parts[static_cast<std::size_t> (i)].learned;
        const auto start = std::llround (learned.start * rate);
        if (position < start || position >= start + frameCentre (std::ssize (learned.levels), rate))
            continue;
        part = i;
        partStart = start;
        frame = static_cast<int> (static_cast<double> (position - start) * framesPerSecond / rate);
        while (position >= start + frameCentre (frame + 1, rate))
            ++frame;
        hopEnd = start + frameCentre (frame + 1, rate);
        first = frame + 1;      // the first frame with a whole hop on both sides
        live.clear();
        nextBlock = (first + blockFrames / 2) / blockFrames;
        energy = energyBefore = 0.0;
        samples = samplesBefore = 0;
        return;
    }
}

void Watch::hear (double sampleRate, std::int64_t position, const float* audio, int numSamples)
{
    // A host that counts in seconds may be a sample out from block to block.
    if (! running || std::abs (sampleRate - rate) > 0.5 || std::abs (position - expected) > 2)
    {
        endRun();
        rate = sampleRate;
        expected = position;
        running = true;
    }
    for (int i = 0; i < numSamples; ++i, ++expected)
    {
        if (part < 0)
        {
            // Outside what was learned: looked for once in a while.
            if ((expected & 63) == 0 || i == 0)
                enter (expected);
            if (part < 0)
                continue;
        }
        energy += static_cast<double> (audio[i]) * audio[i];
        ++samples;
        if (expected + 1 < hopEnd)
            continue;

        // Frame `frame` is centred where this hop began: its level spans the hop before and this one.
        if (frame >= first)
            live.push_back (static_cast<std::uint8_t> (std::lround (analysis::spliceLevelDb ((energy + energyBefore) / std::max (1, samples + samplesBefore)) + 100.0)));
        energyBefore = energy;
        samplesBefore = samples;
        energy = 0.0;
        samples = 0;
        ++frame;
        hopEnd = partStart + frameCentre (frame + 1, rate);
        if (frame >= static_cast<int> (parts[static_cast<std::size_t> (part)].learned.levels.size()))
        {
            judgeUpTo (frame);
            part = -1;
        }
        else
            judgeUpTo (frame - around);
    }
}

void Watch::endRun()
{
    if (running && part >= 0)
        judgeUpTo (frame + blockFrames / 2);
    running = false;
    part = -1;
}

void Watch::judgeUpTo (int end)
{
    auto& p = parts[static_cast<std::size_t> (part)];
    auto any = false;
    const auto from = nextBlock;
    for (; nextBlock < static_cast<int> (p.blocks.size()) && (nextBlock + 1) * blockFrames <= end; ++nextBlock, any = true)
        judge (p, nextBlock);
    if (! any)
        return;
    findOtherTakes (p, from, nextBlock);
    findSpans();
}

void Watch::judge (Part& p, int block)
{
    const auto& learned = p.learned.levels;
    const auto from = std::max (first, block * blockFrames - around);
    const auto to = std::min (first + static_cast<int> (live.size()), (block + 1) * blockFrames + around);
    auto& b = p.blocks[static_cast<std::size_t> (block)];
    const auto off = to <= from ? -1.0f : distance (live.data() + (from - first), learned.data() + from, to - from);
    if (off < 0.0f)
    {
        // Silence where a voice was learned says nothing; silence as learned is as learned.
        if (to > from && std::all_of (learned.begin() + from, learned.begin() + to, [] (int v) { return v <= quiet; }))
            b = {};
        return;
    }
    b.off = off;
    b.moved = false;
    compareMovement (p, block, b);
    if (off <= movedAbove)
        return;
    for (int move = -furthestMove; move <= furthestMove && ! b.moved; ++move)
    {
        const auto a = std::max (from, move), z = std::min (to, static_cast<int> (learned.size()) + move);
        if (std::abs (move) < leastMove || z <= a)
            continue;
        const auto there = distance (live.data() + (a - first), learned.data() + (a - move), z - a);
        b.moved = there >= 0.0f && there < movedFits && there < 0.5f * off;
    }
}

/** An effect changes how loud a voice is, not when it rises and falls; another take does both. */
void Watch::compareMovement (const Part& p, int block, Block& b) const
{
    const auto& learned = p.learned.levels;
    constexpr auto furthest = static_cast<int> (std::tuple_size_v<decltype (b.agreement)>) / 2;
    b.agreement = {};
    b.sounding = 0;
    const auto from = std::max (block * blockFrames, first + movement + furthest);
    const auto to = std::min ((block + 1) * blockFrames, first + static_cast<int> (live.size()) - movement - furthest);
    for (int t = from; t < std::min (to, static_cast<int> (learned.size()) - movement); ++t)
    {
        const int l0 = learned[static_cast<std::size_t> (t - movement)], l1 = learned[static_cast<std::size_t> (t + movement)];
        auto sounds = false;
        for (int i = 0; i <= 2 * furthest; ++i)
        {
            const auto at = static_cast<std::size_t> (t - first + i - furthest);
            const int v0 = live[at - movement], v1 = live[at + movement];
            if (l0 == 0 || l1 == 0 || v0 == 0 || v1 == 0 || std::max ({ l0, l1, v0, v1 }) <= quiet)
                continue;
            const auto rise = [] (int a, int z) { return static_cast<float> (std::clamp (std::max (z, quiet) - std::max (a, quiet), -largestMovement, largestMovement)); };
            const auto x = rise (l0, l1), y = rise (v0, v1);
            auto& sums = b.agreement[static_cast<std::size_t> (i)];
            sums.both += x * y;
            sums.learned += x * x;
            sums.live += y * y;
            sounds = sounds || i == furthest;
        }
        b.sounding += sounds ? 1 : 0;
    }
}

void Watch::findOtherTakes (Part& p, int from, int to)
{
    const auto count = static_cast<int> (p.blocks.size());
    for (int b = std::max (0, from - otherWithin); b < std::min (count, to + otherWithin); ++b)
    {
        std::array<Agreement, 5> sums {};
        auto sounding = 0;
        for (int i = std::max (0, b - otherWithin); i <= std::min (count - 1, b + otherWithin); ++i)
        {
            const auto& near = p.blocks[static_cast<std::size_t> (i)];
            sounding += near.sounding;
            for (std::size_t k = 0; k < sums.size(); ++k)
            {
                sums[k].both += near.agreement[k].both;
                sums[k].live += near.agreement[k].live;
                sums[k].learned += near.agreement[k].learned;
            }
        }
        auto best = 0.0f;
        for (const auto& s : sums)
            if (s.live > 0.0f && s.learned > 0.0f)
                best = std::max (best, s.both / std::sqrt (s.live * s.learned));
        auto& block = p.blocks[static_cast<std::size_t> (b)];
        block.other = block.off >= 0.0f && sounding >= leastMoving && best < otherBelow;
    }
}

void Watch::findSpans()
{
    // How well the rest fits says what to make of a difference: an effect put before Spinel changes every level a little.
    std::vector<float> known;
    for (const auto& p : parts)
        for (const auto& b : p.blocks)
            if (b.off >= 0.0f)
                known.push_back (b.off);
    spans.clear();
    if (known.empty())
        return;
    const auto quarter = known.begin() + std::ssize (known) / 4;
    std::nth_element (known.begin(), quarter, known.end());
    const auto certain = std::min (6.0f, 2.5f * *quarter + 3.5f), likely = 0.5f * certain;

    for (const auto& p : parts)
    {
        const auto count = static_cast<int> (p.blocks.size());
        for (int i = 0; i < count;)
        {
            int end = i;
            auto sure = false;
            for (; end < count; ++end)
            {
                const auto& b = p.blocks[static_cast<std::size_t> (end)];
                if (! b.moved && ! b.other && b.off <= likely)
                    break;
                sure = sure || b.moved || b.other || b.off > certain;
            }
            if (sure && end - i >= leastBlocks)
            {
                const auto at = [&] (int block) { return p.learned.start + static_cast<double> (block * blockFrames) / framesPerSecond; };
                if (! spans.empty() && at (i) - spans.back().to <= joinedWithin)
                    spans.back().to = at (end);
                else
                    spans.push_back ({ at (i), at (end) });
            }
            i = std::max (end, i + 1);
        }
    }
}

} // namespace spinel::learn
