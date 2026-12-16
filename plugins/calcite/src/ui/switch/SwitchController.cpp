#include "ui/switch/SwitchController.h"

#include "switch/Parameters.h"

namespace calcite::ui
{

wb::HelpText SwitchController::help (const juce::String& id) const
{
    auto h = texts (id);
    if (h.title.isEmpty())
        return Controller::help (id);
    h.id = id;
    return h;
}

wb::HelpText SwitchController::texts (const juce::String& id) const
{
    if (id == params::listen)
        return { "Listen", "Mix plays your master; Reference a slot's Tap. Arrows step." };
    if (id == params::reference)
        return { "Reference", "The slot Listen plays, Ref 1 to 16." };
    if (id == "mix")
        return { "Mix", "Your master after the chain, and its loudness. Click to listen." };
    if (id == "slot")
        return { "Reference", "A Tap's track without your chain. Click to listen." };
    if (id == "tap")
        return { "Tap", "Which Calcite Tap this slot plays, by its name." };
    if (id == params::match)
        return { "Match", "Levels each reference to the mix; figures are the difference." };
    for (const auto* trim : params::trims)
        if (id == trim)
            return { "Trim", "Raises or lowers this reference after the match, up to 12 dB." };
    if (id == params::bypass)
        return { "Bypass", "Passes your mix whatever Listen says." };
    if (id == "placement")
        return { "Placement", "Master bus, or Any track (+20 ms)." };
    if (id == "settings")
        return { "Settings", "Theme, window size and help." };
    return {};
}

float SwitchController::step (const juce::String& id) const
{
    if (id.startsWith ("trim"))
        return params::dbStep / (2.0f * params::trimRangeDb);

    return Controller::step (id);
}

juce::String SwitchController::modeSummary() const
{
    return "LUFS, last 30 s";
}

} // namespace calcite::ui
