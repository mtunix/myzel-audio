#pragma once

#include "common/plugin/PresetManager.h"

namespace galena
{

/**
    Galena's presets (PLAN.md, Presets): the sound parameters (params::soundParameterIds, all but
    Delta and Bypass) and the oversampling state (OversamplingState, Settled 28); no lockable mix
    (Galena has none). No factory presets (Settled 16): the list holds Default only.
*/
myzel::plugin::PresetFormat presetFormat();

} // namespace galena
