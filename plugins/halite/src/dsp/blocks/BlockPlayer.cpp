#include "dsp/blocks/BlockPlayer.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace halite::dsp::blocks
{

using myzel::dsp::isExactly;

namespace
{
    constexpr double cutMs = 3.0;               // each of the cut smoother's two poles: 90 % of a step in 12 ms

    // The comparison with the scan (NOTES.md, Is it still the scanned audio?).
    constexpr float loudShare = 0.95f, loudWithinDb = 40.0f;
    constexpr float tellingUnderLoudDb = 28.0f, tellingFloorDb = -60.0f;
    constexpr int fewestDifferences = 12;
    constexpr float largestDifferenceDb = 20.0f;
    constexpr float changedAboveDb = 5.0f, sameBelowDb = 2.5f;

    constexpr double dbToLog = std::numbers::ln10 / 20.0;

    double depthOf (float reductionDb) noexcept { return -std::expm1 (-(double) std::max (reductionDb, 0.0f) * dbToLog); }
    float reductionOf (double depth) noexcept { return depth > 0.0 ? (float) (-std::log1p (-std::min (depth, 0.999999)) / dbToLog) : 0.0f; }

    double within (double seconds, double start, double end) noexcept
    {
        return faded (seconds - start, fadeSeconds, FadeCurve::smooth) * faded (end - seconds, fadeSeconds, FadeCurve::smooth);
    }

    std::uint64_t fingerprintOf (const Stretch& s) noexcept
    {
        // FNV-1a
        auto hash = std::uint64_t { 14695981039346656037u };
        const auto add = [&] (std::uint64_t v) { hash = (hash ^ v) * std::uint64_t { 1099511628211u }; };
        add ((std::uint64_t) s.firstColumn);
        for (const auto& c : s.columns)
            add (c.peak);
        return hash;
    }

    /** The level a stretch's loud columns reach, less what still tells one recording from another. */
    float tellingLevelOf (const Stretch& s) noexcept
    {
        std::array<int, 256> counts {};
        auto loudest = 0;
        for (const auto& c : s.columns)
        {
            ++counts[c.peak];
            loudest = std::max (loudest, (int) c.peak);
        }
        const auto lowest = std::max (1, loudest - (int) (2.0f * loudWithinDb));
        auto total = 0;
        for (int b = lowest; b <= loudest; ++b)
            total += counts[(size_t) b];
        auto over = 0, loud = loudest;
        for (; loud > lowest; --loud)
            if (over += counts[(size_t) loud]; (float) over >= (1.0f - loudShare) * (float) total)
                break;
        return std::max (toDb ((std::uint8_t) loud) - tellingUnderLoudDb, tellingFloorDb);
    }
}

BlockPlayer::~BlockPlayer()
{
    delete incoming.load();
    delete outgoing.load();
    delete way.ready;
    delete wayBefore.ready;
}

void BlockPlayer::prepare (double rate)
{
    sampleRate = rate;
    hopRate = rate / Detector::hopSize;
    const auto fadeHops = std::max (1, (int) std::lround (fadeSeconds * hopRate));
    planFade.setLength (fadeHops);
    presence.setLength (fadeHops);

    if (planFading)
        delete std::exchange (wayBefore.ready, nullptr);
    planFading = false;
    onNow = playingNow = false;
    restart();
    followNow.store (0.0f);
    changedNow.store (false);
}

void BlockPlayer::publish (std::unique_ptr<Plan> plan)
{
    auto next = std::make_unique<Ready>();
    if (plan != nullptr)
        next->plan = std::move (*plan);
    for (const auto& s : next->plan.stretches)
        next->known.push_back ({ fingerprintOf (s), tellingLevelOf (s) });

    collect();
    delete incoming.exchange (next.release(), std::memory_order_acq_rel);
}

void BlockPlayer::collect()
{
    delete outgoing.exchange (nullptr, std::memory_order_acquire);
}

void BlockPlayer::restart() noexcept
{
    // The audio before this place keeps the reductions it has, so nothing here has to fade.
    retire();
    way.active = {};
    heardFirst = heardCount = 0;
    listening = false;
    forgetComparison();
    presence.jumpTo (onNow && playingNow);
}

void BlockPlayer::beginBlock (bool on, bool playing, const DetectorSettings& s) noexcept
{
    if (on && ! onNow)
        forgetComparison();
    onNow = on;
    playingNow = playing;
    thresholdDb = s.thresholdDb;
    thresholdAbsDb = s.thresholdAbsDb;
    rangeDb = s.rangeDb;
    takePlan();
}

void BlockPlayer::retire() noexcept
{
    if (! planFading)
        return;
    planFading = false;
    // Empty since takePlan() found it so: only this thread fills it.
    if (wayBefore.ready != nullptr)
        outgoing.store (wayBefore.ready, std::memory_order_release);
    wayBefore = {};
}

void BlockPlayer::takePlan() noexcept
{
    // One plan at a time fades in, and the one it replaces has to have somewhere to go.
    if (planFading || outgoing.load (std::memory_order_relaxed) != nullptr)
        return;
    auto* next = incoming.exchange (nullptr, std::memory_order_acquire);
    if (next == nullptr)
        return;

    // An edit leaves the scanned audio as it was: a comparison under way goes on.
    auto same = std::ptrdiff_t { -1 };
    if (stretch >= 0)
        for (size_t i = 0; i < next->known.size(); ++i)
            if (next->known[i].fingerprint == way.ready->known[(size_t) stretch].fingerprint)
                same = (std::ptrdiff_t) i;

    wayBefore = way;
    way = {};
    way.ready = next;
    planFading = true;
    planFade.jumpTo (false);
    planFade.moveTo (true);
    if (same >= 0)
        stretch = same;
    else
        forgetComparison();
    if (presence.atZero())
        retire();
}

BlockPlayer::Cut BlockPlayer::cutAt (Way& w, double sample) noexcept
{
    if (w.ready == nullptr)
        return {};

    const auto& plan = w.ready->plan;
    const auto seconds = sample / sampleRate, hop = 1.0 / hopRate;
    constexpr auto half = 0.5 * fadeSeconds;

    // Stretches lie a column apart or more: no two fades sum to more than 1.
    Cut cut;
    for (auto s = std::partition_point (plan.stretches.begin(), plan.stretches.end(), [&] (const Stretch& x) { return x.end() + half <= seconds; });
         s != plan.stretches.end() && s->start() - half < seconds; ++s)
        cut.share += within (seconds, s->start(), s->end());
    cut.share = std::min (cut.share, 1.0);

    // The curve a hop before, at and a hop after the place this hop's value is centred on.
    std::array<double, 3> curve {};
    const std::array<double, 3> at { seconds - hop, seconds, seconds + hop };
    const auto threshold = plan.detection == Detection::voice ? thresholdDb : thresholdAbsDb;
    for (auto& a : w.active)
        a.used = false;
    const auto reach = 0.5 * plan.options.fadeMs / 1000.0;
    for (auto b = std::partition_point (plan.blocks.begin(), plan.blocks.end(), [&] (const Block& x) { return x.end + reach <= at.front(); });
         b != plan.blocks.end() && b->start - reach < at.back(); ++b)
    {
        const auto index = b - plan.blocks.begin();
        const auto fades = fadesOf (plan.blocks, (size_t) index, plan.options.fadeMs);
        if (b->end + 0.5 * fades.out <= at.front() || b->start - 0.5 * fades.in >= at.back())
            continue;
        const auto target = (float) depthOf (cutDb (*b, threshold, rangeDb));
        auto slot = std::find_if (w.active.begin(), w.active.end(), [&] (const Active& a) { return a.block == index; });
        if (slot == w.active.end())
        {
            slot = std::find_if (w.active.begin(), w.active.end(), [] (const Active& a) { return a.block < 0; });
            if (slot != w.active.end())
            {
                slot->block = index;
                slot->depth.setTime (cutMs, hopRate);
                slot->depth.jumpTo (target);
            }
        }
        auto depth = (double) target;
        if (slot != w.active.end())
        {
            slot->used = true;
            slot->depth.setTarget (target);
            depth = (double) slot->depth.next();
        }
        for (size_t i = 0; i < curve.size(); ++i)
            curve[i] += depth * shareOf (*b, fades, plan.options.curve, at[i]);
    }
    for (auto& a : w.active)
        if (! a.used)
            a.block = -1;

    // The B-spline through the hops flattens a curve by an eighth of its 2nd difference: put back, but never past the
    // curve itself, so that a plateau stays exact.
    const auto [lowest, highest] = std::minmax ({ curve[0], curve[1], curve[2] });
    cut.depth = std::clamp (curve[1] - 0.125 * (curve[0] - 2.0 * curve[1] + curve[2]), lowest, highest);
    return cut;
}

void BlockPlayer::hop (DetectorFrame& f, int renderDelay) noexcept
{
    compareUpTo (f.position);
    presence.moveTo (onNow && playingNow && ! changed);
    changedNow.store (changed && onNow && playingNow, std::memory_order_relaxed);
    if (presence.atZero())
    {
        retire();
        way.active = {};
        followNow.store (0.0f, std::memory_order_relaxed);
        return;
    }

    const auto sample = (double) (f.reductionPosition + renderDelay);
    const auto now = cutAt (way, sample);
    auto share = now.share, cut = now.share * now.depth;
    if (planFading)
    {
        const auto before = cutAt (wayBefore, sample);
        const auto mix = (double) planFade.next();
        const auto cutBefore = before.share * before.depth;
        share = before.share + mix * (share - before.share);
        cut = cutBefore + mix * (cut - cutBefore);
        if (planFade.atOne())
            retire();
    }
    const auto present = (double) presence.next();
    share *= present;
    cut *= present;
    followNow.store ((float) share, std::memory_order_relaxed);
    if (! (share > 0.0))
        return;

    for (auto& r : f.reductions)
        r.essDb = reductionOf (cut + (share < 1.0 ? (1.0 - share) * depthOf (r.essDb) : 0.0));
}

std::int64_t BlockPlayer::firstSampleOf (std::int64_t c) const noexcept
{
    return (std::int64_t) std::ceil ((double) c * columnSeconds * sampleRate - 1.0e-6);
}

void BlockPlayer::input (const float* const* channels, int numChannels, int numSamples, std::int64_t position) noexcept
{
    if (! onNow || ! playingNow)
    {
        listening = false;
        return;
    }

    if (! listening || position != nextInput)
    {
        listening = true;
        column = (std::int64_t) std::floor ((double) position / (columnSeconds * sampleRate));
        while (firstSampleOf (column + 1) <= position)
            ++column;
        while (firstSampleOf (column) > position)
            --column;
        columnWhole = firstSampleOf (column) == position;
        columnEnd = firstSampleOf (column + 1);
        columnPeak = 0.0f;
    }
    nextInput = position + numSamples;

    for (int i = 0; i < numSamples;)
    {
        const auto n = (int) std::min<std::int64_t> (numSamples - i, columnEnd - (position + i));
        for (int c = 0; c < numChannels; ++c)
            for (int j = i; j < i + n; ++j)
                if (const auto x = std::abs (channels[c][j]); x > columnPeak && std::isfinite (x))
                    columnPeak = x;
        i += n;
        if (position + i < columnEnd)
            break;

        if (columnWhole && heardCount < heardSlots)
        {
            heard[(heardFirst + heardCount) % heardSlots] = { column, columnEnd, std::max (20.0f * std::log10 (std::max (columnPeak, 1.0e-9f)), toDb (0)) };
            ++heardCount;
        }
        ++column;
        columnEnd = firstSampleOf (column + 1);
        columnPeak = 0.0f;
        columnWhole = true;
    }
}

void BlockPlayer::forgetComparison() noexcept
{
    stretch = -1;
    numDifferences = nextDifference = 0;
    gainDb = 0.0f;
    changed = false;
}

void BlockPlayer::compareUpTo (std::int64_t position) noexcept
{
    // Read at the hop a column ends in, so a chunk's length never moves the result.
    for (; heardCount > 0 && heard[heardFirst].end <= position; --heardCount)
    {
        compare (heard[heardFirst]);
        heardFirst = (heardFirst + 1) % heardSlots;
    }
}

void BlockPlayer::compare (const Heard& h) noexcept
{
    if (way.ready == nullptr)
        return;

    const auto& stretches = way.ready->plan.stretches;
    const auto holds = [&] (const Stretch& s) { return h.column >= s.firstColumn && h.column < s.endColumn(); };
    if (stretch < 0 || ! holds (stretches[(size_t) stretch]))
    {
        forgetComparison();
        const auto s = std::partition_point (stretches.begin(), stretches.end(), [&] (const Stretch& x) { return x.endColumn() <= h.column; });
        if (s == stretches.end() || ! holds (*s))
            return;
        stretch = s - stretches.begin();
    }

    const auto& s = stretches[(size_t) stretch];
    const auto telling = way.ready->known[(size_t) stretch].tellingDb;
    const auto scanned = toDb (s.columns[(size_t) (h.column - s.firstColumn)].peak);
    if (scanned < telling && h.peakDb - gainDb < telling)
        return;

    differences[(size_t) nextDifference] = h.peakDb - scanned;
    nextDifference = (nextDifference + 1) % compareColumns;
    numDifferences = std::min (numDifferences + 1, compareColumns);

    // Their median is the gain; what is left of them on average, how unlike the two are.
    auto sorted = differences;
    const auto middle = sorted.begin() + numDifferences / 2;
    std::nth_element (sorted.begin(), middle, sorted.begin() + numDifferences);
    gainDb = *middle;
    if (numDifferences < fewestDifferences)
        return;
    auto unlike = 0.0f;
    for (int i = 0; i < numDifferences; ++i)
        unlike += std::min (std::abs (differences[(size_t) i] - gainDb), largestDifferenceDb);
    unlike /= (float) numDifferences;
    changed = changed ? unlike > sameBelowDb : unlike > changedAboveDb;
}

} // namespace halite::dsp::blocks
