#pragma once

#include "common/plugin/UiState.h"

namespace galena::ui::uistate
{

// Galena's own keys inside GalenaProcessor::getUiState(), next to the shared ones (preset, A/B).
// Saved with the session: frozen from 1.0, never rename them or change their types (src/ui/DESIGN.md, UI state keys).
using namespace myzel::plugin::uistate;

inline const juce::Identifier scopeWindow { "scopeWindow" };    // float seconds, 1 … 10, default 3

} // namespace galena::ui::uistate
