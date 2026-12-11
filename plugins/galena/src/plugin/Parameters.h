#pragma once

#include "dsp/Modes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <optional>

namespace galena
{

namespace params
{
    // Parameter IDs are part of saved state and host automation: never rename (PLAN.md, Parameter IDs).
    inline constexpr auto input    = "input";
    inline constexpr auto ceiling  = "ceiling";
    inline constexpr auto mode     = "mode";
    inline constexpr auto autoGain = "autoGain";
    inline constexpr auto output   = "output";
    inline constexpr auto delta    = "delta";
    inline constexpr auto bypass   = "bypass";

    // Saved in sessions and preset files: never rename.
    inline constexpr auto stateTag  = "GalenaState";
    inline constexpr auto presetTag = "GalenaPreset";

    /** Version hint of every parameter, see juce::ParameterID: 1 for the v1 set. */
    inline constexpr int versionHint = 1;

    // Ranges and defaults (PLAN.md, Controls), shared by the layout, the DSP and the tests. Frozen
    // with the IDs: hosts store automation normalised, so no range or step may move.
    inline constexpr float inputRangeDb  = 24.0f;
    inline constexpr float ceilingMinDb  = -24.0f;
    inline constexpr float outputRangeDb = 24.0f;
    inline constexpr float dbStep        = 0.1f;

    /** Learn ignores a peak below this: silence sets nothing (PLAN.md, Controls). */
    inline constexpr float learnFloorDb = -60.0f;

    /**
        Learn's Input for a raw input peak (linear): −peak dB rounded down to the 0.1 dB step, so the
        peak lands at 0 dBFS or up to 0.1 dB under it, never over; within ±inputRangeDb; nothing below
        learnFloorDb.
    */
    std::optional<float> inputForPeak (float peak);

    /** Auto Gain's gain on the Input-scaled signal, dB: −Ceiling − Input (PLAN.md, Settled 108). */
    float autoGainDb (float ceilingDb, float inputDb);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::StringArray modeNames();

    /** Every parameter ID in the frozen order (PLAN.md, Parameter IDs), which is also the host's order. */
    const juce::StringArray& allParameterIds();

    /** Parameters that make up the sound (stored in presets, A/B, recorded for undo): all but Delta and Bypass. */
    const juce::StringArray& soundParameterIds();
}

/** Cached raw parameter pointers for lock-free reads on the audio thread. */
struct ParameterRefs
{
    explicit ParameterRefs (juce::AudioProcessorValueTreeState& apvts);

    std::atomic<float>* input {};
    std::atomic<float>* ceiling {};
    std::atomic<float>* mode {};
    std::atomic<float>* autoGain {};
    std::atomic<float>* output {};
    std::atomic<float>* delta {};

    juce::AudioParameterBool* bypass {};
};

} // namespace galena
