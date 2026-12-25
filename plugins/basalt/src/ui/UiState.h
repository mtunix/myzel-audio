#pragma once

#include "common/plugin/UiState.h"

namespace basalt::ui::uistate
{

// Basalt's own keys inside BasaltProcessor::getUiState(), next to the shared ones (preset, A/B).
// Saved with the session: never rename them or change their types (DESIGN.md, UI state keys).
using namespace myzel::plugin::uistate;

inline const juce::Identifier timelineZoom { "timelineZoom" };   // float seconds, 2 … 10, default 6
inline const juce::Identifier levelsShown  { "levelsShown" };    // bool, default true: the level histogram
inline const juce::Identifier keyEqShown   { "keyEqShown" };     // bool, default false: the key EQ in the curve's place
inline const juce::Identifier advancedOpen { "advancedOpen" };   // bool, default false: the Advanced row

} // namespace basalt::ui::uistate
