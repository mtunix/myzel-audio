#include "ui/views/mod/ModMenus.h"

#include "plugin/Parameters.h"
#include "ui/UiState.h"
#include "ui/views/mod/EnvelopeEditor.h"
#include "ui/views/mod/LfoEditor.h"
#include "ui/views/mod/ModSlots.h"
#include "ui/views/mod/ModText.h"

namespace agate::ui
{

using engine::ModTarget;

engine::ModTarget modTargetFor (const juce::String& id)
{
    static const std::pair<const char*, ModTarget> map[] {
        { params::tune, ModTarget::pitch },           { "zoneFine", ModTarget::pitch },
        { params::glide, ModTarget::glide },
        { params::filter1Cutoff, ModTarget::filter1Cutoff }, { params::filter2Cutoff, ModTarget::filter2Cutoff },
        { params::filter1Resonance, ModTarget::filter1Resonance }, { params::filter2Resonance, ModTarget::filter2Resonance },
        { "offsetCutoff", ModTarget::filter1Cutoff }, { "offsetResonance", ModTarget::filter1Resonance },
        { "drive", ModTarget::drive },                { "offsetDrive", ModTarget::drive },
        { params::ampAttack, ModTarget::env1Attack }, { "offsetAttack", ModTarget::env1Attack },
        { params::ampDecay, ModTarget::env1Decay },   { "offsetDecay", ModTarget::env1Decay },
        { params::ampSustain, ModTarget::env1Sustain }, { "offsetSustain", ModTarget::env1Sustain },
        { params::ampRelease, ModTarget::env1Release }, { "offsetRelease", ModTarget::env1Release },
        { params::volume, ModTarget::volume },        { "groupLevel", ModTarget::volume }, { "zoneLevel", ModTarget::volume },
        { params::pan, ModTarget::pan },              { "groupPan", ModTarget::pan },      { "zonePan", ModTarget::pan },
        { "waveTune", ModTarget::pitch },             { "waveLevel", ModTarget::volume },  { "wavePan", ModTarget::pan },
    };

    for (const auto& [name, target] : map)
        if (id == name)
            return target;
    return ModTarget::none;
}

engine::ModTarget modTargetFor (const juce::String& id, const juce::Component& control)
{
    if (const auto* page = control.findParentComponentOfClass<mod::EnvelopePage>(); page != nullptr && id.startsWith ("modEnv"))
    {
        // The targets run delay, attack, hold, decay, release per envelope; the sustains follow the fifteen times.
        static const char* stages[] { "modEnvDelay", "modEnvAttack", "modEnvHold", "modEnvDecay", "modEnvRelease" };
        const auto e = page->envelope();
        for (int s = 0; s < 5; ++s)
            if (id == stages[s])
                return (ModTarget) ((int) ModTarget::env1Delay + e * 5 + s);
        if (id == "modEnvSustain")
            return (ModTarget) ((int) ModTarget::env1Sustain + e);
        return ModTarget::none;
    }
    if (const auto* page = control.findParentComponentOfClass<mod::LfoPage>(); page != nullptr && id == "modLfoRate")
        return (ModTarget) ((int) ModTarget::lfo1Rate + page->index());
    return modTargetFor (id);
}

bool addModulation (EditorModel& model, ModTarget target, engine::ModSource source, int sourceNumber, const juce::String& scopeGroupId)
{
    if (target == ModTarget::none)
        return false;

    engine::MatrixSlot slot;
    slot.scopeGroupId = scopeGroupId;
    slot.target = target;
    slot.source.source = source;
    slot.source.number = sourceNumber;
    const auto id = mod::addSlot (model, &slot, "Add modulation");
    if (id.isEmpty())
        return false;

    model.setUiValue (uistate::modSlot, id);
    model.setView (engine::UiView::mod);
    return true;
}

juce::String modulationScopeGroup (const EditorModel& model)
{
    if (model.scope() == engine::UiScope::instrument)
        return {};
    const auto* group = model.focusGroup();
    return group != nullptr ? group->id : juce::String();
}

juce::PopupMenu::Item modulationItem (const EditorModel& model, ModTarget target, const juce::String& scopeGroupId, int itemId)
{
    auto text = "Add modulation to " + mod::targetName (target);
    if (const auto* group = scopeGroupId.isNotEmpty() ? model.findGroup (scopeGroupId) : nullptr)
        text << " in " << group->name;

    juce::PopupMenu::Item item (text);
    item.itemID = itemId;
    item.isEnabled = (int) model.instrument().matrix.size() < engine::numMatrixSlots;
    return item;
}

void addModulationItem (juce::PopupMenu& menu, const EditorModel& model, ModTarget target, int itemId)
{
    if (target != ModTarget::none)
        menu.addItem (modulationItem (model, target, {}, itemId));
}

} // namespace agate::ui
