#include "ui/InstrumentBinding.h"

#include "common/plugin/TypedNumber.h"

namespace agate::ui
{

InstrumentBinding::InstrumentBinding (EditorModel& m, Spec s) : model (m), spec (std::move (s)) {}

float InstrumentBinding::value() const
{
    return spec.get (model).value_or (spec.defaultValue);
}

HelpText InstrumentBinding::help() const
{
    return helpFor (spec.helpId);
}

float InstrumentBinding::position() const
{
    return spec.range.convertTo0to1 (spec.range.snapToLegalValue (value()));
}

float InstrumentBinding::valueAt (float travel) const
{
    return spec.range.snapToLegalValue (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, travel)));
}

float InstrumentBinding::stepFrom (float p, float travel) const
{
    return visibleStep (p, travel, [this] (float t) { return spec.format (valueAt (t)); });
}

float InstrumentBinding::defaultPosition() const
{
    return spec.range.convertTo0to1 (spec.defaultValue);
}

void InstrumentBinding::begin()
{
    model.beginGesture (spec.editName);
}

void InstrumentBinding::setPosition (float travel)
{
    const auto v = valueAt (travel);
    if (model.inGesture())
        model.gestureEdit ([this, v] (engine::Instrument& i) { spec.set (model, i, v); });
    else
        model.edit (spec.editName, [this, v] (engine::Instrument& i) { spec.set (model, i, v); });
}

void InstrumentBinding::end()
{
    model.endGesture();
}

juce::String InstrumentBinding::text() const
{
    return spec.format (value());
}

juce::String InstrumentBinding::shortText() const
{
    return spec.shortFormat != nullptr ? spec.shortFormat (value()) : text();
}

void InstrumentBinding::setFromText (const juce::String& t)
{
    const auto write = [this] (float v)
    {
        v = spec.range.snapToLegalValue (juce::jlimit (spec.range.start, spec.range.end, v));
        model.edit (spec.editName, [this, v] (engine::Instrument& i) { spec.set (model, i, v); });
    };
    if (spec.parse != nullptr)
    {
        if (const auto v = spec.parse (t))
            write (*v);
        return;
    }

    // The typed number in the read-out's unit (a time's ms or s as shown now).
    const auto cleaned = withShownUnit (myzel::plugin::plainNumber (t).trim(), text());
    if (! cleaned.containsAnyOf ("0123456789"))
        return;

    auto v = cleaned.getFloatValue();
    if (cleaned.endsWithIgnoreCase ("ms"))
        v /= 1000.0f;
    write (v);
}

//==============================================================================
ScopedBinding::ScopedBinding (EditorModel& m, ValueBinding* i, ValueBinding* g, ValueBinding* z)
    : model (m), instrumentBinding (i), groupBinding (g), zoneBinding (z)
{
    jassert (instrumentBinding != nullptr || groupBinding != nullptr || zoneBinding != nullptr);
}

ValueBinding* ScopedBinding::forScope() const
{
    switch (model.scope())
    {
        case engine::UiScope::group: return groupBinding;
        case engine::UiScope::zone:  return zoneBinding;
        case engine::UiScope::instrument: break;
    }
    return instrumentBinding;
}

bool ScopedBinding::editsAtScope() const
{
    auto* b = forScope();
    if (b == nullptr)
        return false;
    if (auto* ib = dynamic_cast<InstrumentBinding*> (b))
        return ib->available();
    return true;
}

ValueBinding& ScopedBinding::active() const
{
    if (auto* b = forScope())
        return *b;
    if (instrumentBinding != nullptr)
        return *instrumentBinding;
    return groupBinding != nullptr ? *groupBinding : *zoneBinding;
}

//==============================================================================
std::vector<engine::Group*> scopeGroups (EditorModel& model, engine::Instrument& instrument)
{
    std::vector<engine::Group*> out;
    for (const auto& id : model.selectedGroups())
        for (auto& g : instrument.groups)
            if (g.id == id)
                out.push_back (&g);

    if (out.empty())
        if (const auto* focus = model.focusGroup())
            for (auto& g : instrument.groups)
                if (g.id == focus->id)
                    out.push_back (&g);
    return out;
}

std::vector<engine::Zone*> scopeZones (EditorModel& model, engine::Instrument& instrument)
{
    std::vector<engine::Zone*> out;
    for (const auto& id : model.selectedZones())
        for (auto& g : instrument.groups)
            for (auto& z : g.zones)
                if (z.id == id)
                    out.push_back (&z);
    return out;
}

juce::String signedText (float value, int decimals, const juce::String& unit)
{
    const auto v = std::abs (value) < 0.5f * std::pow (10.0f, (float) -decimals) ? 0.0f : value;
    // juce::String (x, 0) prints every digit, so whole numbers are rounded here.
    auto s = decimals <= 0 ? juce::String (juce::roundToInt (std::abs (v))) : juce::String (std::abs (v), decimals);
    s = (v > 0.0f ? "+" : v < 0.0f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String()) + s;
    return unit.isEmpty() ? s : s + " " + unit;
}

float visibleStep (float position, float travel, const std::function<juce::String (float)>& textAt)
{
    if (juce::exactlyEqual (travel, 0.0f))
        return position;

    const auto shown = textAt (position);
    auto t = travel;
    for (int i = 0; i < 24; ++i)
    {
        const auto p = juce::jlimit (0.0f, 1.0f, position + t);
        if (p <= 0.0f || p >= 1.0f || textAt (p) != shown)
            return p;
        t *= 2.0f;
    }
    return juce::jlimit (0.0f, 1.0f, position + t);
}

juce::String withShownUnit (const juce::String& typed, const juce::String& shown)
{
    if (typed.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ").isNotEmpty())
        return typed;
    for (const auto* unit : { " ms", " s" })
        if (shown.endsWith (unit))
            return typed.trim() + unit;
    return typed;
}

juce::String secondsText (float seconds)
{
    const auto sign = seconds < 0.0f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String();
    const auto s = std::abs (seconds);
    if (s < 1.0f)
        return sign + juce::String (juce::roundToInt (s * 1000.0f)) + " ms";
    return sign + juce::String (s, 2) + " s";
}

} // namespace agate::ui
