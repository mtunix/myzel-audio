#include "tap/TapProcessor.h"

#include "common/plugin/SessionState.h"
#include "dsp/link/LinkId.h"
#include "ui/tap/TapEditor.h"

namespace calcite
{

namespace
{
    bool isMonoOrStereo (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    }

    juce::String cleanName (const juce::String& name)
    {
        const auto trimmed = name.removeCharacters ("\r\n\t").trim().substring (0, tapState::maxNameLength).trim();
        return trimmed.isEmpty() ? juce::String (tapState::defaultName) : trimmed;
    }
}

TapProcessor::TapProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, tapState::stateTag, juce::AudioProcessorValueTreeState::ParameterLayout {})
{
    apvts.state.setProperty (tapState::name, tapState::defaultName, nullptr);
    apvts.state.setProperty (tapState::linkId, link::makeId(), nullptr);
    publishLinkId (apvts.state);
    endpoint.setName (tapState::defaultName);

    // A rename that a restore on another thread ran into lost to it.
    snapshot.onAdopted = [this] (bool) { endpoint.setName (getTapName().toStdString()); };
    startTimerHz (4);
}

TapProcessor::~TapProcessor()
{
    stopTimer();
}

// The output is silence, so whatever latency it reports is true.
void TapProcessor::refreshLatency()
{
    if (const auto wanted = endpoint.pollRequestedDelay(); wanted != getLatencySamples())
        setLatencySamples (wanted);
}

void TapProcessor::publishLinkId (juce::ValueTree state)
{
    // A clash means a second live Tap carries this ID (a duplicated track): this one takes a new one.
    while (! endpoint.setLinkId (*link::parseLinkId (state.getProperty (tapState::linkId).toString().toStdString())))
        state.setProperty (tapState::linkId, link::makeId(), nullptr);
}

void TapProcessor::prepareToPlay (double sampleRate, int)
{
    endpoint.prepare (sampleRate);
}

bool TapProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.inputBuses.size() == 1 && layouts.outputBuses.size() == 1
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet()
        && isMonoOrStereo (layouts.getMainOutputChannelSet());
}

void TapProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    std::optional<std::int64_t> position;
    if (auto* host = getPlayHead())
        if (const auto info = host->getPosition(); info && info->getIsPlaying())
            if (const auto samples = info->getTimeInSamples())
                position = *samples;

    const auto channels = std::min (buffer.getNumChannels(), getMainBusNumInputChannels());
    if (channels > 0)
    {
        endpoint.write (buffer.getArrayOfReadPointers(), channels, buffer.getNumSamples(), position);
        storeSendLevels (buffer, channels);
    }

    buffer.clear();
}

// The host's bypass would pass the reference into the mix and through the mastering chain. A
// bypassed Tap sends nothing either: Switch then says No signal.
void TapProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    buffer.clear();
}

void TapProcessor::storeSendLevels (const juce::AudioBuffer<float>& buffer, int channels) noexcept
{
    const auto n = buffer.getNumSamples();
    if (n <= 0)
        return;

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto* x = buffer.getReadPointer (std::min (ch, channels - 1));
        auto peak = 0.0f;
        auto sum = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            peak = std::max (peak, std::abs (x[i]));
            sum += x[i] * x[i];
        }

        // The editor takes the peak at its frame rate: keep the largest since then.
        auto held = peakHeld[ch].load (std::memory_order_relaxed);
        while (peak > held && ! peakHeld[ch].compare_exchange_weak (held, peak, std::memory_order_relaxed))
        {
        }
        lastMeanSquare[ch].store (sum / (float) n, std::memory_order_relaxed);
    }
}

TapProcessor::SendLevels TapProcessor::takeSendLevels() noexcept
{
    SendLevels levels;
    for (int ch = 0; ch < 2; ++ch)
    {
        levels.peak[ch] = peakHeld[ch].exchange (0.0f, std::memory_order_relaxed);
        levels.meanSquare[ch] = lastMeanSquare[ch].load (std::memory_order_relaxed);
    }
    return levels;
}

juce::AudioProcessorEditor* TapProcessor::createEditor()
{
    return new TapEditor (*this);
}

juce::String TapProcessor::getTapName() const
{
    return apvts.state.getProperty (tapState::name).toString();
}

void TapProcessor::setTapName (const juce::String& name)
{
    snapshot.tree().setProperty (tapState::name, cleanName (name), nullptr);
    endpoint.setName (getTapName().toStdString());
}

TapProcessor::LinkState TapProcessor::getLinkState() const noexcept
{
    if (! endpoint.isLinked())
        return LinkState::unavailable;
    return endpoint.isRead() ? LinkState::linked : LinkState::waiting;
}

juce::String TapProcessor::getLinkId() const
{
    return apvts.state.getProperty (tapState::linkId).toString();
}

// A host may save on any thread: from the published copy, never the live tree (dsp/NOTES.md, Saving on any thread).
void TapProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    myzel::plugin::sessionState::write (snapshot, stateVersion, destData);
}

void TapProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = myzel::plugin::sessionState::read (snapshot, data, sizeInBytes);

    if (! state.isValid())
        return;

    // A damaged or missing ID keeps this instance's own; a Switch then has to be pointed at it again.
    if (! link::isValidId (state.getProperty (tapState::linkId).toString()))
        state.setProperty (tapState::linkId, snapshot.copy().getProperty (tapState::linkId), nullptr);

    state.setProperty (tapState::name, cleanName (state.getProperty (tapState::name).toString()), nullptr);
    publishLinkId (state);

    // Before the session is published: once it is, the message thread may rename.
    endpoint.setName (state.getProperty (tapState::name).toString().toStdString());
    myzel::plugin::sessionState::restore (snapshot, state);
}

} // namespace calcite
