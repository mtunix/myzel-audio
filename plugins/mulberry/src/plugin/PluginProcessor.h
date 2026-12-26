#pragma once

#include "dsp/chain/EchoChain.h"
#include "common/plugin/ParameterUndo.h"
#include "common/plugin/PresetManager.h"
#include "common/plugin/SessionSnapshot.h"
#include "common/plugin/StartWet.h"
#include "dsp/NoteValues.h"
#include "plugin/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <vector>

namespace mulberry
{

/**
    Levels published by the audio thread for the UI (lock-free).

    RMS values are per processed block (linear). Peaks are "max since last read": the UI reads
    them with exchange (0.0f) and applies its own ballistics.
*/
struct MeterValues
{
    std::atomic<float> inputRms { 0.0f }, inputPeak { 0.0f };
    std::atomic<float> wetRms { 0.0f }, wetPeak { 0.0f };
    std::atomic<float> outputRms { 0.0f }, outputPeak { 0.0f };
    std::atomic<float> duckGain { 1.0f };
    std::atomic<float> hold { 0.0f };
    std::atomic<float> timeLeftMs { 0.0f }, timeRightMs { 0.0f };    // live (gliding) line times
    std::atomic<int> foldedOctaves { 0 };   // synced Time folded down to fit (read-out)
    std::atomic<double> bpm { 120.0 };      // tempo in use (host, or the BPM parameter)
    std::atomic<bool> hostHasTempo { false };

    static void storeMax (std::atomic<float>& target, float value) noexcept
    {
        auto current = target.load (std::memory_order_relaxed);
        while (value > current && ! target.compare_exchange_weak (current, value, std::memory_order_relaxed)) {}
    }
};

class MulberryProcessor final : public juce::AudioProcessor,
                                public myzel::plugin::PresetHost,
                                private juce::AsyncUpdater
{
public:
    MulberryProcessor();
    ~MulberryProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    /** CLAP's track-info changed() arrives here; only the diagnostic build logs it (StartWet). */
    void updateTrackProperties (const TrackProperties&) override { startWet.trackChanged(); }

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "Mulberry"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    /** Follows Time, synced at the last tempo played, and Feedback; infinite above 100 % and while held. Any thread. */
    double getTailLengthSeconds() const override;

    /**
        Host programs, so a MIDI program change (or the host's own preset list) switches sounds
        hands-free: the factory presets in browser order, then the user presets that existed
        when this instance was created (alphabetical; hosts cache the list, so it never changes
        while an instance lives). The LV2 build lists factory presets only: their names are
        written into the bundle at build time.

        Selecting a program takes effect at once, like any host call: on the message thread it
        loads the preset like the browser does (trails, undo, mix lock); on any other thread
        (audio, loader) it sets the parameters from a snapshot taken at construction (trails and
        mix lock, no undo step) and the browser catches up on the message thread.
    */
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return params.bypass; }

    juce::AudioProcessorValueTreeState& getState() noexcept override { return apvts; }
    MeterValues& getMeters() noexcept { return meters; }

    /** Factory and user presets (message thread only). Lives here so host program changes
        work while the editor is closed. */
    myzel::plugin::PresetManager& getPresets() noexcept { return *presets; }

    /** Called by the preset manager when the current preset changes: moves the host program. */
    void currentPresetChanged (const juce::String& name, bool isUser) override;

    /** Called by the preset manager when the mix lock changes (programs read it off-thread). */
    void mixLockChanged (bool isLocked) override { mixLocked.store (isLocked, std::memory_order_relaxed); }

    /** Carries out requests that arrived off the message thread (program changes) and a waiting
        Start Wet decision right now instead of on the next message loop turn. Tests. */
    void processPendingRequests()
    {
        handleUpdateNowIfNeeded();
        startWet.decidePending();
    }

    /** Undo history of user edits only (see ParameterUndoRecorder). Message thread only. */
    juce::UndoManager& getUndoManager() noexcept override { return undoManager; }

    /** Non-parameter UI state (e.g. editor scale) persisted with the session. */
    juce::ValueTree getUiState() override { return snapshot.tree().getOrCreateChildWithName ("UI", nullptr); }

    /** What saves and restores the session on any thread. */
    myzel::plugin::SessionSnapshot* getSession() noexcept override { return &snapshot; }

