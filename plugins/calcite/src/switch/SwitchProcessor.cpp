#include "switch/SwitchProcessor.h"

#include "common/plugin/SessionState.h"
#include "dsp/link/LinkId.h"
#include "dsp/link/Segment.h"
#include "dsp/link/TapEndpoint.h"
#include "ui/switch/SwitchEditor.h"

#include <cmath>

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
    apvts.state.setProperty (params::referenceId, juce::String(), nullptr);
    apvts.state.setProperty (params::anyTrack, false, nullptr);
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
    anyTrackSamples = anyTrackDelayFor (newRate, maximumBlockSize);
    engine.prepare (newRate, maximumBlockSize, getMainBusNumOutputChannels(), anyTrackSamples);
    applyPlacement();
}

int SwitchProcessor::anyTrackDelayFor (double rate, int maximumBlockSize)
{
    // At least a block: a Tap one block behind Switch has then written everything Switch reads.
    return std::max (maximumBlockSize, (int) std::ceil (anyTrackSeconds * rate));
}

bool SwitchProcessor::isAnyTrack() const
{
    return (bool) apvts.state.getProperty (params::anyTrack, false);
}

void SwitchProcessor::setAnyTrack (bool on)
{
    apvts.state.setProperty (params::anyTrack, on, nullptr);
    applyPlacement();
}

void SwitchProcessor::applyPlacement()
{
    const auto delay = isAnyTrack() ? anyTrackSamples : 0;
    delaySamples.store (delay, std::memory_order_relaxed);
    if (getLatencySamples() != delay)
        setLatencySamples (delay);
}

void SwitchProcessor::refreshLink()
{
    const auto taps = link::listTaps();
    auto chosen = getReferenceId();

    if (chosen.isEmpty() && taps.size() == 1)
    {
        chosen = link::formatLinkId (taps.front().linkId);
        setReferenceId (chosen);
    }

    const auto wanted = link::parseLinkId (chosen.toStdString()).value_or (0);
    const auto live = std::any_of (taps.begin(), taps.end(), [wanted] (const auto& t) { return t.linkId == wanted; });
    engine.choose (live ? wanted : 0);
}

SwitchProcessor::Status SwitchProcessor::getStatus() const
{
    const auto& r = engine.readouts();

    if (r.rendering.load())
        return Status::rendering;
    if (link::segment() == nullptr)
        return Status::unavailable;
    if (engine.chosenLinkId() == 0)
        return Status::noTap;
    if (r.rateMismatch.load())
        return Status::rateMismatch;

    const auto now = link::nowNs();
    const auto recent = [now] (std::int64_t ns) { return ns != 0 && now - ns < 1'000'000'000; };
    if (recent (r.lastBehindNs.load()))
        return Status::tapLate;
    return recent (r.lastFoundNs.load()) ? Status::linked : Status::noSignal;
}

switching::Settings SwitchProcessor::readSettings() noexcept
{
    switching::Settings s;
    s.listen = params.listen->load() >= 0.5f;
    s.match = params.match->load() >= 0.5f;
    s.trimDb = params.trim->load();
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

juce::String SwitchProcessor::getReferenceId() const
{
    return apvts.state.getProperty (params::referenceId).toString();
}

void SwitchProcessor::setReferenceId (const juce::String& linkId)
{
    apvts.state.setProperty (params::referenceId, link::isValidId (linkId) ? linkId : juce::String(), nullptr);
}

void SwitchProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    myzel::plugin::sessionState::write (apvts, stateVersion, destData);
}

void SwitchProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = myzel::plugin::sessionState::read (apvts, data, sizeInBytes);

    if (! state.isValid())
        return;

    // Future: migrate older state versions here, based on state[sessionState::versionId].
    if (auto listen = state.getChildWithProperty ("id", params::listen); listen.isValid())
        listen.setProperty ("value", 0.0f, nullptr);
    addMissingDefaults (state, *this);

    if (! link::isValidId (state.getProperty (params::referenceId).toString()))
        state.setProperty (params::referenceId, juce::String(), nullptr);
    state.setProperty (params::anyTrack, state.getProperty (params::anyTrack).toString() == "1", nullptr);

    myzel::plugin::sessionState::restore (apvts, state);
    applyPlacement();

    // Off the message thread the timer pairs it at its next tick: refreshLink edits the state tree.
    if (juce::MessageManager::existsAndIsCurrentThread())
        refreshLink();
}

} // namespace calcite
