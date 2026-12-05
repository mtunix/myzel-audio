#include "plugin/Presets.h"

#include "plugin/OversamplingState.h"
#include "plugin/Parameters.h"

namespace galena
{

myzel::plugin::PresetFormat presetFormat()
{
    myzel::plugin::PresetFormat f;
    f.pluginName = "Galena";
    f.presetType = params::presetTag;
    f.version = 1;
    f.parameterIds = params::soundParameterIds();
    f.stateProperties = OversamplingState::presetProperties();

    // Default sets every parameter and the oversampling state to its default.
    myzel::plugin::FactorySnapshot defaults;
    defaults.name = "Default";
    defaults.category = "Factory";
    f.factory = { defaults };
    return f;
}

} // namespace galena
