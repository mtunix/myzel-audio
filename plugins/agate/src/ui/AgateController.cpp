#include "ui/AgateController.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Presets.h"
#include "ui/EditorModel.h"
#include "ui/InstrumentBinding.h"

namespace agate::ui
{

AgateController::AgateController (AgateProcessor& p)
    : Controller (p.getPresets(), p.getPresets().manager()), processor (p)
{
}

HelpText AgateController::help (const juce::String& id) const
{
    // The kit's header shows its latency read-out for Agate's voices and memory (src/ui/DESIGN.md, Header).
    const auto& asked = id == "latency" ? juce::String ("voices") : id;
    if (auto h = helpFor (asked); h.title.isNotEmpty())
        return h;
    return Controller::help (asked);
}

float AgateController::step (const juce::String& id) const
{
    // Five cents a notch on Tune (48 semitones of travel), a cent with Shift; half a dB on Volume; one step of Pan.
    auto base = Controller::step (id);
    if (id == params::tune)
        base = 0.05f / 48.0f;
    else if (id == params::volume)
        base = 0.5f / 72.0f;
    else if (id == params::pan)
        base = 1.0f / 200.0f;
    for (const auto& macro : params::macroIds())
        if (id == macro)
            base = 0.01f;

    // A notch always moves the read-out: on a skewed range (Glide, the envelope times near 0) one base step can
    // change nothing shown, so the step grows to the first that does, up or down from here (DESIGN.md, Values).
    auto& p = parameter (id.toRawUTF8());
    const auto at = p.getValue();
    const auto textAt = [&p] (float x) { return p.getText (x, 0); };
    auto needed = base;
    for (const auto direction : { 1.0f, -1.0f })
    {
        const auto to = visibleStep (at, direction * base, textAt);
        if (textAt (to) != textAt (at))
            needed = std::max (needed, std::abs (to - at));
    }
    return needed;
}

juce::String AgateController::voicesText (int active, int polyphony, std::int64_t memoryBytes)
{
    const auto mb = (double) memoryBytes / (1024.0 * 1024.0);
    const auto memory = mb >= 1024.0 ? juce::String (mb / 1024.0, 1) + " GB"
                      : mb >= 10.0   ? juce::String (juce::roundToInt (mb)) + " MB"
                                     : juce::String (mb, 1) + " MB";
    return juce::String (active) + " / " + juce::String (polyphony) + juce::String::fromUTF8 (" \xc2\xb7 ") + memory;
}

juce::String AgateController::voicesText() const
{
    if (model == nullptr)
        return voicesText (0, 64, 0);
    const auto& t = model->telemetry();
    return voicesText (t.activeVoices, t.polyphony, t.memoryBytes);
}

juce::String AgateController::defaultSummary() const
{
    const auto dot = juce::String::fromUTF8 (" \xc2\xb7 ");
    auto s = parameter (params::quality).getCurrentValueAsText();
    if (model == nullptr)
        return s;

    const auto& t = model->telemetry();
    s << dot << juce::String (t.underruns) << (t.underruns == 1 ? " underrun" : " underruns");

    if (model->isLoading())
        s << dot << "loading";
    else if (const auto missing = model->missingSamples(); missing > 0)
        s << dot << juce::String (missing) << (missing == 1 ? " sample missing" : " samples missing");
    else if (! model->sampleLocations().empty())
        s << dot << "all samples found";
    return s;
}

juce::String AgateController::modeSummary() const
{
    return viewSummary.isNotEmpty() ? viewSummary : defaultSummary();
}

void AgateController::undo()
{
    if (model != nullptr)
    {
        model->endGesture();
        model->historyStepped();
    }
    Controller::undo();
}

void AgateController::redo()
{
    if (model != nullptr)
    {
        model->endGesture();
        model->historyStepped();
    }
    Controller::redo();
}

bool AgateController::canUndo()
{
    return (model != nullptr && model->inGesture()) || Controller::canUndo();
}

bool AgateController::canRedo()
{
    return (model == nullptr || ! model->inGesture()) && Controller::canRedo();
}

} // namespace agate::ui
