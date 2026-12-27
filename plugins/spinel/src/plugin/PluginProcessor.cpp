#include "plugin/PluginProcessor.h"

#include "common/plugin/SessionState.h"
#include "plugin/Parameters.h"

#include <cmath>
#include <utility>

namespace spinel
{

namespace
{
    juce::String cleanName (const juce::String& name)
    {
        return name.removeCharacters ("\r\n\t").trim().substring (0, stateTags::maxNameLength).trim();
    }

    bool isMonoOrStereo (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    }

    constexpr int swapPollMs = 30, handOverPollMs = 150, swapPatienceMs = 3000;
    constexpr int leadGoneMs = 2000;    // a lead that has not let go for this long, without moving, may be gone

    constexpr double latestSecond = 1.0e7;
    bool isTime (double t) { return t >= 0.0 && t < latestSecond; }

    /** What Learn put in the place of what was known. The processor outlives the history. */
    struct LearnAction final : juce::UndoableAction
    {
        LearnAction (SpinelProcessor& p, Engine::LearnStep s) : processor (p), step (std::move (s)) {}
        bool perform() override
        {
            // Learn has done it already.
            if (std::exchange (done, true))
                put (*step.after);
            return true;
        }
        bool undo() override
        {
            put (*step.before);
            return true;
        }
        void put (const learn::Learned& known)
        {
            processor.getEngine().setRegions (known.regions);
            processor.timingEdited();
        }
        SpinelProcessor& processor;
        Engine::LearnStep step;
        bool done = false;
    };
}

juce::ValueTree learnedToTree (const learn::Learned& learned)
{
    juce::ValueTree tree (stateTags::learned);
    for (const auto& r : learned.regions)
    {
        const auto bytes = learn::toBytes (r);
        juce::MemoryOutputStream packed;
        {
            juce::GZIPCompressorOutputStream zip (packed, 9);
            zip.write (bytes.data(), bytes.size());
        }
        tree.appendChild ({ stateTags::region, { { stateTags::data, juce::Base64::toBase64 (packed.getData(), packed.getDataSize()) } } }, nullptr);
    }
    for (const auto& [tag, points] : { std::pair (stateTags::point, &learned.edits.points), std::pair (stateTags::kept, &learned.edits.kept), std::pair (stateTags::removed, &learned.edits.removed) })
        for (const auto& p : *points)
            tree.appendChild ({ tag, { { stateTags::leadTime, p.lead }, { stateTags::dblTime, p.dbl } } }, nullptr);
    for (const auto& p : learned.edits.leftAlone)
        tree.appendChild ({ stateTags::alone, { { stateTags::from, p.from }, { stateTags::to, p.to } } }, nullptr);
    return tree;
}

learn::Learned learnedFromTree (const juce::ValueTree& tree)
{
    learn::Learned learned;
    for (const auto& child : tree)
    {
        if (child.hasType (stateTags::region))
        {
            juce::MemoryOutputStream packed;
            if (! juce::Base64::convertFromBase64 (packed, child[stateTags::data].toString()))
                continue;
            juce::MemoryInputStream in (packed.getData(), packed.getDataSize(), false);
            juce::GZIPDecompressorInputStream zip (in);
            juce::MemoryBlock bytes;
            // An hour's region is about 7 MB; a damaged one could claim to unpack to anything.
            zip.readIntoMemoryBlock (bytes, 16 * 1024 * 1024);
            if (auto region = learn::fromBytes (static_cast<const std::uint8_t*> (bytes.getData()), bytes.getSize()))
                learn::insertRegion (learned.regions, std::move (*region));
        }
        else if (child.hasType (stateTags::point) || child.hasType (stateTags::kept) || child.hasType (stateTags::removed))
        {
            const match::Point p { child[stateTags::leadTime], child[stateTags::dblTime] };
            auto& edits = learned.edits;
            if (isTime (p.lead) && isTime (p.dbl))
                (child.hasType (stateTags::point) ? edits.points : child.hasType (stateTags::kept) ? edits.kept : edits.removed).push_back (p);
        }
        else if (child.hasType (stateTags::alone))
        {
            const edit::Protected p { child[stateTags::from], child[stateTags::to] };
            if (isTime (p.from) && isTime (p.to) && p.to > p.from)
                learned.edits.leftAlone.push_back (p);
        }
    }
    return learned;
}

SpinelProcessor::SpinelProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, stateTags::root, params::createLayout())
{
    bypassValue = apvts.getRawParameterValue (params::bypass);
    apvts.addParameterListener (params::tightness, this);
    apvts.addParameterListener (params::range, this);
    apvts.addParameterListener (params::bypass, this);
    engine.onLearned = [this]
    {
        learnedChanged.store (true);
        triggerAsyncUpdate();
    };
    engine.onTightnessAsked = [this] (std::uint64_t request)
    {
        tightnessAsked.store (request);
        triggerAsyncUpdate();
    };

    // The first Spinel in the session leads, the next ones follow it (DECISIONS.md, 18).
    role.store (link::listLeads().empty() ? Role::lead : Role::dbl);
    apvts.state.setProperty (stateTags::role, role.load() == Role::lead ? "lead" : "double", nullptr);
    apvts.state.setProperty (stateTags::linkId, juce::String (link::formatLinkId (link::makeLinkId())), nullptr);
    applyRole();
}