    /**
        Call after a preset (or A/B slot) has been applied: the audio thread then moves the input
        to a fresh slot and lets the old echoes ring out (Trails), like a pedal.
    */
    void notifyPresetLoaded() noexcept { presetGeneration.fetch_add (1, std::memory_order_release); }

    /** Like a pedal: the new sound starts in a fresh slot and the old echoes ring out (Trails). */
    void presetApplied() override { notifyPresetLoaded(); }

    /** Clear presses so far: each rising edge of the Clear parameter, from any thread, however
        short the press (the audio thread may never read the parameter on). */
    uint32_t clearPresses() const noexcept { return clearCount.load (std::memory_order_acquire); }

    /** Brackets an editor machine change and its undo and redo: the audio thread keeps the last
        Machine, A and B it read together (PLAN.md, Signal flow). Message thread only. */
    void beginMachineChange() noexcept { machineChange.fetch_add (1); }
    void endMachineChange() noexcept { machineChange.fetch_add (1); }

    /** The Machine, A and B the last block played; forced: taken from a read a change overlapped
        (one left open past 100 ms, or caught at a fresh start). */
    struct MachineInUse
    {
        Machine machine = Machine::reel;
        float paramA = 0.5f, paramB = 0.5f;
        bool forced = false;
    };

    /** Tests, on the thread that calls processBlock. */
    MachineInUse machineInUse() const noexcept
    {
        return { lastMachine.machine, lastMachine.paramA, lastMachine.paramB, machineForced };
    }

    /** The current chain settings as the audio thread would read them (tests, tools). */
    dsp::ChainSettings readSettings (double hostBpm = 0.0) const noexcept;

    /** The Time of a line (0 = Time, 1 = Right time) in ms at a tempo, folded to fit. */
    notes::Folded resolveTime (int line, double bpm) const noexcept;

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 2;     // 2: Drive 0 .. 10 (was dB)

private:
    struct Program
    {
        juce::String name;
        bool isUser = false;
        std::vector<float> values;      // normalised, one per soundParams entry
    };

    struct ClearListener final : juce::AudioProcessorParameter::Listener
    {
        explicit ClearListener (MulberryProcessor& p) : owner (p) {}
        void parameterValueChanged (int, float value) override;
        void parameterGestureChanged (int, bool) override {}
        MulberryProcessor& owner;
    };

    void handleAsyncUpdate() override;
    void loadProgram (int index);
    void applyProgramValues (int index);
    int programFor (const juce::String& name, bool isUser) const noexcept;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    ParameterRefs params;
    myzel::plugin::ParameterUndoRecorder undoRecorder { *this, undoManager, { params::bypass, params::hold, params::bpm, params::holdMode, params::clear } };
    myzel::plugin::SessionSnapshot snapshot { apvts, &undoManager };      // what getStateInformation reads
    dsp::EchoChain chain;
    std::vector<float> monoScratch;     // the second chain channel for a mono output
    MeterValues meters;
    std::atomic<uint32_t> presetGeneration { 0 };
    std::atomic<uint32_t> machineChange { 0 };      // odd while an editor machine change is being written
    std::atomic<uint32_t> clearCount { 0 };
    std::atomic<bool> clearOn { false };
    ClearListener clearListener { *this };

    struct MachineTogether
    {
        Machine machine = Machine::reel;
        float paramA = 0.5f, paramB = 0.5f;
        bool valid = false;     // read together, so it may be held
    };
    MachineTogether lastMachine;                    // audio thread only
    int machineHeldSamples = 0;                     // rejected reads in a row, in samples
    int machineHoldLimit = 4800;                    // 100 ms: a change left open never freezes the machine
    bool machineForced = false;                     // the last block took a read a change overlapped

    std::unique_ptr<myzel::plugin::PresetManager> presets;
    std::vector<Program> programs;              // fixed at construction (read from any thread)
    std::vector<juce::RangedAudioParameter*> soundParams;
    std::atomic<int> currentProgram { 0 };
    std::atomic<bool> mixLocked { false };
    myzel::plugin::StartWet startWet { *this, *presets, *apvts.getParameter (params::wetOnly) };

    // Requests from other threads, carried out on the message thread (handleAsyncUpdate).
    std::atomic<bool> pendingUndoClear { false };
    std::atomic<int> pendingProgram { -1 };     // applied already; the browser still has to show it

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MulberryProcessor)
};

} // namespace mulberry
