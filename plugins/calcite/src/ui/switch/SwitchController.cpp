#include "ui/switch/SwitchController.h"

#include "switch/Parameters.h"

namespace calcite::ui
{

wb::HelpText SwitchController::help (const juce::String& id) const
{
    if (id == params::listen)
        return { "Listen", "Mix plays your master; Reference the Tap's track. Space toggles." };
    if (id == "mix")
        return { "Mix", "Your master after the chain, and its loudness. Click to listen." };
    if (id == "reference")
        return { "Reference", "The Tap's track without your chain. Click to listen." };
    if (id == "tap")
        return { "Reference", "Which Calcite Tap to play, by the name set in its window." };
    if (id == params::match)
        return { "Match", "Levels the reference to the mix; the figure is the difference." };
    if (id == params::trim)
        return { "Trim", "Raises or lowers the reference after the match, up to 12 dB." };
    if (id == params::bypass)
        return { "Bypass", "Passes your mix whatever Listen says." };
    if (id == "placement")
        return { "Placement", "Master bus, or Any track (+20 ms)." };
    if (id == "settings")
        return { "Settings", "Theme, window size and help." };

    return Controller::help (id);
}

float SwitchController::step (const juce::String& id) const
{
    if (id == params::trim)
        return params::dbStep / (2.0f * params::trimRangeDb);

    return Controller::step (id);
}

juce::String SwitchController::modeSummary() const
{
    return "LUFS, last 30 s";
}

} // namespace calcite::ui
