#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace spinel::params
{

// Saved in sessions: frozen from 1.0.
inline constexpr auto tightness = "tightness";
inline constexpr auto range = "range";
inline constexpr auto bypass = "bypass";

inline constexpr int versionHint = 1;
inline constexpr float defaultTightness = 80.0f;
inline constexpr std::array<double, 3> rangeSeconds { 0.100, 0.250, 0.500 };
inline constexpr int defaultRange = 1;

/** What the latency holds beside the range: a join's fade, and time to notice a changed double. */
inline constexpr double spareSeconds = 0.040;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/** The samples a double is delayed by at a range choice. */
int latencySamples (int rangeChoice, double sampleRate) noexcept;

} // namespace spinel::params
