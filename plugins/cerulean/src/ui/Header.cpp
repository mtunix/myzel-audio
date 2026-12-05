#include "ui/Header.h"

#include "plugin/PluginProcessor.h"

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
    c.bypassTooltip = "Bypass the reverb. With Trails on, the tail rings out naturally.";
    c.bypassedText = "Bypassed: the reverb is off";
    c.activeText = "Reverb on";
    c.settingsTooltip = "Mix lock and window size.";
    c.mixLockLabel = "Lock Mix and Wet";
    c.mixLockOffTooltip = "Keep Mix and Wet as they are when you change presets or switch A/B. Useful on a send.";
    c.mixLockOnTooltip = "Mix and Wet are locked: presets and A/B won't change them. Click to unlock.";
    c.hasViews = true;
    return c;
}

} // namespace cerulean::ui
