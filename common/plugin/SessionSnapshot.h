#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace myzel::plugin
{

/**
    The session as any thread may save and restore it, while the live state tree (the APVTS's) belongs to the
    message thread alone (common/DESIGN.md, *Restoring on any thread*).

    Saving: a copy of the tree that the message thread publishes right after every change. getStateInformation reads
    that copy, never the live tree, which the editor, presets, A/B and undo write without the APVTS's lock (Galena's
    PLAN.md, Settled 81). A published copy is never written.

    Restoring (sessionState::restore): on the message thread at once, as the APVTS does it. On any other thread the
    parameters are set at once and saves read the restored session from then on, but the live tree waits for the
    message thread, which adopts it in its next message, or earlier where tree() or an Edit asks. Nothing waits for
    the message thread, which the host may be blocking.

    The lock is held only to hand trees over, never across a callback. The audio thread never takes it.
*/
class SessionSnapshot final : private juce::ValueTree::Listener,
                              private juce::AudioProcessorParameter::Listener,
                              private juce::AsyncUpdater
{
public:
    /** With the plugin's undo manager, an adopted session starts with a fresh history. */
    explicit SessionSnapshot (juce::AudioProcessorValueTreeState&, juce::UndoManager* = nullptr);
    ~SessionSnapshot() override;

    /** A copy of the tree as last published, the caller's own to write to. Any thread. */
    juce::ValueTree copy() const;

    /**
        copy() with every parameter's value as it is now: the APVTS writes an automated value into the tree on a
        timer, so the published tree may lag behind it. At rest this is apvts.copyState(), to the byte once
        saved. What getStateInformation starts from. Any thread.
    */
    juce::ValueTree copyWithParameters() const;

    /**
        Message thread: the live tree, a session waiting to be adopted taken in first. Whatever writes the tree gets
        it here (a processor's getUiState(), PresetHost::liveState()), or its edit is lost to the late adoption.
    */
    juce::ValueTree& tree();

    /**
        One edit of several steps on the message thread (a preset load, an A/B recall). It starts on the restored
        session; a session restored while it runs replaces it whole, never a part of it. Does nothing without a session.
    */
    class Edit
    {
    public:
        explicit Edit (SessionSnapshot* session);
        ~Edit();

    private:
        SessionSnapshot* const session;
        JUCE_DECLARE_NON_COPYABLE (Edit)
    };

    /** Message thread, after an adoption; true if it replaced an Edit that was running when the session came. */
    std::function<void (bool replacedAnEdit)> onAdopted;

    /** Message thread: an adoption is under way, perhaps deep inside an edit, so an editor follows it a message later. */
    static bool isAdopting() noexcept { return adoptingNow; }

    /** The state tree's type. Any thread. */
    const juce::Identifier& getType() const noexcept { return type; }

    /** Publications since construction (tests). */
    int publications() const noexcept { return published.load(); }

    /** Writes to the live tree that went around tree() while a session waited, and are lost to it (tests). */
    int lostWrites() const noexcept { return lost; }

    /** sessionState::restore. Any thread but the audio thread. */
    void restore (const juce::ValueTree& saved);

private:
    juce::ValueTree completed (const juce::ValueTree& saved) const;
    void takeCurrentValues (juce::ValueTree& state) const;
    void applyParameters (const juce::ValueTree& session, std::uint64_t mine);
    void giveWay (juce::RangedAudioParameter& p, float written, std::uint64_t mine);
    void sendAgain (const juce::ValueTree& session);
    void adoptRestored();
    bool isUndoing() const;
    void publish();
    void changed (const juce::ValueTree& tree);

    void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override { changed (t); }
    void valueTreeChildAdded (juce::ValueTree& t, juce::ValueTree&) override { changed (t); }
    void valueTreeChildRemoved (juce::ValueTree& t, juce::ValueTree&, int) override { changed (t); }
    void valueTreeChildOrderChanged (juce::ValueTree& t, int, int) override { changed (t); }
    void valueTreeRedirected (juce::ValueTree&) override { publish(); }
    void parameterValueChanged (int index, float value) override;
    void parameterGestureChanged (int index, bool isStarting) override;
    void handleAsyncUpdate() override { adoptRestored(); }

    juce::AudioProcessorValueTreeState& apvts;
    juce::UndoManager* const undoManager;
    const juce::Identifier type;
    const juce::Array<juce::AudioProcessorParameter*> parameters;

    mutable juce::CriticalSection lock;
    juce::ValueTree latest;                     // what a save reads
    juce::ValueTree waiting;                    // restored on another thread, not adopted yet
    std::uint64_t generation = 0;               // counts the restores
    std::uint64_t applying = 0;                 // the restore setting its parameters now: until then only its tree is whole

    std::atomic<bool> pending { false };        // a session is being restored on another thread or waits
    std::vector<std::atomic<bool>> overruled;   // by parameter: what a restore ran into has set it or may yet, the waiting session's value wins
    std::vector<std::atomic<bool>> held;        // by parameter: a step of an Edit or an undo is setting it now
    std::vector<std::atomic<bool>> late;        // by parameter: set on another thread while `replacing`, to lateValue
    std::vector<std::atomic<float>> lateValue;
    std::atomic<juce::Thread::ThreadID> restorer {};    // the thread applyParameters() runs on

    std::atomic<bool> replacing { false };      // the message thread is taking a session into the live tree
    static inline bool adoptingNow = false;     // message thread, as the three below
    int edits = 0;
    bool editReplaced = false;
    int lost = 0;
    std::atomic<int> published { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SessionSnapshot)
};

} // namespace myzel::plugin
