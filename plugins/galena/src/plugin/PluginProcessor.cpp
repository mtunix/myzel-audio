#include "plugin/PluginProcessor.h"

#include "common/plugin/SessionState.h"
#include "plugin/Presets.h"
#include "ui/GalenaEditor.h"

namespace galena
{

static_assert (! (dsp::LearnPeak::limit < dsp::GalenaChain::maxInput) && ! (dsp::GalenaChain::maxInput < dsp::LearnPeak::limit),
               "Learn reads ±inf as the chain takes it");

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

GalenaProcessor::GalenaProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, params::stateTag, params::createLayout()),
      params (apvts),
      presets (std::make_unique<myzel::plugin::PresetManager> (*this, presetFormat()))
{
    oversampling.onFilterChanged = [this] { updateLatency(); };
    updateLatency();
}

GalenaProcessor::~GalenaProcessor()
{
    oversampling.onFilterChanged = nullptr;
    cancelPendingUpdate();
}

double GalenaProcessor::reportingRate() const noexcept
{
    // The rate prepareToPlay() was given, else the host's, else the likeliest: a host may ask for
    // the latency before it prepares, and a session restore or a Filter change may come first.
    if (const auto prepared = preparedRate.load(); prepared > 0.0)
        return prepared;
    return getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
}

void GalenaProcessor::updateLatency()
{
    setLatencySamples (dsp::GalenaChain::latencySamples (oversampling.current().filter, reportingRate()));
}

void GalenaProcessor::prepareToPlay (double sampleRate, int maximumBlockSize)
{
    preparedRate.store (sampleRate);
    chain.prepare (sampleRate, maximumBlockSize, getMainBusNumOutputChannels());
    updateLatency();
}

void GalenaProcessor::reset()
{
    chain.reset();
}

bool GalenaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.inputBuses.size() == 1 && layouts.outputBuses.size() == 1
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet()
        && isMonoOrStereo (layouts.getMainOutputChannelSet());
}

dsp::ChainSettings GalenaProcessor::readSettings() const noexcept
{
    const auto on = [] (const std::atomic<float>* p) { return p->load() >= 0.5f; };

    dsp::ChainSettings s;
    s.inputDb = params.input->load();
    s.ceilingDb = params.ceiling->load();
    s.mode = static_cast<Mode> (juce::jlimit (0, numModes - 1, juce::roundToInt (params.mode->load())));
    s.autoGain = on (params.autoGain);
    s.outputDb = params.output->load();
    s.delta = on (params.delta);
    s.bypass = params.bypass->get();
    s.oversampling = oversampling.current();
    s.offline = isNonRealtime();
    return s;
}

void GalenaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numChannels = std::min (buffer.getNumChannels(), getMainBusNumOutputChannels());
    learn.measure (buffer.getArrayOfReadPointers(), numChannels, buffer.getNumSamples());
    chain.process (buffer.getArrayOfWritePointers(), numChannels, buffer.getNumSamples(), readSettings());
}

juce::AudioProcessorEditor* GalenaProcessor::createEditor()
{
    return new GalenaEditor (*this);
}

// A host may save on any thread: read the published copy, never the live tree (PLAN.md, Settled 81).
void GalenaProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = snapshot.copy();

    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (auto child = state.getChildWithProperty ("id", ranged->getParameterID()); child.isValid())
                child.setProperty ("value", ranged->convertFrom0to1 (ranged->getValue()), nullptr);

    oversampling.writeTo (state);
    state.setProperty (myzel::plugin::sessionState::versionId, stateVersion, nullptr);

    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GalenaProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = myzel::plugin::sessionState::read (apvts, data, sizeInBytes);

    if (! state.isValid())
        return;

    // Future: migrate older state versions here, based on state[sessionState::versionId].
    OversamplingState::repair (state);
    addMissingDefaults (state, *this);
    myzel::plugin::sessionState::restore (apvts, state);

    // A restored session starts with a fresh history. Hosts may call this off the message thread,
    // and UndoManager is message-thread only.
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        undoManager.clearUndoHistory();
    }
    else
    {
        pendingUndoClear.store (true);
        triggerAsyncUpdate();
    }
}

void GalenaProcessor::handleAsyncUpdate()
{
    if (pendingUndoClear.exchange (false))
        undoManager.clearUndoHistory();
}

} // namespace galena
