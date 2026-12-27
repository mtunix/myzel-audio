#include "ui/views/mod/ModSlots.h"

#include "common/plugin/TypedNumber.h"
#include "common/ui/workbench/EditorShell.h"
#include "dsp/engine/InstrumentModel.h"
#include "ui/AgateController.h"
#include "ui/Help.h"
#include "ui/InstrumentBinding.h"
#include "ui/views/mod/ModText.h"

namespace agate::ui::mod
{

const engine::MatrixSlot* findSlot (const engine::Instrument& instrument, const juce::String& id)
{
    for (const auto& m : instrument.matrix)
        if (m.id == id)
            return &m;
    return nullptr;
}

engine::MatrixSlot* findSlot (engine::Instrument& instrument, const juce::String& id)
{
    for (auto& m : instrument.matrix)
        if (m.id == id)
            return &m;
    return nullptr;
}

int slotIndex (const engine::Instrument& instrument, const juce::String& id)
{
    for (size_t i = 0; i < instrument.matrix.size(); ++i)
        if (instrument.matrix[i].id == id)
            return (int) i;
    return -1;
}

bool editSlot (EditorModel& model, const juce::String& id, const juce::String& stepName, const std::function<void (engine::MatrixSlot&)>& change)
{
    if (findSlot (model.instrument(), id) == nullptr)
        return false;
    return model.edit (stepName, [&] (engine::Instrument& i)
    {
        if (auto* m = findSlot (i, id))
            change (*m);
    });
}

juce::String addSlot (EditorModel& model, const engine::MatrixSlot* copyOf, const juce::String& stepName)
{
    if ((int) model.instrument().matrix.size() >= engine::numMatrixSlots)
    {
        model.controller().flash ("Matrix full", "The matrix holds 24 slots; clear one to add another.");
        return {};
    }

    juce::String added;
    const auto copiedId = copyOf != nullptr ? copyOf->id : juce::String();
    model.edit (stepName, [&] (engine::Instrument& i)
    {
        juce::Random random;
        engine::MatrixSlot slot;
        auto at = i.matrix.end();
        if (copyOf != nullptr)
        {
            slot = *copyOf;
            slot.unknown = {};
            for (auto it = i.matrix.begin(); it != i.matrix.end(); ++it)
                if (it->id == copiedId)
                    at = it + 1;
        }
        slot.id = engine::drawId (engine::IdKind::slot, random, [&i] (const juce::String& candidate) { return findSlot (i, candidate) != nullptr; });
        slot.handle = engine::newHandle();
        added = slot.id;
        i.matrix.insert (at, std::move (slot));
    });
    return added;
}

bool clearSlot (EditorModel& model, const juce::String& id)
{
    if (findSlot (model.instrument(), id) == nullptr)
        return false;
    return model.edit ("Clear modulation slot", [&] (engine::Instrument& i)
    {
        i.matrix.erase (std::remove_if (i.matrix.begin(), i.matrix.end(), [&] (const auto& m) { return m.id == id; }), i.matrix.end());
    });
}

int slotsUsing (const engine::Instrument& instrument, engine::ModSource source)
{
    int n = 0;
    for (const auto& m : instrument.matrix)
        if (m.source.source == source || m.via.source == source)
            ++n;
    return n;
}

//==============================================================================
SlotAmountBinding::SlotAmountBinding (EditorModel& m, juce::String slotId, bool atViaMin) : model (m), id (std::move (slotId)), viaMin (atViaMin) {}

engine::ModTarget SlotAmountBinding::target() const
{
    const auto* m = findSlot (model.instrument(), id);
    return m != nullptr ? m->target : engine::ModTarget::none;
}

float SlotAmountBinding::amount() const
{
    const auto* m = findSlot (model.instrument(), id);
    return m == nullptr ? 0.0f : viaMin ? m->amountAtViaMin : m->amount;
}

myzel::workbench::HelpText SlotAmountBinding::help() const
{
    return helpFor (viaMin ? "modViaAmount" : "modAmount");
}

float SlotAmountBinding::position() const
{
    return amountToTravel (target(), amount());
}

void SlotAmountBinding::begin()
{
    model.beginGesture (viaMin ? "Set modulation amount at Via minimum" : "Set modulation amount");
}

void SlotAmountBinding::write (float a)
{
    const auto limit = engine::infoOf (target()).amountLimit;
    a = juce::jlimit (-limit, limit, a);
    const auto change = [this, a] (engine::Instrument& i)
    {
        if (auto* m = findSlot (i, id))
            (viaMin ? m->amountAtViaMin : m->amount) = a;
    };

    if (model.inGesture())
        model.gestureEdit (change);
    else
        model.edit (viaMin ? "Set modulation amount at Via minimum" : "Set modulation amount", change);
}

void SlotAmountBinding::setPosition (float travel)
{
    write (travelToAmount (target(), travel));
}

float SlotAmountBinding::stepFrom (float p, float travel) const
{
    const auto t = target();
    return visibleStep (p, travel, [t] (float x) { return amountText (t, travelToAmount (t, x)); });
}

void SlotAmountBinding::end()
{
    model.endGesture();
}

juce::String SlotAmountBinding::text() const
{
    return amountText (target(), amount());
}

void SlotAmountBinding::setFromText (const juce::String& typed)
{
    if (const auto a = parseAmount (target(), typed))
    {
        model.endGesture();
        write (*a);
    }
}

//==============================================================================
VoiceValueBinding::VoiceValueBinding (EditorModel& m, Spec s) : model (m), spec (std::move (s)) {}

myzel::workbench::HelpText VoiceValueBinding::help() const
{
    return helpFor (spec.helpId);
}

float VoiceValueBinding::position() const
{
    return spec.range.convertTo0to1 (juce::jlimit (spec.range.start, spec.range.end, value()));
}

void VoiceValueBinding::write (float v)
{
    v = spec.range.snapToLegalValue (juce::jlimit (spec.range.start, spec.range.end, v));
    const auto change = [this, v] (engine::Instrument& i) { spec.set (i, v); };
    if (model.inGesture())
        model.gestureEdit (change);
    else
        model.edit (spec.editName, change);
}

void VoiceValueBinding::setPosition (float travel)
{
    write (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, travel)));
}

