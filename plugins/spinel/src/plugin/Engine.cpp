#include "plugin/Engine.h"

#include "common/link/SharedMemory.h"
#include "dsp/match/Matcher.h"
#include "plugin/Parameters.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace spinel
{

using learn::Status;
using myzel::link::nowNs;

namespace
{
    constexpr double longestTakeSeconds = 600.0, shortestTakeSeconds = 1.0;
    constexpr std::int64_t goneNs = 1'000'000'000;      // no block for this long: the host has stopped calling
    constexpr std::int64_t heldUpNs = goneNs / 4;       // a round this late: the worker, or the whole machine, was held up
    constexpr int leadAheadTicks = 8;                   // 2 s: no host renders the lead further ahead of its doubles
    constexpr float silentDb = -65.0f;

    float peakLevel (const std::vector<std::uint8_t>& levels)
    {
        return levels.empty() ? -100.0f : static_cast<float> (*std::max_element (levels.begin(), levels.end())) - 100.0f;
    }

    std::uint64_t packParts (const std::vector<edit::Protected>& parts)
    {
        return parts.empty() ? 0 : link::Parts { parts.front().from, parts.back().to, static_cast<int> (parts.size()) }.pack();
    }
}

Engine::Engine()
    : Thread ("Spinel")
{
}

Engine::~Engine()
{
    signalThreadShouldExit();
    notify();
    stopThread (20000);
}

void Engine::prepare (double rate, int numChannels)
{
    const std::scoped_lock lock (playerLock);
    const auto last = static_cast<int> (params::rangeSeconds.size()) - 1;
    player.prepare (rate, numChannels, params::latencySamples (last, rate), params::latencySamples (range.load(), rate));
    ringEpoch.store ((ringEpoch.load() + 1) % 0xffff + 1);
    runs.open.store (false);
    sampleRate.store (rate);
    changePlan();
}

void Engine::changePlan() noexcept
{
    planWanted.fetch_add (1);
    notify();
}

void Engine::setTightness (float percent) noexcept
{
    if (! juce::exactlyEqual (tightness.exchange (percent), percent))
        changePlan();
}

void Engine::setRange (int choice) noexcept
{
    if (range.exchange (choice) != choice)
        changePlan();
}

void Engine::setActive (bool active)
{
    if (active == isThreadRunning())
        return;
    if (active)
    {
        answered.store (0);
        endpoint = std::make_unique<link::DoubleEndpoint>();
        // A lead that was a double before still knows its timing.
        doing.store (learned()->regions.empty() ? Status::notLearned : Status::learned);
        startThread (juce::Thread::Priority::low);
        return;
    }
    signalThreadShouldExit();
    notify();
    stopThread (20000);
    endpoint.reset();
    take.reset();
    leadPlace.store (nullptr);
    hearingFlags.store (0);
    doing.store (Status::notLearned);
}

void Engine::setName (const juce::String& name)
{
    if (endpoint != nullptr)
        endpoint->setName (name.toStdString());
}

void Engine::setFollowed (std::uint64_t leadId)
{
    followed.store (leadId);
    notify();
}

void Engine::learn (bool start)
{
    request.store (start ? Request::start : Request::stop);
    notify();
}

Status Engine::status() const noexcept
{
    const auto now = doing.load();
    if (learn::isLearning (now) || (now != Status::notLearned && now != Status::learned))
        return now;
    if (resolvedLead.load() == 0 && now == Status::notLearned)
        return Status::noLead;
    if (now != Status::learned)
        return now;
    return player.hasChanged() || dblChanged.load() ? Status::changed : leadChanged.load() ? Status::leadChanged : now;
}

std::shared_ptr<const learn::Learned> Engine::learned() const
{
    const std::scoped_lock lock (modelLock);
    return model;
}

std::shared_ptr<const Engine::Hearing> Engine::hearing() const
{
    const std::scoped_lock lock (modelLock);
    return doing.load() == Status::listening || doing.load() == Status::working ? shownHearing : nullptr;
}

std::shared_ptr<const Engine::Playing> Engine::playing() const
{
    const std::scoped_lock lock (modelLock);
    return shownPlan;
}

void Engine::replaceModel (std::shared_ptr<const learn::Learned> next)
{
    // Under modelLock.
    toCheck.store (learn::numToCheck (*next));
    std::vector<edit::Protected> parts;
    for (const auto& r : next->regions)
    {
        // Learned one after the other is one part to the user.
        if (! parts.empty() && r.startSeconds() - parts.back().to < 1.0)
            parts.back().to = r.endSeconds();
        else
            parts.push_back ({ r.startSeconds(), r.endSeconds() });
    }
    learnedParts.store (packParts (parts));
    if (! learn::isLearning (doing.load()))
        doing.store (next->regions.empty() ? Status::notLearned : Status::learned);
    model = std::move (next);
}

void Engine::setLearned (learn::Learned next)
{
    {
        const std::scoped_lock lock (modelLock);
        learnStep.reset();
        next.session = model->session + 1;
        replaceModel (std::make_shared<const learn::Learned> (std::move (next)));
    }
    changePlan();
}

bool Engine::setEdits (learn::Edits edits, std::optional<std::uint32_t> session)
{
    {
        const std::scoped_lock lock (modelLock);
        if (session && *session != model->session)
            return false;
        auto next = std::make_shared<learn::Learned> (*model);
        next->edits = std::move (edits);
        toCheck.store (learn::numToCheck (*next));
        model = std::move (next);
    }
    changePlan();
    return true;
}

bool Engine::setRegions (std::vector<learn::Region> regions, std::optional<std::uint32_t> session)
{
    {
        const std::scoped_lock lock (modelLock);
        if (session && *session != model->session)
            return false;
        auto next = std::make_shared<learn::Learned>();
        next->regions = std::move (regions);
        next->edits = model->edits;
        next->session = model->session;
        replaceModel (std::move (next));
    }
    changePlan();
    return true;
}

std::optional<Engine::LearnStep> Engine::takeLearnStep()
{
    const std::scoped_lock lock (modelLock);
    return std::exchange (learnStep, std::nullopt);
}

std::shared_ptr<const Engine::Changes> Engine::changes() const
{
    const std::scoped_lock lock (modelLock);
    return shownChanges;
}

bool Engine::waitForPlan (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounterHiRes() + milliseconds;
    while (planMade.load() != planWanted.load())
    {
        if (juce::Time::getMillisecondCounterHiRes() > end)
            return false;
        planReady.wait (5);
    }
    return true;
}

void Engine::process (float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position, bool bypassed, bool offline) noexcept
{
    // A render must not depend on how fast the worker is.
    if (offline && planMade.load() != planWanted.load() && isThreadRunning())
        waitForPlan (30000);

    record (channels, numChannels, numSamples, position);
    player.process (channels, numChannels, numSamples, position, bypassed || isBypassedByLead());
}

void Engine::record (const float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position) noexcept
{
    if (! position)
    {
        runs.open.store (false, std::memory_order_release);
        return;
    }

    auto index = runs.newest.load (std::memory_order_relaxed);
    if (! runs.open.load (std::memory_order_relaxed) || std::abs (*position - expected) > 2)
    {
        ++index;
        expected = *position;
        auto& entry = runs.entries[index % runs.entries.size()];
        entry.start.store (expected, std::memory_order_relaxed);
        entry.end.store (expected, std::memory_order_relaxed);
        runs.newest.store (index, std::memory_order_release);
        runs.open.store (true, std::memory_order_release);
    }

    const auto epoch = ringEpoch.load (std::memory_order_relaxed);
    const auto scale = 1.0f / static_cast<float> (std::max (1, numChannels));
    const auto now = nowNs();
    for (int i = 0; i < numSamples; ++i)
    {
        auto sum = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            sum += channels[c][i];
        ring->write (epoch, link::Ring::tickFor (now), expected + i, sum * scale);
    }
    expected += numSamples;
    runs.entries[index % runs.entries.size()].end.store (expected, std::memory_order_release);
    runs.lastWriteNs.store (now, std::memory_order_release);
}

/** Lead audio older than this at a position is from an earlier pass, and the lead may have changed since. */
std::optional<link::Ring::Tick> Engine::leadNotBefore (std::int64_t position) const noexcept
{
    const auto played = ring->writtenAt (ringEpoch.load(), position);
    return played ? std::optional (static_cast<link::Ring::Tick> (*played - leadAheadTicks)) : std::nullopt;
}

void Engine::run()
{
    while (! threadShouldExit())
    {
        {
            const std::scoped_lock lock (playerLock);
            player.collect();
        }
        followLead();
        takeRequest();
        listen();
        watch();
        if (planMade.load() != planWanted.load())
            makePlan();
        publish (status());
        if (planMade.load() == planWanted.load())
            wait (take != nullptr ? 20 : 60);
    }
}

bool Engine::isBypassedByLead() const noexcept
{
    const auto* place = leadPlace.load (std::memory_order_acquire);
    return place != nullptr && place->bypassed.load (std::memory_order_relaxed) != 0 && place->linkId.load (std::memory_order_relaxed) == resolvedLead.load (std::memory_order_relaxed);
}

void Engine::followLead()
{
    const auto leads = link::listLeads();
    auto id = followed.load();
    if (id == 0)
    {
        // The only lead, or the only one in this host.
        const auto here = std::count_if (leads.begin(), leads.end(), [] (const auto& l) { return l.sameProcess; });
        for (const auto& l : leads)
            if (leads.size() == 1 || (here == 1 && l.sameProcess))
                id = l.linkId;
    }
    else if (std::none_of (leads.begin(), leads.end(), [id] (const auto& l) { return l.linkId == id; }))
        id = 0;
    resolvedLead.store (id);

    const link::LeadView lead (id);
    leadPlace.store (lead.place());
    const auto count = lead.learnCount();
    if (id != countedLead)
    {
        countedLead = id;
        learnCount = count;
    }
    else if (count != learnCount)
    {
        learnCount = count;
        request.store (lead.learnWanted() ? Request::start : Request::stop);
    }
}

void Engine::takeRequest()
{
    const std::scoped_lock lock (requestLock);
    const auto asked = endpoint->takeRequest();
    if (asked == 0)
        return;
    if (onTightnessAsked != nullptr && endpoint->isAddressed (asked, resolvedLead.load()))
        onTightnessAsked (asked);
    else
        answered.store (asked);
}

void Engine::dropRequest()
{
    const std::scoped_lock lock (requestLock);
    if (endpoint == nullptr)
        return;
    if (const auto asked = endpoint->takeRequest(); asked != 0)
        answerTightness (asked);
}

void Engine::answerTightness (std::uint64_t asked) noexcept
{
    answered.store (asked);
    notify();
}

void Engine::publish (Status now) noexcept
{
    // In this order: a lead that reads an answer reads a Tightness at least as new.
    const auto dealtWith = answered.load();
    link::DoubleState state { resolvedLead.load(), static_cast<std::uint32_t> (now), tightness.load(), toCheck.load(), dealtWith };
    state.flags = (now == Status::listening ? hearingFlags.load() : 0u) | (ownBypass.load() || isBypassedByLead() ? link::playsAsRecorded : 0u);
    state.learned = learnedParts.load();
    state.changed = now == Status::changed || now == Status::leadChanged ? changedParts.load() : 0;
    endpoint->publish (state);
}

void Engine::listen()
{
    const auto endTake = [&]
    {
        if (! take->ended)
        {
            take->ended = true;
            take->endedNs = nowNs();
        }
    };

    switch (request.exchange (Request::none))
    {
        case Request::start:
            take.reset();
            heard.store (0.0);
            hearingFlags.store (0);
            hearingNs = 0;
            {
                const std::scoped_lock lock (modelLock);
                shownHearing.reset();
            }
            armedRun = runs.newest.load (std::memory_order_acquire);
            armedOpen = runs.open.load (std::memory_order_acquire) && nowNs() - runs.lastWriteNs.load() < goneNs;
            doing.store (Status::armed);
            break;
        case Request::stop:
            if (take != nullptr)
                endTake();
            else if (doing.load() == Status::armed)
                doing.store (learned()->regions.empty() ? Status::notLearned : Status::learned);
            break;
        case Request::none:
            break;
    }

    if (doing.load() == Status::armed)
    {
        const auto newest = runs.newest.load (std::memory_order_acquire);
        const auto& entry = runs.entries[newest % runs.entries.size()];
        const auto rate = sampleRate.load();
        if (rate <= 0.0 || (newest == armedRun && ! armedOpen))
            return;
        // Pressed while the song played: from here on, not from what the ring still holds.
        const auto from = newest == armedRun ? entry.end.load (std::memory_order_acquire) : entry.start.load (std::memory_order_acquire);
        take = std::make_unique<Take> (rate, from, newest);
        take->begunNs = take->roundNs = nowNs();
        doing.store (Status::listening);
    }
    if (take == nullptr)
        return;

    const auto newest = runs.newest.load (std::memory_order_acquire);
    const auto open = runs.open.load (std::memory_order_acquire);
    const auto now = nowNs();
    // The time it was held up itself says nothing about the host: both get their second from here on.
    if (now - take->roundNs > heldUpNs)
        take->waitingFromNs = now;
    take->roundNs = now;
    const auto end = runs.entries[take->run % runs.entries.size()].end.load (std::memory_order_acquire);
    const auto epoch = ringEpoch.load();
    std::array<float, 2048> block;

    // The double's audio up to where its run has got; whatever the ring no longer has is silence.
    if (! take->ended && newest - take->run < runs.entries.size())
        while (take->dblNext < end)
        {
            const auto n = static_cast<int> (std::min<std::int64_t> (static_cast<std::int64_t> (block.size()), end - take->dblNext));
            for (int i = 0; i < n; ++i)
                if (! ring->read (epoch, take->dblNext + i, block[static_cast<std::size_t> (i)]))
                    block[static_cast<std::size_t> (i)] = 0.0f;
            take->dbl.push (block.data(), n);
            take->dblNext += n;
        }
    if (newest != take->run || ! open || now - std::max (runs.lastWriteNs.load(), take->waitingFromNs) > goneNs
        || static_cast<double> (take->dblNext - take->start) > longestTakeSeconds * take->sampleRate)
        endTake();

    // The lead's, which another thread of the host may render a good deal earlier or later.
    const link::LeadView lead (resolvedLead.load());
    const auto usable = lead && std::abs (lead.sampleRate() - take->sampleRate) < 0.5;
    while (take->leadNext < take->dblNext)
    {
        const auto n = static_cast<int> (std::min<std::int64_t> (static_cast<std::int64_t> (block.size()), take->dblNext - take->leadNext));
        const auto fresh = leadNotBefore (take->leadNext);
        const auto got = usable ? lead.read (take->leadNext, block.data(), n, fresh) : 0;
        if (got > 0)
        {
            take->lead.push (block.data(), got);
            take->leadNext += got;
            continue;
        }
        // Not there. It may still come, unless it has already been played past, or time is up.
        const auto patience = take->ended ? now - take->endedNs < 3 * goneNs / 2 : take->dblNext - take->leadNext < link::ringFrames * 3 / 4;
        // A lead rendered after its doubles has yet to begin.
        const auto playing = usable && now - std::max ({ lead.lastWriteNs(), take->begunNs, take->waitingFromNs }) < goneNs;
        if (patience && playing && ! lead.has (take->leadNext + n, fresh))
            break;
        block.fill (0.0f);
        take->lead.push (block.data(), n);
        take->leadNext += n;
        take->leadMissing += n;
    }
    heard.store (static_cast<double> (take->dblNext - take->start) / take->sampleRate);

    if (now - hearingNs > 100'000'000)
    {
        hearingNs = now;
        auto h = std::make_shared<Hearing>();
        h->start = static_cast<double> (take->start) / take->sampleRate;
        h->lead = take->lead.levels();
        h->dbl = take->dbl.levels();
        h->leadSilent = heard.load() > 3.0 && peakLevel (h->lead) < silentDb;
        h->doubleSilent = heard.load() > 3.0 && peakLevel (h->dbl) < silentDb;
        hearingFlags.store ((h->leadSilent ? link::hearsNoLead : 0u) | (h->doubleSilent ? link::hearsNoDouble : 0u));
        const std::scoped_lock lock (modelLock);
        shownHearing = std::move (h);
    }

    if (take->ended && take->leadNext >= take->dblNext)
        finishTake();
}

void Engine::finishTake()
{
    doing.store (Status::working);
    publish (Status::working);
    const auto done = std::move (take);
    done->lead.finish();
    done->dbl.finish();

    const auto leadLevels = done->lead.levels(), dblLevels = done->dbl.levels();
    if (static_cast<double> (done->dbl.numSamples()) < shortestTakeSeconds * done->sampleRate)
        return doing.store (Status::tooShort);
    if (peakLevel (leadLevels) < silentDb || done->leadMissing * 2 > done->lead.numSamples())
        return doing.store (Status::leadSilent);
    if (peakLevel (dblLevels) < silentDb)
        return doing.store (Status::doubleSilent);

    learn::Region region;
    region.sampleRate = done->sampleRate;
    region.start = done->start;
    region.frames = done->dbl.spliceFrames();
    region.leadLevels = leadLevels;
    region.leadLevels.resize (region.frames.size(), 0);
    auto match = match::matchTakes (done->lead, done->dbl, { params::rangeSeconds[static_cast<std::size_t> (range.load())], {} });
    region.points = std::move (match.points);
    region.room = std::move (match.room);
    region.room.resize (region.frames.size());

    {
        const std::scoped_lock lock (modelLock);
        auto next = std::make_shared<learn::Learned> (*model);
        learn::insertRegion (next->regions, std::move (region));
        doing.store (Status::learned);
        // Two in a row before the message thread looked: one step back to what was there before both.
        learnStep = LearnStep { learnStep ? learnStep->before : model, next };
        replaceModel (std::move (next));
    }
    changePlan();
    if (onLearned)
        onLearned();
}

void Engine::forgetWatched()
{
    std::vector<learn::Watch::Stretch> dbl, lead;
    for (const auto& r : watched->regions)
    {
        dbl.push_back ({ r.startSeconds(), {} });
        for (const auto& f : r.frames)
            dbl.back().levels.push_back (f.level);
        lead.push_back ({ r.startSeconds(), r.leadLevels });
    }
    dblWatch.setLearned (std::move (dbl));
    leadWatch.setLearned (std::move (lead));
}

/** Both tracks against what was learned (src/dsp/learn/NOTES.md, Watching). For the windows only: nothing plays differently for it. */
void Engine::watch()
{
    if (const auto now = learned(); now != watched)
    {
        const auto same = watched != nullptr && std::equal (now->regions.begin(), now->regions.end(), watched->regions.begin(), watched->regions.end(), [] (const auto& a, const auto& b)
        {
            return a.start == b.start && a.frames.size() == b.frames.size() && a.leadLevels == b.leadLevels
                && std::equal (a.frames.begin(), a.frames.end(), b.frames.begin(), [] (const auto& f, const auto& g) { return f.level == g.level; });
        });
        watched = now;
        if (! same)
            forgetWatched();
    }

    const auto rate = sampleRate.load();
    if (rate > 0.0 && ! watched->regions.empty())
    {
        const auto newest = runs.newest.load (std::memory_order_acquire);
        if (newest != watchedRun)
        {
            dblWatch.endRun();
            leadWatch.endRun();
            watchedRun = newest;
            dblWatchedTo = leadWatchedTo = runs.entries[newest % runs.entries.size()].start.load (std::memory_order_acquire);
        }
        const auto end = runs.entries[newest % runs.entries.size()].end.load (std::memory_order_acquire);
        std::array<float, 2048> block;

        // What the ring has already lost (a render faster than real time) is not judged.
        const auto oldest = end - link::ringFrames * 7 / 8;
        dblWatchedTo = std::max (dblWatchedTo, oldest);
        leadWatchedTo = std::max (leadWatchedTo, oldest);
        const auto epoch = ringEpoch.load();
        while (dblWatchedTo < end)
        {
            const auto n = static_cast<int> (std::min<std::int64_t> (static_cast<std::int64_t> (block.size()), end - dblWatchedTo));
            int got = 0;
            while (got < n && ring->read (epoch, dblWatchedTo + got, block[static_cast<std::size_t> (got)]))
                ++got;
            dblWatch.hear (rate, dblWatchedTo, block.data(), got);
            dblWatchedTo += got;
            if (got < n)
                dblWatchedTo += 1;
        }

        const link::LeadView lead (resolvedLead.load());
        if (lead && std::abs (lead.sampleRate() - rate) < 0.5)
            while (leadWatchedTo < end)
            {
                const auto n = static_cast<int> (std::min<std::int64_t> (static_cast<std::int64_t> (block.size()), end - leadWatchedTo));
                const auto fresh = leadNotBefore (leadWatchedTo);
                const auto got = lead.read (leadWatchedTo, block.data(), n, fresh);
                leadWatch.hear (rate, leadWatchedTo, block.data(), got);
                leadWatchedTo += got;
                if (got == n)
                    continue;
                // Rendered later than this track, or not at all: it waits until the ring moves on.
                if (! lead.has (leadWatchedTo + n, fresh))
                    break;
                leadWatchedTo += n;
            }

        // Stopped: what was heard last is all there will be.
        if (! runs.open.load (std::memory_order_acquire) || nowNs() - runs.lastWriteNs.load() > goneNs)
        {
            dblWatch.endRun();
            leadWatch.endRun();
        }
    }

    const auto differs = [] (const auto& a, const auto& b)
    {
        return ! std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (const auto& p, const auto& q) { return juce::exactlyEqual (p.from, q.from) && juce::exactlyEqual (p.to, q.to); });
    };
    if (const auto shown = changes(); differs (shown->dbl, dblWatch.changed()) || differs (shown->lead, leadWatch.changed()))
    {
        auto next = std::make_shared<Changes> (Changes { dblWatch.changed(), leadWatch.changed() });
        changedParts.store (packParts (next->dbl.empty() ? next->lead : next->dbl));
        dblChanged.store (! next->dbl.empty());
        leadChanged.store (! next->lead.empty());
        const std::scoped_lock lock (modelLock);
        shownChanges = std::move (next);
    }
}

