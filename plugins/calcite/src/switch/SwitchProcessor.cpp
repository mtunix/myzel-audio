#include "switch/SwitchProcessor.h"

#include "common/plugin/SessionState.h"
#include "dsp/link/LinkId.h"
#include "dsp/link/Segment.h"
#include "dsp/link/TapEndpoint.h"
#include "ui/switch/SwitchEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <vector>

namespace calcite
{

namespace
{
    /** A session saved before a parameter existed gives it its default, not whatever this instance had. */
    void addMissingDefaults (juce::ValueTree& state, juce::AudioProcessor& processor)
    {
        for (auto* p : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (! state.getChildWithProperty ("id", ranged->getParameterID()).isValid())
                    state.appendChild (juce::ValueTree ("PARAM", { { "id", ranged->getParameterID() },
                                                                   { "value", ranged->convertFrom0to1 (ranged->getDefaultValue()) } }),
                                       nullptr);
    }

    /** Keeps the valid link IDs, each once, that no slot holds. */
    void repairUnplacedTaps (juce::ValueTree& state)
    {
        const auto saved = state.getProperty (params::unplacedTaps).toString();
        juce::StringArray kept;
        for (const auto& id : juce::StringArray::fromTokens (saved, " ", ""))
            if (link::isValidId (id) && std::none_of (std::begin (params::referenceIds), std::end (params::referenceIds),
                                                      [&] (const auto& slot) { return state.getProperty (slot).toString() == id; }))
                kept.addIfNotAlreadyThere (id);

        if (kept.isEmpty())
            state.removeProperty (params::unplacedTaps, nullptr);
        else if (const auto repaired = kept.joinIntoString (" "); repaired != saved)
            state.setProperty (params::unplacedTaps, repaired, nullptr);
    }

    bool isMonoOrStereo (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    }
}

SwitchProcessor::SwitchProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, params::stateTag, params::createLayout()),
      params (apvts)
{
    for (const auto& id : params::referenceIds)
        apvts.state.setProperty (id, juce::String(), nullptr);
    apvts.state.setProperty (params::anyTrack, false, nullptr);
    snapshot.onAdopted = [this] (bool) { followPlacement (apvts.state); };
    refreshLink();
    startTimerHz (4);
}

SwitchProcessor::~SwitchProcessor()
{
    stopTimer();
}

void SwitchProcessor::prepareToPlay (double newRate, int maximumBlockSize)
{
    sampleRate = newRate;
    const auto delay = anyTrackDelayFor (newRate, maximumBlockSize);
    anyTrackSamples.store (delay);
    engine.prepare (newRate, maximumBlockSize, getMainBusNumOutputChannels(), delay);
    applyPlacement();
}

int SwitchProcessor::anyTrackDelayFor (double rate, int maximumBlockSize)
{
    // At least a block: a Tap one block behind Switch has then written everything Switch reads.
    return std::max (maximumBlockSize, (int) std::ceil (anyTrackSeconds * rate));
}

void SwitchProcessor::setAnyTrack (bool on)
{
    const myzel::plugin::SessionSnapshot::Edit edit (&snapshot);
    snapshot.tree().setProperty (params::anyTrack, on, nullptr);
    anyTrack.store (on, std::memory_order_relaxed);
    applyPlacement();
}

void SwitchProcessor::followPlacement (const juce::ValueTree& state)
{
    anyTrack.store ((bool) state.getProperty (params::anyTrack, false), std::memory_order_relaxed);
    applyPlacement();
}

void SwitchProcessor::applyPlacement()
{
    const auto delay = isAnyTrack() ? anyTrackSamples.load() : 0;
    delaySamples.store (delay, std::memory_order_relaxed);
    if (getLatencySamples() != delay)
        setLatencySamples (delay);
}

juce::StringArray SwitchProcessor::getUnplacedTaps() const
{
    return juce::StringArray::fromTokens (apvts.state.getProperty (params::unplacedTaps).toString(), " ", "");
}

void SwitchProcessor::setUnplaced (const juce::String& linkId, bool unplaced)
{
    auto ids = getUnplacedTaps();
    if (ids.contains (linkId) == unplaced)
        return;

    if (unplaced)
        ids.add (linkId);
    else
        ids.removeString (linkId);

    // Absent while empty, so a session without one keeps the bytes it always had.
    if (ids.isEmpty())
        snapshot.tree().removeProperty (params::unplacedTaps, nullptr);
    else
        snapshot.tree().setProperty (params::unplacedTaps, ids.joinIntoString (" "), nullptr);
}

void SwitchProcessor::forgetTemporaryIds (const std::vector<link::TapInfo>& taps)
{
    // A Tap has a random link ID from its constructor until its session is restored. Where the timer ran in
    // between, that ID took a slot it would hold for good: it goes once the same Tap has another ID.
    std::erase_if (newcomers, [&] (const Newcomer& n)
    {
        const auto live = std::find_if (taps.begin(), taps.end(), [&] (const auto& t) { return t.linkId == n.linkId; });
        if (live != taps.end())
            return live->hasPlayed;

        if (std::any_of (taps.begin(), taps.end(), [&] (const auto& t) { return t.slot == n.slot; }))
        {
            const juce::String id (link::formatLinkId (n.linkId));
            for (int k = 0; k < numReferences; ++k)
                if (getReferenceId (k) == id)
                    snapshot.tree().setProperty (params::referenceIds[k], juce::String(), nullptr);
            setUnplaced (id, false);
        }
        return true;
    });
}

void SwitchProcessor::refreshLink()
{
    const myzel::plugin::SessionSnapshot::Edit edit (&snapshot);
    const auto taps = link::listTaps();
    forgetTemporaryIds (taps);
    std::array<std::uint64_t, numReferences> held {};
    for (int k = 0; k < numReferences; ++k)
        held[(size_t) k] = link::parseLinkId (getReferenceId (k).toStdString()).value_or (0);

    // A slot keeps a Tap that is gone (a session reloading, its Taps not built yet): only an empty one fills,
    // and only with a Tap met for the first time, so a slot emptied by hand stays empty, in this session and saved.
    const auto unplaced = getUnplacedTaps();
    for (const auto& tap : taps)
    {
        const juce::String id (link::formatLinkId (tap.linkId));
        if (unplaced.contains (id) || std::find (held.begin(), held.end(), tap.linkId) != held.end())
            continue;
        if (std::none_of (newcomers.begin(), newcomers.end(), [&] (const auto& n) { return n.linkId == tap.linkId; }))
            newcomers.push_back ({ tap.linkId, tap.slot });

        const auto empty = std::find (held.begin(), held.end(), std::uint64_t { 0 });
        if (empty == held.end())
        {
            setUnplaced (id, true);
            continue;
        }
        *empty = tap.linkId;
        setReferenceId ((int) (empty - held.begin()), id);
    }

    for (int k = 0; k < numReferences; ++k)
    {
        const auto wanted = held[(size_t) k];
        const auto live = std::any_of (taps.begin(), taps.end(), [wanted] (const auto& t) { return t.linkId == wanted; });
        engine.choose (k, live ? wanted : 0);
        if (live && isAnyTrack())
            link::SwitchEndpoint::requestDelay (wanted, anyTrackSamples.load());
    }
}

int SwitchProcessor::getShownReferences() const
{
    auto shown = defaultShownReferences;
    for (int k = defaultShownReferences; k < numReferences; ++k)
        if (getReferenceId (k).isNotEmpty())
            shown = k + 1;
    return shown;
}

int SwitchProcessor::getSelectedReference() const noexcept
{
    return std::clamp ((int) std::lround (params.reference->load()), 0, numReferences - 1);
}

SwitchProcessor::Status SwitchProcessor::getStatus (int reference) const
{
    const auto& r = engine.readouts();
    const auto& ref = r.references[(size_t) reference];

    if (r.rendering.load())
        return Status::rendering;
    if (link::segment() == nullptr)
        return Status::unavailable;
    if (engine.chosenLinkId (reference) == 0)
        return Status::noTap;
    if (ref.rateMismatch.load())
        return Status::rateMismatch;

    const auto now = link::nowNs();
    const auto recent = [now] (std::int64_t ns) { return ns != 0 && now - ns < 1'000'000'000; };
    if (recent (ref.lastBehindNs.load()))
        return Status::tapLate;
    return recent (ref.lastFoundNs.load()) ? Status::linked : Status::noSignal;
}

switching::Settings SwitchProcessor::readSettings() noexcept
{
    switching::Settings s;
    s.listen = params.listen->load() >= 0.5f;
    s.reference = getSelectedReference();
    s.match = params.match->load() >= 0.5f;
    for (int k = 0; k < numReferences; ++k)
        s.trimDb[(size_t) k] = params.trims[k]->load();
    s.bypass = params.bypass->get();
    s.offline = isNonRealtime();
    s.delay = delaySamples.load (std::memory_order_relaxed);

    if (auto* host = getPlayHead())
        if (const auto info = host->getPosition(); info && info->getIsPlaying())
            if (const auto samples = info->getTimeInSamples())
                s.position = *samples;
    return s;
}

bool SwitchProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.inputBuses.size() == 1 && layouts.outputBuses.size() == 1
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet()
        && isMonoOrStereo (layouts.getMainOutputChannelSet());
}

void SwitchProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto channels = std::min (buffer.getNumChannels(), getMainBusNumOutputChannels());
    engine.process (buffer.getArrayOfWritePointers(), channels, buffer.getNumSamples(), readSettings());
}

