#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace calcite
{

namespace params
{
    // Parameter IDs are part of saved state and host automation: never rename (PLAN.md, Parameter IDs).
    inline constexpr auto listen    = "listen";
    inline constexpr auto reference = "reference";   // the slot Listen plays, Ref 1 … 16 (issue #63)
    inline constexpr auto match     = "match";
    inline constexpr int maxReferences = 16;   // one slot per Tap the segment holds
    inline constexpr const char* trims[maxReferences] { "trim1", "trim2", "trim3", "trim4", "trim5", "trim6", "trim7", "trim8",
                                                        "trim9", "trim10", "trim11", "trim12", "trim13", "trim14", "trim15", "trim16" };
    inline constexpr auto bypass    = "bypass";

    /** The single Trim before the slots (0.3.0): a session that has it gives it to Ref 1. */
    inline constexpr auto legacyTrim = "trim";

    // Saved in sessions: never rename.
    inline constexpr auto stateTag = "CalciteSwitchState";
    inline const juce::Identifier referenceIds[maxReferences] { "referenceId1", "referenceId2", "referenceId3", "referenceId4",
                                                                "referenceId5", "referenceId6", "referenceId7", "referenceId8",
                                                                "referenceId9", "referenceId10", "referenceId11", "referenceId12",
                                                                "referenceId13", "referenceId14", "referenceId15", "referenceId16" };
    inline const juce::Identifier legacyReferenceId { "referenceId" };  // the one Tap before the slots: Ref 1's
    /** Link IDs of the Taps this Switch has met that hold no slot, space-separated; absent while there are none.
        They do not fill a slot by themselves (issue #89). */
    inline const juce::Identifier unplacedTaps { "unplacedTaps" };
    inline const juce::Identifier anyTrack { "anyTrack" };   // Placement: Any track (PLAN.md, Placement)

    /** Version hints, see juce::ParameterID: 1 for the first set, 2 for the slots' parameters. */
    inline constexpr int versionHint = 1;
    inline constexpr int slotsVersionHint = 2;

    // Frozen with the IDs: hosts store automation normalised, so no range or step may move.
    inline constexpr float trimRangeDb = 12.0f;
    inline constexpr float dbStep      = 0.1f;

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    /** Every parameter ID in the frozen order, which is also the host's order. */
    const juce::StringArray& allParameterIds();
}

/** Cached raw parameter pointers for lock-free reads on the audio thread. */
struct ParameterRefs
{
    explicit ParameterRefs (juce::AudioProcessorValueTreeState& apvts);

    std::atomic<float>* listen {};
    std::atomic<float>* reference {};
    std::atomic<float>* match {};
    std::atomic<float>* trims[params::maxReferences] {};

    juce::AudioParameterBool* bypass {};
};

} // namespace calcite