void Engine::makePlan()
{
    const auto wanted = planWanted.load();
    const auto rate = sampleRate.load();
    if (rate > 0.0)
    {
        const auto known = learned();
        const auto choice = range.load();
        auto next = std::make_unique<play::LivePlan>();
        next->latency = params::latencySamples (choice, rate);

        edit::PlanOptions options;
        options.tightness = static_cast<double> (tightness.load()) / 100.0;
        options.range = params::rangeSeconds[static_cast<std::size_t> (choice)];
        for (const auto& saved : known->regions)
        {
            const auto region = learn::atSampleRate (saved, rate);
            std::vector<edit::Protected> alone;
            for (const auto& p : known->edits.leftAlone)
                if (p.to > region.startSeconds() && p.from < region.endSeconds())
                    alone.push_back ({ p.from - region.startSeconds(), p.to - region.startSeconds() });
            for (auto join : edit::makePlan (learn::pointsWithEdits (region, known->edits), learn::roomWithEdits (region, known->edits), region.frames, alone, rate, options))
            {
                join.at += region.start;
                next->splices.push_back (join);
            }
            auto& stretch = next->stretches.emplace_back();
            stretch.start = region.start;
            for (const auto& f : region.frames)
                stretch.levels.push_back (f.level);
        }

        auto shown = std::make_shared<Playing> (Playing { next->splices, rate });
        const std::scoped_lock lock (playerLock);
        if (std::abs (sampleRate.load() - rate) < 0.5)
        {
            player.publish (std::move (next));
            const std::scoped_lock forShow (modelLock);
            shownPlan = std::move (shown);
        }
    }
    planMade.store (wanted);
    planReady.signal();
}

} // namespace spinel
