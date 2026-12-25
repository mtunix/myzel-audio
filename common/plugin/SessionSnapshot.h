#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace myzel::plugin
{

/**
    The session as a host thread may read it (Galena's PLAN.md, Settled 81): a copy of the APVTS
    state tree that the thread which changed the tree publishes right after every change. The editor, a
    preset, A/B and undo write the live tree on the message thread without the APVTS's lock, which is private
    to it; getStateInformation, which a host may call on any thread, reads this copy instead and never the
    live tree. Both sides take one lock, for the hand-over of the copy only; a published copy is never written.
*/
class SessionSnapshot final : private juce::ValueTree::Listener
{
public:
    explicit SessionSnapshot (juce::AudioProcessorValueTreeState&);
    ~SessionSnapshot() override;

    /** A copy of the tree as last published, the caller's own to write to. Any thread. */
    juce::ValueTree copy() const;

    /**
        copy() with every parameter's value as it is now: the APVTS writes an automated value into the tree on a
        timer, so the published tree may lag behind it. At rest this is apvts.copyState(), to the byte once
        saved. What getStateInformation starts from. Any thread.
    */
    juce::ValueTree copyWithParameters() const;

    /** Publications since construction (tests). */
    int publications() const noexcept { return published.load(); }

private:
    void publish();

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { publish(); }
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { publish(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { publish(); }
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override { publish(); }
    void valueTreeRedirected (juce::ValueTree&) override { publish(); }

    juce::AudioProcessorValueTreeState& apvts;
    mutable juce::CriticalSection lock;
    juce::ValueTree latest;
    std::atomic<int> published { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SessionSnapshot)
};

} // namespace myzel::plugin
