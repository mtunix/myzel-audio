#include "ui/Header.h"

#include "plugin/PluginProcessor.h"
#include "ui/Texts.h"

namespace cerulean::ui
{

myzel::ui::HeaderConfig headerConfig (CeruleanProcessor&)
{
    myzel::ui::HeaderConfig c;
    c.name = "CERULEAN";
    c.productName = "Cerulean";
   #ifdef CERULEAN_VERSION_STRING
    c.version = CERULEAN_VERSION_STRING;
   #endif
    c.bypassId = params::bypass;
    c.bypassTooltip = tips::bypass();
    c.bypassedText = "Bypassed: the reverb is off";
    c.activeText = "Reverb on";
    c.settingsTooltip = tips::settings();
    c.mixLockLabel = "Lock Mix and Wet";
    c.mixLockOffTooltip = tips::mixLockOff();
    c.mixLockOnTooltip = tips::mixLockOn();
    c.hasViews = true;
    c.startWet = true;
    return c;
}

} // namespace cerulean::ui