float VoiceValueBinding::stepFrom (float p, float travel) const
{
    return visibleStep (p, travel, [this] (float t)
                        { return spec.format (spec.range.snapToLegalValue (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, t)))); });
}

void VoiceValueBinding::setFromText (const juce::String& typed)
{
    const auto v = spec.parse != nullptr ? spec.parse (withShownUnit (typed, text())) : std::nullopt;
    if (v.has_value())
    {
        model.endGesture();
        write (*v);
    }
}

//==============================================================================
void showActionMenu (juce::Component& at, std::shared_ptr<ActionMenu> menu)
{
    juce::Component::SafePointer<juce::Component> safe (&at);
    const auto run = [safe, menu] (int item)
    {
        if (safe != nullptr && item > 0)
            menu->run (item);
    };

    if (auto* shell = at.findParentComponentOfClass<myzel::workbench::EditorShell>())
        shell->showMenu (at, menu->menu, run);
    else
        myzel::workbench::openMenu (menu->menu, juce::PopupMenu::Options().withTargetComponent (&at), run);
}

namespace
{
    juce::String typedText (const juce::String& t)
    {
        return myzel::plugin::plainNumber (t).trim().toLowerCase();
    }

    std::optional<float> firstNumber (const juce::String& s)
    {
        const auto at = s.indexOfAnyOf ("+-.0123456789");
        if (at < 0 || ! s.containsAnyOf ("0123456789"))
            return std::nullopt;
        const auto v = s.substring (at).getFloatValue();
        return std::isfinite (v) ? std::optional<float> (v) : std::nullopt;
    }
}

std::optional<float> parseSeconds (const juce::String& typed)
{
    const auto s = typedText (typed);
    auto v = firstNumber (s);
    if (v.has_value() && s.endsWith ("ms"))
        *v /= 1000.0f;
    return v;
}

std::optional<float> parsePercent (const juce::String& typed)
{
    const auto v = firstNumber (typedText (typed));
    return v.has_value() ? std::optional<float> (*v / 100.0f) : std::nullopt;
}

std::optional<float> parseCurve (const juce::String& typed)
{
    const auto s = typedText (typed);
    if (s.startsWith ("lin"))
        return 0.0f;
    auto v = firstNumber (s);
    if (! v.has_value())
        return std::nullopt;
    // "Fast 40" and "40" are 40 % fast; a bare fraction (−0.4) is the curve itself.
    auto c = std::abs (*v) > 1.0f || s.contains ("%") || s.startsWith ("fast") || s.startsWith ("slow") ? *v / 100.0f : *v;
    if (s.startsWith ("slow"))
        c = -std::abs (c);
    else if (s.startsWith ("fast"))
        c = std::abs (c);
    return juce::jlimit (-1.0f, 1.0f, c);
}

juce::String curveText (float c)
{
    const auto pct = juce::roundToInt (std::abs (c) * 100.0f);
    if (pct == 0)
        return "Linear";
    return (c > 0.0f ? "Fast " : "Slow ") + juce::String (pct) + " %";
}

} // namespace agate::ui::mod