SpinelProcessor::~SpinelProcessor()
{
    cancelSwap();       // or the lead would step down for nobody
    engine.setActive (false);
    cancelPendingUpdate();
    endLeadsGesture();
    apvts.removeParameterListener (params::tightness, this);
    apvts.removeParameterListener (params::range, this);
    apvts.removeParameterListener (params::bypass, this);
}

void SpinelProcessor::applyRole()
{
    const auto leads = role.load() == Role::lead;
    auto next = leads && leadEndpoint == nullptr ? std::make_unique<link::LeadEndpoint>() : nullptr;
    if (next != nullptr && getSampleRate() > 0.0)
        next->prepare (getSampleRate());
    {
        const juce::SpinLock::ScopedLockType lock (roleLock);
        if (leads != (leadEndpoint != nullptr))
            std::swap (leadEndpoint, next);
    }
    engine.setActive (! leads);
    if (leads)
    {
        tightnessAsked.store (0);       // it was for the double this no longer is
        publishLinkId();
        leadTimer.startTimer (handOverPollMs);
    }
    else
    {
        engine.setFollowed (getChosenLead());
        leadTimer.stopTimer();
    }
    publishBypass();
    publishName();
    updateLatency();
}

void SpinelProcessor::setRole (Role next)
{
    cancelSwap();
    if (next == role.load())
        return;
    role.store (next);
    apvts.state.setProperty (stateTags::role, next == Role::lead ? "lead" : "double", nullptr);
    applyRole();
}

void SpinelProcessor::publishBypass()
{
    const auto on = bypassValue->load() > 0.5f;
    engine.setBypassed (on);
    if (role.load() == Role::lead)
        link::setLeadBypassed (getLinkId(), on);
}

void SpinelProcessor::swapWithLead()
{
    if (role.load() == Role::lead || swap == Swap::asked)
        return;
    swapLead = engine.followedLead();
    swapWord = link::makeLinkId();
    if (! link::askToHandOver (swapLead, swapWord))
        return setRole (Role::lead);
    swap = Swap::asked;
    swapAsked = juce::Time::getMillisecondCounter();
    swapTimer.startTimer (swapPollMs);
}

void SpinelProcessor::continueSwap()
{
    if (link::LeadView (swapLead))
    {
        if (juce::Time::getMillisecondCounter() - swapAsked < static_cast<juce::uint32> (swapPatienceMs) || ! link::dropHandOver (swapLead, swapWord))
            return;
        // Its host is not running its messages, or it is an instance that hangs.
        swap = Swap::unanswered;
        return swapTimer.stopTimer();
    }
    swapTimer.stopTimer();
    swap = Swap::none;
    // Under the old lead's ID the doubles that chose it stay.
    apvts.state.setProperty (stateTags::linkId, juce::String (link::formatLinkId (swapLead)), nullptr);
    setRole (Role::lead);
    timingEdited();
}

void SpinelProcessor::cancelSwap()
{
    if (swap == Swap::asked)
        link::dropHandOver (swapLead, swapWord);
    swap = Swap::none;
    swapTimer.stopTimer();
}

void SpinelProcessor::handOver()
{
    const auto only = link::listLeads().size() == 1;
    const auto id = getLinkId();
    apvts.state.setProperty (stateTags::linkId, juce::String (link::formatLinkId (link::makeLinkId())), nullptr);
    setChosenLead (only ? 0 : id);
    setRole (Role::dbl);
    timingEdited();
}

