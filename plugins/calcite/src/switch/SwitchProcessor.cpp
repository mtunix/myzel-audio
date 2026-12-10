#include "switch/SwitchProcessor.h"

#include "common/plugin/SessionState.h"
#include "dsp/link/LinkId.h"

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
}

void SwitchProcessor::prepareToPlay (double, int) {}

bool SwitchProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.inputBuses.size() == 1 && layouts.outputBuses.size() == 1
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet()
        && isMonoOrStereo (layouts.getMainOutputChannelSet());
}

void SwitchProcessor::processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&)
{
}

juce::AudioProcessorEditor* SwitchProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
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

    myzel::plugin::sessionState::restore (apvts, state);
}

} // namespace calcite
