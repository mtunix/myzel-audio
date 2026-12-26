#pragma once

#include "common/plugin/ParameterUndo.h"
#include "common/plugin/PresetManager.h"
#include "common/plugin/SessionSnapshot.h"
#include "dsp/chain/GalenaChain.h"
#include "dsp/feed/LearnPeak.h"
#include "plugin/OversamplingState.h"
#include "plugin/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

namespace galena
{

class GalenaProcessor final : public juce::AudioProcessor,
                              public myzel::plugin::PresetHost,
                              private juce::AsyncUpdater
{
public:
    GalenaProcessor();
    ~GalenaProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;

    /** Mono -> mono or stereo -> stereo; no side chain (PLAN.md, Plugin metadata). */
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    /** The workbench editor (src/ui/DESIGN.md). */
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "Galena"; }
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

    /** Undo history of user edits only (ParameterUndoRecorder: gestures, never automation; not Delta or Bypass). Message thread only. */
    juce::UndoManager& getUndoManager() noexcept override { return undoManager; }

    /** Non-parameter UI state (common/plugin/UiState.h), saved with the session. */
    juce::ValueTree getUiState() override { return snapshot.tree().getOrCreateChildWithName ("UI", nullptr); }

    /** What saves and restores the session on any thread. */
    myzel::plugin::SessionSnapshot* getSession() noexcept override { return &snapshot; }

    void presetApplied() override { oversampling.repairAfterPreset(); }

    /** User presets, the Default entry, A/B's store (message thread only). */
    myzel::plugin::PresetManager& getPresets() noexcept { return *presets; }

    /** Live, Render and Filter: state, not parameters (PLAN.md, Settled 28). */
    OversamplingState& getOversampling() noexcept { return oversampling; }
    const OversamplingState& getOversampling() const noexcept { return oversampling; }

    /** The signal path: its status, the scope feed, the safety clip's probe (the editor, tests, GalenaMeasure). */
    dsp::GalenaChain& getChain() noexcept { return chain; }
    const dsp::GalenaChain& getChain() const noexcept { return chain; }

    /**
        Learn (PLAN.md, Controls): the raw input's sample peak (before Input, the louder channel),
        linear, since the last resetLearnPeak(); 0 until the audio thread has carried out that reset.
        params::inputForPeak turns it into the Input that puts it at 0 dBFS. Any thread, lock-free.
    */
    void resetLearnPeak() noexcept { learn.requestReset(); }
    float learnPeak() const noexcept { return learn.peak(); }

    /** The current chain settings as the audio thread reads them (tests, tools). */
    dsp::ChainSettings readSettings() const noexcept;

    /** The copy of the state tree getStateInformation reads (tests: Settled 81). */
    const myzel::plugin::SessionSnapshot& getSessionSnapshot() const noexcept { return snapshot; }

    /** Carries out requests that arrived off the message thread (an undo-history clear) now. Tests. */
    void processPendingRequests() { handleUpdateNowIfNeeded(); }

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

private:
    void handleAsyncUpdate() override;
    double reportingRate() const noexcept;
    void updateLatency();

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;   // no undo manager of its own: see ParameterUndoRecorder
    ParameterRefs params;
    myzel::plugin::ParameterUndoRecorder undoRecorder { *this, undoManager, { params::delta, params::bypass } };
    OversamplingState oversampling { *this };
    myzel::plugin::SessionSnapshot snapshot { apvts, &undoManager };         // after the oversampling state, which repairs the tree first
    std::unique_ptr<myzel::plugin::PresetManager> presets;
    dsp::GalenaChain chain;
    dsp::LearnPeak learn;
    std::atomic<bool> pendingUndoClear { false };
    std::atomic<double> preparedRate { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GalenaProcessor)
};

} // namespace galena
