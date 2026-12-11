#include "ui/Header.h"

#include "plugin/PluginProcessor.h"
#include "ui/Texts.h"

namespace mulberry::ui
{

myzel::ui::HeaderConfig headerConfig (MulberryProcessor&)
{
    myzel::ui::HeaderConfig c;
    c.name = "MULBERRY";
    c.productName = "Mulberry";
   #ifdef MULBERRY_VERSION_STRING
    c.version = MULBERRY_VERSION_STRING;
   #endif
    c.bypassId = params::bypass;
    c.bypassTooltip = tips::bypass();
    c.bypassedText = "Bypassed: the echo is off";
    c.activeText = "Echo on";
    c.settingsTooltip = tips::settings();
    c.mixLockLabel = "Lock Mix and Wet";
    c.mixLockOffTooltip = tips::mixLockOff();
    c.mixLockOnTooltip = tips::mixLockOn();
    c.hasViews = true;
    c.startWet = true;
    return c;
}

} // namespace mulberry::ui
