#include "dsp/play/Player.h"

#include "common/dsp/FloatCompare.h"
#include "dsp/analysis/Analysis.h"

#include <algorithm>
#include <cmath>

namespace spinel::play
{

using myzel::dsp::isExactly;

namespace
{
    constexpr double followSeconds = 0.005, planSeconds = 0.010;
    constexpr float quietDb = -55.0f;           // below this neither side says anything about the other

    // The level contour against the learned one, its overall gain taken out: over about 200 ms of singing.
    constexpr float mismatchRate = 0.03f, gainRate = 0.01f, largestMismatchDb = 20.0f;
    constexpr float changedAboveDb = 7.0f, sameBelowDb = 3.5f;
    constexpr double changedAheadSeconds = 0.10;
}

Player::~Player()
{
    delete incoming.load();
    delete outgoing.load();
    delete plan;
    delete previous;
}

void Player::prepare (double rate, int numChannels, int largestLatency, int latency)
{
    sampleRate = rate;
    std::int64_t size = 1;
    while (size < 2 * static_cast<std::int64_t> (largestLatency) + static_cast<std::int64_t> (0.1 * rate))
        size <<= 1;
    mask = size - 1;
    history.assign (static_cast<std::size_t> (numChannels), std::vector<float> (static_cast<std::size_t> (size), 0.0f));
    flagHop = std::max (1, static_cast<int> (rate / analysis::framesPerSecond));
    changedFlags.assign (static_cast<std::size_t> (size / flagHop + 2), 0);
    followStep = static_cast<float> (1.0 / (followSeconds * rate));
    planStep = static_cast<float> (1.0 / (planSeconds * rate));

    delete incoming.exchange (nullptr);
    delete outgoing.exchange (nullptr);
    delete previous;
    delete plan;
    previous = nullptr;
    plan = new LivePlan;
    plan->latency = latency;
    reset();
}

void Player::reset() noexcept
{
    for (auto& h : history)
        std::fill (h.begin(), h.end(), 0.0f);
    std::fill (changedFlags.begin(), changedFlags.end(), std::uint8_t { 0 });
    runs.fill ({});
    newestRun = 0;
    // Far enough in that a source before the start is still a valid place, holding silence.
    stream = mask + 1;
    runs[0] = { 0, stream, 0, false };
    planMix = 1.0f;
    followMix = previousFollowMix = 0.0f;
    stretch = nullptr;
    changed = false;
    changedNow.store (false);
    shiftNow.store (0);
}

void Player::publish (std::unique_ptr<LivePlan> next)
{
    collect();
    delete incoming.exchange (next.release(), std::memory_order_acq_rel);
}

void Player::startRun (std::int64_t song, bool playing) noexcept
{
    newestRun = (newestRun + 1) % static_cast<int> (runs.size());
    runs[static_cast<std::size_t> (newestRun)] = { stream, stream, song, playing };
}

const Player::Run* Player::runAt (std::int64_t at) const noexcept
{
    const auto count = static_cast<int> (runs.size());
    for (int i = 0; i < count; ++i)
    {
        const auto& r = runs[static_cast<std::size_t> ((newestRun - i + count) % count)];
        if (at >= r.streamStart && at < r.streamEnd)
            return &r;
    }
    return nullptr;
}

Player::Reading Player::readingAt (const LivePlan& p, std::int64_t input, std::size_t& hint) const noexcept
{
    Reading reading;
    const auto out = input - p.latency;
    const auto* run = runAt (out);
    if (run == nullptr || ! run->playing || p.splices.empty())
        return reading;

    // The last join that has begun by now.
    const auto song = run->song + (out - run->streamStart);
    const auto beginOf = [] (const edit::Splice& s) { return s.at - s.fade / 2; };
    const auto& s = p.splices;
    if (hint >= s.size() || beginOf (s[hint]) > song || (hint + 1 < s.size() && beginOf (s[hint + 1]) <= song))
    {
        const auto next = std::upper_bound (s.begin(), s.end(), song, [&] (std::int64_t t, const edit::Splice& x) { return t < beginOf (x); });
        hint = next == s.begin() ? 0 : static_cast<std::size_t> (next - s.begin()) - 1;
    }
    const auto& join = s[hint];
    reading.gains = edit::fadeAt (join, song);
    reading.before = out + join.before;
    reading.after = out + join.after;
    reading.shift = reading.gains.after > 0.0f ? join.after : join.before;

    const auto margin = static_cast<std::int64_t> (1.0f / followStep) + 1;
    const auto usable = [&] (std::int64_t from)
    {
        // The end of the newest run is not known yet; what it has is all played.
        const auto end = run == &runs[static_cast<std::size_t> (newestRun)] ? run->streamEnd : run->streamEnd - margin;
        return from >= run->streamStart && from < end;
    };
    reading.aligned = (isExactly (reading.gains.before, 0.0f) || usable (reading.before)) && (isExactly (reading.gains.after, 0.0f) || usable (reading.after));
    return reading;
}

bool Player::changedAt (std::int64_t at) const noexcept
{
    return changedFlags[static_cast<std::size_t> ((at / flagHop) % static_cast<std::int64_t> (changedFlags.size()))] != 0;
}

void Player::compareWithLearned (const float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position) noexcept
{
    const auto scale = 1.0f / static_cast<float> (std::max (1, numChannels));
    for (int i = 0; i < numSamples; ++i)
    {
        if (position)
        {
            const auto song = *position + i;
            if (stretch == nullptr || frame >= std::ssize (stretch->levels))
            {
                // Outside: is there a stretch here? Only looked for once a hop.
                if (stretch != nullptr || (stream + i) % flagHop == 0)
                {
                    stretch = nullptr;
                    for (const auto& s : plan->stretches)
                        if (song >= s.start && song < s.start + analysis::frameCentre (std::ssize (s.levels), sampleRate))
                            stretch = &s;
                    if (stretch != nullptr)
                    {
                        frame = static_cast<std::int64_t> (static_cast<double> (song - stretch->start) * analysis::framesPerSecond / sampleRate);
                        frameEnd = stretch->start + analysis::frameCentre (frame + 1, sampleRate);
                        energy = previousEnergy = 0.0;
                        energySamples = previousEnergySamples = 0;
                        gainKnown = false;
                        mismatch = 0.0f;
                        changed = false;
                    }
                }
            }
            if (stretch != nullptr)
            {
                auto x = 0.0f;
                for (int c = 0; c < numChannels; ++c)
                    x += channels[c][i];
                x *= scale;
                energy += static_cast<double> (x) * x;
                ++energySamples;

                if (song + 1 >= frameEnd)
                {
                    // Frame `frame` is centred where this hop began: its level spans the hop before and this one.
                    if (previousEnergySamples > flagHop / 2 && frame < std::ssize (stretch->levels))
                    {
                        const auto live = static_cast<float> (analysis::spliceLevelDb ((energy + previousEnergy) / (energySamples + previousEnergySamples)));
                        const auto learned = static_cast<float> (stretch->levels[static_cast<std::size_t> (frame)]) - 100.0f;
                        if (live > quietDb || learned > quietDb)
                        {
                            const auto d = live - learned;
                            if (! gainKnown)
                                gain = d;
                            gainKnown = true;
                            mismatch += mismatchRate * (std::min (largestMismatchDb, std::abs (d - gain)) - mismatch);
                            gain += gainRate * std::clamp (d - gain, -10.0f, 10.0f);
                            changed = changed ? mismatch > sameBelowDb : mismatch > changedAboveDb;
                        }
                    }
                    previousEnergy = energy;
                    previousEnergySamples = energySamples;
                    energy = 0.0;
                    energySamples = 0;
                    ++frame;
                    frameEnd = stretch->start + analysis::frameCentre (frame + 1, sampleRate);
                }
            }
        }
        else
        {
            stretch = nullptr;
            changed = false;
        }
        changedFlags[static_cast<std::size_t> (((stream + i) / flagHop) % static_cast<std::int64_t> (changedFlags.size()))] = changed ? 1 : 0;
    }
    if (position)
        changedNow.store (changed, std::memory_order_relaxed);
}

void Player::process (float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position, bool bypassed) noexcept
{
    numChannels = std::min (numChannels, static_cast<int> (history.size()));
    if (plan == nullptr || numChannels < 1)
        return;

    // One plan at a time fades in, and the one it replaces has to have been collected.
    if (previous == nullptr && outgoing.load (std::memory_order_acquire) == nullptr)
        if (auto* next = incoming.exchange (nullptr, std::memory_order_acq_rel))
        {
            previous = plan;
            previousHint = planHint;
            previousFollowMix = followMix;
            plan = next;
            planHint = 0;
            planMix = 0.0f;
            // The same stretch in the new plan, so a comparison under way goes on.
            const auto* old = stretch;
            stretch = nullptr;
            for (const auto& s : plan->stretches)
                if (old != nullptr && s.start == old->start && s.levels.size() == old->levels.size())
                    stretch = &s;
        }

    // A host that counts its position in seconds may be a sample out from block to block.
    auto& newest = runs[static_cast<std::size_t> (newestRun)];
    const auto expected = newest.song + (newest.streamEnd - newest.streamStart);
    if (position ? (! newest.playing || std::abs (*position - expected) > 2) : newest.playing)
    {
        startRun (position.value_or (0), position.has_value());
        stretch = nullptr;
    }
    compareWithLearned (channels, numChannels, numSamples, position);

    for (int done = 0; done < numSamples;)
    {
        // The history holds the whole latency and range beside any block this long.
        const auto n = std::min (numSamples - done, 1024);
        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < n; ++i)
                history[static_cast<std::size_t> (c)][static_cast<std::size_t> ((stream + i) & mask)] = channels[c][done + i];
        runs[static_cast<std::size_t> (newestRun)].streamEnd = stream + n;

        for (int i = 0; i < n; ++i)
        {
            const auto input = stream + i;
            const auto read = [&] (int c, std::int64_t at) { return history[static_cast<std::size_t> (c)][static_cast<std::size_t> (at & mask)]; };

            struct Way { const LivePlan* plan; Reading reading; float mix; };
            const auto follow = [&] (const LivePlan& p, std::size_t& hint, float& mix)
            {
                const auto r = readingAt (p, input, hint);
                const auto out = input - p.latency;
                const auto ahead = std::min (input, out + static_cast<std::int64_t> (changedAheadSeconds * sampleRate));
                const auto wanted = r.aligned && ! bypassed && ! changedAt (out) && ! changedAt (ahead);
                mix = wanted ? std::min (1.0f, mix + followStep) : std::max (0.0f, mix - followStep);
                return Way { &p, r, mix };
            };
            const auto valueOf = [&] (const Way& w, int c)
            {
                const auto plain = read (c, input - w.plan->latency);
                if (w.mix <= 0.0f)
                    return plain;
                const auto& r = w.reading;
                const auto shifted = isExactly (r.gains.after, 0.0f) ? read (c, r.before)
                                   : isExactly (r.gains.before, 0.0f) ? read (c, r.after)
                                                            : r.gains.before * read (c, r.before) + r.gains.after * read (c, r.after);
                return w.mix >= 1.0f ? shifted : w.mix * shifted + (1.0f - w.mix) * plain;
            };

            auto now = follow (*plan, planHint, followMix);
            // Without a join to follow there is nothing to read but the plain delay.
            if (now.reading.before == 0 && now.reading.after == 0)
                now.mix = followMix = 0.0f;

            if (previous == nullptr)
            {
                for (int c = 0; c < numChannels; ++c)
                    channels[c][done + i] = valueOf (now, c);
            }
            else
            {
                auto then = follow (*previous, previousHint, previousFollowMix);
                if (then.reading.before == 0 && then.reading.after == 0)
                    then.mix = previousFollowMix = 0.0f;
                for (int c = 0; c < numChannels; ++c)
                {
                    const auto a = valueOf (then, c), b = valueOf (now, c);
                    // The same sample both ways stays that sample.
                    channels[c][done + i] = isExactly (a, b) ? b : a + planMix * (b - a);
                }
                planMix += planStep;
                if (planMix >= 1.0f)
                {
                    outgoing.store (previous, std::memory_order_release);
                    previous = nullptr;
                    planMix = 1.0f;
                }
            }
            if (i == n - 1)
                shiftNow.store (now.mix > 0.5f ? now.reading.shift : 0, std::memory_order_relaxed);
        }
        stream += n;
        done += n;
    }
}

} // namespace spinel::play
