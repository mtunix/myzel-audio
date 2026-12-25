#pragma once

#include "common/plugin/PresetManager.h"

namespace basalt
{

/** Basalt's presets (PLAN.md, Presets): every sound parameter, Mix lockable; Listen, Bypass and the latency stay the session's. */
myzel::plugin::PresetFormat presetFormat();

} // namespace basalt
