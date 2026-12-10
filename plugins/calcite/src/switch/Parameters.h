#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace calcite
{

namespace params
{
    // Parameter IDs are part of saved state and host automation: never rename (PLAN.md, Parameter IDs).
    inline constexpr auto listen = "listen";
    inline constexpr auto match  = "match";
    inline constexpr auto trim   = "trim";
    inline constexpr auto bypass = "bypass";

    // Saved in sessions: never rename.
    inline constexpr auto stateTag = "CalciteSwitchState";
    inline const juce::Identifier referenceId { "referenceId" };
    inline const juce::Identifier anyTrack { "anyTrack" };   // Placement: Any track (PLAN.md, Placement)

    /** Version hint of every parameter, see juce::ParameterID: 1 for the v1 set. */
    inline constexpr int versionHint = 1;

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
    std::atomic<float>* match {};
    std::atomic<float>* trim {};

    juce::AudioParameterBool* bypass {};
};

} // namespace calcite