void SpinelProcessor::publishLinkId()
{
    // A clash means another live lead carries this ID (a duplicated track): this one takes a new one.
    while (leadEndpoint != nullptr && ! leadEndpoint->setLinkId (getLinkId()))
        apvts.state.setProperty (stateTags::linkId, juce::String (link::formatLinkId (link::makeLinkId())), nullptr);
}

void SpinelProcessor::publishName()
{
    if (leadEndpoint != nullptr)
        leadEndpoint->setName (getDisplayName().toStdString());
    engine.setName (getDisplayName());
}

juce::String SpinelProcessor::getUserName() const { return apvts.state[stateTags::name].toString(); }

juce::String SpinelProcessor::getDisplayName() const
{
    if (const auto name = getUserName(); name.isNotEmpty())
        return name;
    return trackName.isNotEmpty() ? trackName : juce::String (role.load() == Role::lead ? "Lead" : "Double");
}

void SpinelProcessor::setUserName (const juce::String& name)
{
    apvts.state.setProperty (stateTags::name, cleanName (name), nullptr);
    publishName();
}

void SpinelProcessor::updateTrackProperties (const TrackProperties& properties)
{
    if (const auto name = cleanName (properties.name.value_or (juce::String())); name != trackName)
    {
        trackName = name;
        publishName();
    }
}

std::uint64_t SpinelProcessor::getLinkId() const { return link::parseLinkId (apvts.state[stateTags::linkId].toString().toStdString()); }
std::uint64_t SpinelProcessor::getChosenLead() const { return link::parseLinkId (apvts.state[stateTags::follows].toString().toStdString()); }

void SpinelProcessor::setChosenLead (std::uint64_t id)
{
    if (id == 0)
        apvts.state.removeProperty (stateTags::follows, nullptr);
    else
        apvts.state.setProperty (stateTags::follows, juce::String (link::formatLinkId (id)), nullptr);
    engine.setFollowed (id);
}

void SpinelProcessor::learnAll (bool start)
{
    if (leadEndpoint != nullptr)
        leadEndpoint->askToLearn (start);
}

void SpinelProcessor::askTightness (std::uint64_t doubleId, float percent, bool held)
{
    if (leadEndpoint != nullptr)
        leadEndpoint->askTightness (doubleId, percent, held);
}

void SpinelProcessor::obeyLead()
{
    const auto word = tightnessAsked.exchange (0);
    if (word == 0)
        return;
    const auto request = link::TightnessRequest::unpack (word);
    auto& parameter = *apvts.getParameter (params::tightness);
    if (role.load() == Role::dbl)
    {
        // The lead's gesture is one here too: one step in this double's history, one pass of a host's touch automation.
        if (! leadsGesture)
        {
            undo.beginNewTransaction ("Tightness");
            parameter.beginChangeGesture();
            leadsGesture = true;
        }
        parameter.setValueNotifyingHost (parameter.convertTo0to1 (request.percent));
        if (request.held)
            startTimer (leadGoneMs);
        else
            endLeadsGesture();
    }
    engine.answerTightness (word);
}

void SpinelProcessor::endLeadsGesture()
{
    stopTimer();
    if (std::exchange (leadsGesture, false))
        apvts.getParameter (params::tightness)->endChangeGesture();
}

bool SpinelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.inputBuses.size() == 1 && layouts.outputBuses.size() == 1
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet() && isMonoOrStereo (layouts.getMainOutputChannelSet());
}

void SpinelProcessor::prepareToPlay (double sampleRate, int)
{
    {
        const juce::SpinLock::ScopedLockType lock (roleLock);
        if (leadEndpoint != nullptr)
            leadEndpoint->prepare (sampleRate);
    }
    engine.setTightness (apvts.getRawParameterValue (params::tightness)->load());
    engine.setRange (juce::roundToInt (apvts.getRawParameterValue (params::range)->load()));
    engine.prepare (sampleRate, std::max (1, getTotalNumOutputChannels()));
    updateLatency();
}

double SpinelProcessor::getSongSeconds() const noexcept
{
    const auto at = songSeconds.load (std::memory_order_relaxed);
    // The host holds the other tracks back by the latency: that much earlier is what is heard.
    return at < 0.0 || getSampleRate() <= 0.0 ? -1.0 : std::max (0.0, at - getLatencySamples() / getSampleRate());
}

void SpinelProcessor::updateLatency()
{
    const auto rate = getSampleRate();
    const auto choice = juce::roundToInt (apvts.getRawParameterValue (params::range)->load());
    setLatencySamples (role.load() == Role::lead || rate <= 0.0 ? 0 : params::latencySamples (choice, rate));
}

