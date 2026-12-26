#pragma once

#include "common/plugin/SessionSnapshot.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace myzel::plugin
{

/**
    The session state every plugin saves: the APVTS tree (parameters plus the "UI" child, see
    UiState.h) with a version number, as binary XML.
*/
namespace sessionState
{
    inline const juce::Identifier versionId { "stateVersion" };

    /** Writes the current state, tagged with its version: getStateInformation, on whatever thread the host calls it. */
    void write (const SessionSnapshot& snapshot, int version, juce::MemoryBlock& destData);

    /** Writes a state a plugin put together itself: snapshot.copyWithParameters() plus properties of its own. */
    void write (juce::ValueTree state, int version, juce::MemoryBlock& destData);

    /** The same from the live tree, for tests: only the thread that writes the tree may call it, so never getStateInformation. */
    void write (juce::AudioProcessorValueTreeState& apvts, int version, juce::MemoryBlock& destData);

    /** Reads saved state; an invalid tree if the data is not this plugin's state. Any thread. */
    juce::ValueTree read (const SessionSnapshot& snapshot, const void* data, int sizeInBytes);

    /** The same for a state without a snapshot (tests); only the thread that writes the tree may call it. */
    juce::ValueTree read (const juce::AudioProcessorValueTreeState& apvts, const void* data, int sizeInBytes);

    /** The saved tree, with a parameter value that is not finite (a damaged session) replaced by its default. Any thread. */
    juce::ValueTree withFiniteValues (const juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& saved);

    /**
        Restores a tree from read(), on whatever thread the host calls setStateInformation (SessionSnapshot): the
        parameters stand when it returns and a save holds the session. The live tree follows on the message thread,
        so what is no parameter is taken from `state`, never from the live tree.
    */
    void restore (SessionSnapshot& snapshot, const juce::ValueTree& state);

    /**
        The same on the thread that writes the tree. replaceState() skips a parameter whose restored value equals
        its cached *snapped* value, so a bool a host set to a raw 0.76 would stay 0.76 when the
        session says 1: every parameter whose raw value is not what the session says is written.
        A stored value that is not finite (a damaged session) restores as the parameter's default.
    */
    void restore (juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& state);
}

} // namespace myzel::plugin
