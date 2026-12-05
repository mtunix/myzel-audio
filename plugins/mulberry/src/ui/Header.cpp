#include "ui/Header.h"

#include "plugin/PluginProcessor.h"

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
    c.bypassTooltip = "Bypass the echo. With Trails on, the echoes ring out naturally.";
    c.bypassedText = "Bypassed: the echo is off";
    c.activeText = "Echo on";
    c.settingsTooltip = "Mix lock and window size.";
    c.mixLockLabel = "Lock Mix and Wet";
    c.mixLockOffTooltip = "Keep Mix and Wet as they are when you change presets or switch A/B. Useful on a send.";
    c.mixLockOnTooltip = "Mix and Wet are locked: presets and A/B won't change them. Click to unlock.";
    c.hasViews = true;
    return c;
}

} // namespace mulberry::ui
