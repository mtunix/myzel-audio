#pragma once

#include "common/plugin/ParameterUndo.h"
#include "common/plugin/PresetManager.h"
#include "common/plugin/SessionSnapshot.h"
#include "dsp/chain/EqChain.h"
#include "plugin/AnalyserFeed.h"
#include "plugin/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

namespace viridian
{

/**
    Levels published by the audio thread for the UI (lock-free): RMS per processed block, peaks as
    "max since last read", which the UI resets with exchange (0.0f).
*/
struct MeterValues
{
    std::atomic<float> inputRms { 0.0f }, inputPeak { 0.0f };
    std::atomic<float> outputRms { 0.0f }, outputPeak { 0.0f };

    static void storeMax (std::atomic<float>& target, float value) noexcept
    {
        auto current = target.load (std::memory_order_relaxed);
        while (value > current && ! target.compare_exchange_weak (current, value, std::memory_order_relaxed)) {}
    }
};

class ViridianProcessor final : public juce::AudioProcessor,
                                public myzel::plugin::PresetHost,
                                private juce::AsyncUpdater
{
public:
    ViridianProcessor();
    ~ViridianProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "Viridian"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return params.bypass; }

    juce::AudioProcessorValueTreeState& getState() noexcept override { return apvts; }
    MeterValues& getMeters() noexcept { return meters; }
    AnalyserFeed& getAnalyserFeed() noexcept { return analyser; }

    /** Factory and user presets (message thread only). */
    myzel::plugin::PresetManager& getPresets() noexcept { return *presets; }

    /** Undo history of user edits only (see ParameterUndoRecorder). Message thread only. */
    juce::UndoManager& getUndoManager() noexcept override { return undoManager; }

    /** Non-parameter UI state (see ui/UiState.h), saved with the session. */
    juce::ValueTree getUiState() override { return snapshot.tree().getOrCreateChildWithName ("UI", nullptr); }

    /** What saves and restores the session on any thread. */
    myzel::plugin::SessionSnapshot* getSession() noexcept override { return &snapshot; }

    /** The current chain settings as the audio thread reads them (tests, tools). */
    dsp::ChainSettings readSettings() const noexcept;

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

private:
    void handleAsyncUpdate() override;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    ParameterRefs params;
    myzel::plugin::ParameterUndoRecorder undoRecorder { *this, undoManager, { params::bypass } };
    myzel::plugin::SessionSnapshot snapshot { apvts, &undoManager };      // what getStateInformation reads
    dsp::EqChain chain;
    MeterValues meters;
    AnalyserFeed analyser;
    std::unique_ptr<myzel::plugin::PresetManager> presets;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ViridianProcessor)
};

} // namespace viridian
