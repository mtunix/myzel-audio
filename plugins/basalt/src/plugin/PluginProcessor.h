#pragma once

#include "common/plugin/ParameterUndo.h"
#include "common/plugin/PresetManager.h"
#include "common/plugin/SessionSnapshot.h"
#include "dsp/chain/BasaltChain.h"
#include "plugin/LearnControl.h"
#include "plugin/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

namespace basalt
{

class BasaltProcessor final : public juce::AudioProcessor,
                              public myzel::plugin::PresetHost,
                              private juce::AsyncUpdater
{
public:
    BasaltProcessor();
    ~BasaltProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;

    /** Main mono -> mono or stereo -> stereo; the side-chain key off, mono or stereo (PLAN.md, Plugin metadata). */
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "Basalt"; }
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

    /** Undo history of user edits only (ParameterUndoRecorder: gestures, never automation; not Bypass or Listen). Message thread only. */
    juce::UndoManager& getUndoManager() noexcept override { return undoManager; }

    /** Non-parameter UI state (common/plugin/UiState.h, src/ui/UiState.h), saved with the session. */
    juce::ValueTree getUiState() override { return snapshot.tree().getOrCreateChildWithName ("UI", nullptr); }

    /** What saves and restores the session on any thread. */
    myzel::plugin::SessionSnapshot* getSession() noexcept override { return &snapshot; }

    /** Factory and user presets, A/B's store (message thread only). */
    myzel::plugin::PresetManager& getPresets() noexcept { return *presets; }

    /** Learn (PLAN.md, Learn): a button, not a parameter; message thread. */
    LearnControl& getLearn() noexcept { return learnControl; }

    /** The session's latency setting (PLAN.md, Latency): saved with the session, never in presets. */
    LatencyMode getLatencyMode() const noexcept { return static_cast<LatencyMode> (latencyMode.load()); }

    /** Reports the new latency to the host, which applies it on its next transport stop. */
    void setLatencyMode (LatencyMode);

    /** The current chain settings as the audio thread reads them (tests, tools). */
    dsp::ChainSettings readSettings() const noexcept;

    /** The host has the side-chain input on; without it an External key is the track. */
    bool hasSideChain() const { return getChannelCountOfBus (true, 1) > 0; }

    /** What the detectors' key comes from now, as the chain resolves it: any mode is Linked on a mono bus, External the input without a side chain. */
    dsp::KeySettings keySettings() const;

    /** The signal path, for what it publishes (meters, status) to the UI and the tests. */
    const dsp::BasaltChain& getChain() const noexcept { return chain; }
    dsp::BasaltChain& getChain() noexcept { return chain; }

    /** Carries out requests that arrived off the message thread (an undo-history clear) now. Tests. */
    void processPendingRequests() { handleUpdateNowIfNeeded(); }

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

private:
    void handleAsyncUpdate() override;
    void startAfresh();

    /** The rate the reported latency is computed at, before prepareToPlay() too. */
    double reportingRate() const noexcept;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;   // no undo manager of its own: see ParameterUndoRecorder
    ParameterRefs params;
    myzel::plugin::ParameterUndoRecorder undoRecorder { *this, undoManager, { params::bypass, params::listen } };
    myzel::plugin::SessionSnapshot snapshot { apvts, &undoManager };
    std::unique_ptr<myzel::plugin::PresetManager> presets;
    dsp::BasaltChain chain;
    LearnControl learnControl { apvts, chain.capture(), [this] { return readSettings(); }, [this] { return keySettings(); } };
    std::atomic<bool> pendingFreshStart { false };
    std::atomic<int> latencyMode { static_cast<int> (LatencyMode::normal) };
    std::atomic<double> preparedRate { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BasaltProcessor)
};

} // namespace basalt