void SpinelProcessor::parameterChanged (const juce::String& id, float value)
{
    if (id == params::tightness)
        engine.setTightness (value);
    else if (id == params::bypass)
    {
        engine.setBypassed (value > 0.5f);
        triggerAsyncUpdate();
    }
    else
    {
        engine.setRange (juce::roundToInt (value));
        triggerAsyncUpdate();
    }
}

void SpinelProcessor::handleAsyncUpdate()
{
    updateLatency();
    publishBypass();
    if (forgetUndo.exchange (false))
    {
        endLeadsGesture();
        undo.clearUndoHistory();
    }
    obeyLead();
    if (learnedChanged.exchange (false))
    {
        recordLearnStep();
        timingEdited();
    }
}

void SpinelProcessor::recordLearnStep()
{
    if (auto step = engine.takeLearnStep())
    {
        undo.beginNewTransaction ("Learn");
        undo.perform (new LearnAction (*this, std::move (*step)));
        undo.beginNewTransaction();
    }
}

void SpinelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process (buffer, bypassValue->load() > 0.5f);
}

void SpinelProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process (buffer, true);
}

void SpinelProcessor::process (juce::AudioBuffer<float>& buffer, bool bypassed)
{
    const juce::ScopedNoDenormals noDenormals;
    std::optional<std::int64_t> position;
    if (auto* host = getPlayHead())
        if (const auto info = host->getPosition(); info && info->getIsPlaying())
            if (const auto samples = info->getTimeInSamples())
                position = *samples;
    songSeconds.store (position ? static_cast<double> (*position) / getSampleRate() : -1.0, std::memory_order_relaxed);

    const auto channels = std::min (buffer.getNumChannels(), getTotalNumInputChannels());
    const auto samples = buffer.getNumSamples();
    if (channels < 1 || samples < 1)
        return;
    peak.store (buffer.getMagnitude (0, samples), std::memory_order_relaxed);

    const juce::SpinLock::ScopedTryLockType lock (roleLock);
    if (! lock.isLocked())
        return;
    if (leadEndpoint != nullptr)
    {
        // Here too, for hosts that automate it or bypass without the parameter.
        leadEndpoint->setBypassed (bypassed);
        if (position)
            leadEndpoint->write (buffer.getArrayOfReadPointers(), channels, samples, *position);
        return;
    }
    engine.process (buffer.getArrayOfWritePointers(), channels, samples, position, bypassed, isNonRealtime());
}

// A host may save on any thread: from the published copy and the engine's own, never the live tree.
void SpinelProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto live = snapshot.copyWithParameters();
    // One order whatever was set first, and nothing empty: the same session is the same bytes.
    juce::ValueTree state (live.getType());
    for (const auto& id : { stateTags::role, stateTags::name, stateTags::linkId, stateTags::follows })
        if (live[id].toString().isNotEmpty())
            state.setProperty (id, live[id], nullptr);
    for (const auto& child : live)
        state.appendChild (child.createCopy(), nullptr);
    state.appendChild (learnedToTree (*engine.learned()), nullptr);
    myzel::plugin::sessionState::write (state, stateVersion, destData);
}

void SpinelProcessor::setStateInformation (const void* data, int size)
{
    auto state = myzel::plugin::sessionState::read (apvts, data, size);
    if (! state.isValid())
        return;

    const auto learnedTree = state.getChildWithName (stateTags::learned);
    auto known = learnedFromTree (learnedTree);
    state.removeChild (learnedTree, nullptr);

    if (link::parseLinkId (state[stateTags::linkId].toString().toStdString()) == 0)
        state.setProperty (stateTags::linkId, juce::String (link::formatLinkId (link::makeLinkId())), nullptr);
    state.setProperty (stateTags::name, cleanName (state[stateTags::name].toString()), nullptr);
    myzel::plugin::sessionState::restore (apvts, state);

    // The session's Tightness stands, whatever the lead asked for just before.
    engine.dropRequest();
    if (const auto dropped = tightnessAsked.exchange (0); dropped != 0)
        engine.answerTightness (dropped);

    cancelSwap();
    role.store (state[stateTags::role].toString() == "lead" ? Role::lead : Role::dbl);
    applyRole();
    engine.setLearned (std::move (known));

    // The history belongs to the session before; UndoManager is the message thread's.
    forgetUndo.store (true);
    if (juce::MessageManager::existsAndIsCurrentThread())
        handleAsyncUpdate();
    else
        triggerAsyncUpdate();
}

} // namespace spinel
