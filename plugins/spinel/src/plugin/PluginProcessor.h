#pragma once

#include "common/plugin/ParameterUndo.h"
#include "common/plugin/SessionSnapshot.h"
#include "plugin/Engine.h"
#include "plugin/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace spinel
{

enum class Role { lead, dbl };

/**
    Spinel on one track (PLAN.md): a Lead passes its audio through untouched and shows it to the doubles; a
    Double plays its own audio with the lead's timing, through its Engine.
*/
class SpinelProcessor final : public juce::AudioProcessor,
                              private juce::AudioProcessorValueTreeState::Listener,
                              private juce::AsyncUpdater,
                              private juce::Timer
{
public:
    SpinelProcessor();
    ~SpinelProcessor() override;

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Spinel"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    void updateTrackProperties (const TrackProperties&) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts; }
    /** The parameters' and the edits' one history; the editor writes the edits' steps. */
    juce::UndoManager& getUndoManager() noexcept { return undo; }
    /** What saves and restores the session on any thread. */
    myzel::plugin::SessionSnapshot* getSession() noexcept { return &snapshot; }

    // Message thread from here on, unless said otherwise.
    Role getRole() const noexcept { return role.load(); }
    void setRole (Role);

    /** A double takes the place of the lead it follows, which becomes a double; every double stays where it was (NOTES.md, Swapping). */
    enum class Swap { none, asked, unanswered };
    void swapWithLead();
    Swap getSwap() const noexcept { return swap; }
    void forgetSwap();

    /** The user has changed the timing by hand or through the history: the host has something to save. */
    void timingEdited() { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }

    /** The user's name for this track, or else the host's track name, or else the role. */
    juce::String getDisplayName() const;
    juce::String getUserName() const;
    void setUserName (const juce::String&);

    /** A lead's identity in the session, and the lead a double was told to follow (0: the only one). */
    std::uint64_t getLinkId() const;
    std::uint64_t getChosenLead() const;
    void setChosenLead (std::uint64_t);

    /** A lead asks every double that follows it. */
    void learnAll (bool start);
    /** A lead asks one double, by its identity (link::DoubleInfo), for a Tightness; `held` while a gesture goes on. */
    void askTightness (std::uint64_t doubleId, float percent, bool held);
    /** False if the segment is full or refused: this lead is on its own. */
    bool isLinked() const;

    Engine& getEngine() noexcept { return engine; }
    const Engine& getEngine() const noexcept { return engine; }

    /** The song position of the last block, in seconds; negative while stopped. Any thread. */
    double getSongSeconds() const noexcept;
    /** The last block's peak. Any thread. */
    float getPeak() const noexcept { return peak.load (std::memory_order_relaxed); }

    static constexpr int stateVersion = 1;

private:
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;
    void timerCallback() override { endLeadsGesture(); }
    void obeyLead();
    void endLeadsGesture();
    void process (juce::AudioBuffer<float>&, bool bypassed);
    void follow (juce::ValueTree);
    void sessionTaken();
    void applyRole();
    void publishName();
    void updateLatency();
    void publishBypass();
    void recordLearnStep();
    void handOver();
    void continueSwap();
    void cancelSwap();

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;       // no undo manager of its own: see ParameterUndoRecorder
    myzel::plugin::ParameterUndoRecorder undoRecorder { *this, undo, { params::bypass } };
    myzel::plugin::SessionSnapshot snapshot { apvts, &undo };

    // Who this track is, as the state tree says and any thread may ask: a host restores a session on its own (NOTES.md, Session).
    mutable juce::CriticalSection identityLock;     // before roleLock; never held across a callback to the host
    struct Identity
    {
        juce::String name;
        std::uint64_t linkId = 0, follows = 0;
    } identity;
    juce::String trackName;
    std::atomic<Role> role { Role::dbl };
    juce::SpinLock roleLock;            // changing the role against a running block
    std::unique_ptr<link::LeadEndpoint> leadEndpoint;
    Engine engine;

    std::atomic<float>* bypassValue = nullptr;
    std::atomic<double> songSeconds { -1.0 };
    std::atomic<float> peak { 0.0f };
    std::atomic<bool> learnedChanged { false };
    std::atomic<std::uint64_t> tightnessAsked { 0 };    // a double's: the lead's link::TightnessRequest still to be obeyed
    bool leadsGesture = false;                          // the lead's gesture on the Tightness parameter is open here

    std::atomic<Swap> swap { Swap::none };              // written under identityLock, as the rest
    std::uint64_t swapLead = 0, swapWord = 0;           // whose place is asked for, and with which word
    juce::uint32 swapAsked = 0;
    juce::TimedCallback swapTimer { [this] { continueSwap(); } }, leadTimer { [this] { handOver(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpinelProcessor)
};

namespace stateTags
{
    // Saved in sessions: frozen from 1.0.
    inline constexpr auto root = "SpinelState";
    inline const juce::Identifier role { "role" }, name { "name" }, linkId { "linkId" }, follows { "follows" };
    inline const juce::Identifier learned { "Learned" }, region { "Region" }, data { "data" };
    inline const juce::Identifier point { "Point" }, leadTime { "lead" }, dblTime { "double" };
    inline const juce::Identifier kept { "Kept" }, removed { "Removed" };
    inline const juce::Identifier alone { "LeftAlone" }, from { "from" }, to { "to" };
    inline constexpr int maxNameLength = 64;
}

/** What a double knows, as the session keeps it, and back; damaged parts are left out. */
juce::ValueTree learnedToTree (const learn::Learned&);
learn::Learned learnedFromTree (const juce::ValueTree&);

} // namespace spinel