juce::AudioProcessorEditor* SwitchProcessor::createEditor()
{
    return new SwitchEditor (*this);
}

juce::String SwitchProcessor::getReferenceId (int reference) const
{
    return apvts.state.getProperty (params::referenceIds[reference]).toString();
}

void SwitchProcessor::setReferenceId (int reference, const juce::String& linkId)
{
    const myzel::plugin::SessionSnapshot::Edit edit (&snapshot);
    const auto id = link::isValidId (linkId) ? linkId : juce::String();

    // Noted before it leaves its slot: a save in between has it in both places, which loads as before the change.
    if (const auto previous = getReferenceId (reference); previous.isNotEmpty() && previous != id)
        setUnplaced (previous, true);

    if (id.isNotEmpty())
        for (int k = 0; k < numReferences; ++k)
            if (k != reference && getReferenceId (k) == id)
                snapshot.tree().setProperty (params::referenceIds[k], juce::String(), nullptr);
    snapshot.tree().setProperty (params::referenceIds[reference], id, nullptr);
    setUnplaced (id, false);
}

// A host may save on any thread: from the published copy, never the live tree (dsp/NOTES.md, Saving on any thread).
void SwitchProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    myzel::plugin::sessionState::write (snapshot, stateVersion, destData);
}

void SwitchProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = myzel::plugin::sessionState::read (snapshot, data, sizeInBytes);

    if (! state.isValid())
        return;

    // Before the slots (0.3.0) there was one Tap and one Trim: they become Ref 1's.
    if (state.hasProperty (params::legacyReferenceId))
    {
        if (! state.hasProperty (params::referenceIds[0]))
            state.setProperty (params::referenceIds[0], state.getProperty (params::legacyReferenceId), nullptr);
        state.removeProperty (params::legacyReferenceId, nullptr);
    }
    if (auto trim = state.getChildWithProperty ("id", params::legacyTrim); trim.isValid())
    {
        if (! state.getChildWithProperty ("id", params::trims[0]).isValid())
            trim.setProperty ("id", params::trims[0], nullptr);
        else
            state.removeChild (trim, nullptr);
    }

    if (auto listen = state.getChildWithProperty ("id", params::listen); listen.isValid())
        listen.setProperty ("value", 0.0f, nullptr);
    addMissingDefaults (state, *this);

    for (const auto& id : params::referenceIds)
        if (! link::isValidId (state.getProperty (id).toString()))
            state.setProperty (id, juce::String(), nullptr);
    state.setProperty (params::anyTrack, state.getProperty (params::anyTrack).toString() == "1", nullptr);
    repairUnplacedTaps (state);

    // Off the message thread before the session is published: once it is, the message thread's own changes come after it.
    const auto onMessageThread = juce::MessageManager::existsAndIsCurrentThread();
    if (! onMessageThread)
        followPlacement (state);
    myzel::plugin::sessionState::restore (snapshot, state);
    if (onMessageThread)
        followPlacement (state);

    // Off the message thread the timer pairs it at its next tick: refreshLink edits the state tree.
    if (onMessageThread)
        refreshLink();
}

} // namespace calcite
