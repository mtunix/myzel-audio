#include "tap/TapProcessor.h"

#include "common/plugin/SessionState.h"
#include "dsp/link/LinkId.h"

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
    publishLinkId();
    endpoint.setName (tapState::defaultName);
}

void TapProcessor::publishLinkId()
{
    // A clash means a second live Tap carries this ID (a duplicated track): this one takes a new one.
    while (! endpoint.setLinkId (*link::parseLinkId (getLinkId().toStdString())))
        apvts.state.setProperty (tapState::linkId, link::makeId(), nullptr);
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
        endpoint.write (buffer.getArrayOfReadPointers(), channels, buffer.getNumSamples(), position);

    buffer.clear();
}

// The host's bypass would pass the reference into the mix and through the mastering chain. A
// bypassed Tap sends nothing either: Switch then says No signal.
void TapProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    buffer.clear();
}

juce::AudioProcessorEditor* TapProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

juce::String TapProcessor::getTapName() const
{
    return apvts.state.getProperty (tapState::name).toString();
}

void TapProcessor::setTapName (const juce::String& name)
{
    apvts.state.setProperty (tapState::name, cleanName (name), nullptr);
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

void TapProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    myzel::plugin::sessionState::write (apvts, stateVersion, destData);
}

void TapProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = myzel::plugin::sessionState::read (apvts, data, sizeInBytes);

    if (! state.isValid())
        return;

    // A damaged or missing ID keeps this instance's own; a Switch then has to be pointed at it again.
    if (! link::isValidId (state.getProperty (tapState::linkId).toString()))
        state.setProperty (tapState::linkId, getLinkId(), nullptr);

    state.setProperty (tapState::name, cleanName (state.getProperty (tapState::name).toString()), nullptr);
    myzel::plugin::sessionState::restore (apvts, state);
    publishLinkId();
    endpoint.setName (getTapName().toStdString());
}

} // namespace calcite
