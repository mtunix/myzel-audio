#include "tap/TapProcessor.h"

// Entry point used by the JUCE format wrappers (VST3, LV2, CLAP).
// Kept out of CalciteTapShared so the test executable doesn't need plugin defines.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new calcite::TapProcessor();
}
