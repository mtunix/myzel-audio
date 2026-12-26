#include "plugin/PluginProcessor.h"

#include "common/plugin/SessionState.h"
#include "plugin/Measured.h"
#include "ui/FactoryPresets.h"
#include "ui/ViridianEditor.h"

#include <algorithm>
#include <cmath>

namespace viridian
{

namespace
{
    int choice (const std::atomic<float>* p) { return juce::roundToInt (p->load()); }
    bool flag (const std::atomic<float>* p) { return p->load() >= 0.5f; }

    struct Level
    {
        float rms = 0.0f, peak = 0.0f;
    };

    Level levelOf (const juce::AudioBuffer<float>& buffer, int numChannels, int numSamples) noexcept
    {
        Level l;
        auto squares = 0.0;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto* samples = buffer.getReadPointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                const auto x = measured (samples[i]);
                squares += (double) x * x;
                l.peak = std::max (l.peak, std::abs (x));
            }
        }
        l.rms = (float) std::sqrt (squares / juce::jmax (1, numChannels * numSamples));
        return l;
    }

    /**
        A session saved before a parameter existed (the later dynamics section) gives it its
        default, not whatever this instance had: older sessions load unchanged.
    */
    void addMissingDefaults (juce::ValueTree& state, juce::AudioProcessor& processor)
    {
        for (auto* p : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (! state.getChildWithProperty ("id", ranged->getParameterID()).isValid())
                    state.appendChild (juce::ValueTree ("PARAM", { { "id", ranged->getParameterID() },
                                                                   { "value", ranged->convertFrom0to1 (ranged->getDefaultValue()) } }),
                                       nullptr);
    }
}

ViridianProcessor::ViridianProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, params::stateTag, params::createLayout()),
      params (apvts),
      presets (std::make_unique<myzel::plugin::PresetManager> (*this, ui::presetFormat()))
{
}

ViridianProcessor::~ViridianProcessor()
{
    cancelPendingUpdate();
}

void ViridianProcessor::prepareToPlay (double sampleRate, int maximumBlockSize)
{
    chain.prepare (sampleRate, maximumBlockSize, getTotalNumOutputChannels(), readSettings());
    setLatencySamples (chain.getLatencySamples());
}

void ViridianProcessor::reset()
{
    chain.reset();
}

bool ViridianProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    // Mono -> mono, stereo -> stereo.
    return in == out && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

dsp::ChainSettings ViridianProcessor::readSettings() const noexcept
{
    dsp::ChainSettings s;
    s.model = static_cast<Model> (juce::jlimit (0, numModels - 1, choice (params.model)));
    s.alt = flag (params.alt);
    for (size_t i = 0; i < (size_t) numControls; ++i)
        s.positions[i] = params.controls[i]->load();
    s.driveDb = params.drive->load();
    s.autoGain = flag (params.autoGain);
    s.eqIn = flag (params.eqIn);
    s.outputDb = params.output->load();
    s.stereo = static_cast<StereoMode> (juce::jlimit (0, numStereoModes - 1, choice (params.stereo)));
    s.tolerance = params.tolerance->load() / 100.0f;
    s.noise = params.noise->load() / 100.0f;
    s.bypass = params.bypass->get();
    return s;
}

void ViridianProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    const auto numChannels = std::min (buffer.getNumChannels(), getTotalNumOutputChannels());
    const auto watched = analyser.isWatched();
    const auto settings = readSettings();
    const auto side = settings.stereo == StereoMode::side;      // the analyser shows what the curve works on
    const auto in = levelOf (buffer, numChannels, numSamples);
    if (watched)
        analyser.write (AnalyserFeed::pre, buffer.getArrayOfReadPointers(), numChannels, numSamples, side);

    chain.process (buffer.getArrayOfWritePointers(), numChannels, numSamples, settings);

    const auto out = levelOf (buffer, numChannels, numSamples);
    if (watched)
    {
        analyser.write (AnalyserFeed::post, buffer.getArrayOfReadPointers(), numChannels, numSamples, side);
        analyser.advance (numSamples);
    }
    meters.inputRms.store (in.rms, std::memory_order_relaxed);
    meters.outputRms.store (out.rms, std::memory_order_relaxed);
    MeterValues::storeMax (meters.inputPeak, in.peak);
    MeterValues::storeMax (meters.outputPeak, out.peak);
}

juce::AudioProcessorEditor* ViridianProcessor::createEditor()
{
    return new ViridianEditor (*this);
}

void ViridianProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    myzel::plugin::sessionState::write (snapshot, stateVersion, destData);
}

void ViridianProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = myzel::plugin::sessionState::read (snapshot, data, sizeInBytes);

    if (! state.isValid())
        return;

    // Future: migrate older state versions here, based on state[sessionState::versionId].
    addMissingDefaults (state, *this);
    myzel::plugin::sessionState::restore (snapshot, state);

    // A restored session starts with a fresh history; hosts may call this off the message thread,
    // and UndoManager is message-thread only.
    if (juce::MessageManager::existsAndIsCurrentThread())
        undoManager.clearUndoHistory();
    else
        triggerAsyncUpdate();
}

void ViridianProcessor::handleAsyncUpdate()
{
    undoManager.clearUndoHistory();
}

} // namespace viridian
