#include "ui/Header.h"

#include "plugin/PluginProcessor.h"
#include "ui/Texts.h"

namespace viridian::ui
{

myzel::ui::HeaderConfig headerConfig (ViridianProcessor&)
{
    myzel::ui::HeaderConfig c;
    c.name = "VIRIDIAN";
    c.productName = "Viridian";
   #ifdef VIRIDIAN_VERSION_STRING
    c.version = VIRIDIAN_VERSION_STRING;
   #endif
    c.bypassId = params::bypass;
    c.bypassTooltip = tips::bypass();
    c.bypassedText = "Bypassed: the EQ is off";
    c.activeText = "EQ on";
    c.settingsTooltip = tips::settings();
    c.hasViews = true;
    return c;
}

} // namespace viridian::ui
