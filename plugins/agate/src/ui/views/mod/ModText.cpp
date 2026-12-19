#include "ui/views/mod/ModText.h"

#include "ui/InstrumentBinding.h"

#include <cmath>

namespace agate::ui::mod
{

using engine::ModSource;
using engine::ModTarget;
using engine::TargetUnit;

namespace
{
    const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");
    const juce::String times = juce::String::fromUTF8 ("\xc3\x97");

    juce::String cleaned (const juce::String& text)
    {
        return text.replace (minus, "-").replace (",", ".").trim();
    }

    bool hasNumber (const juce::String& s) { return s.containsAnyOf ("0123456789"); }

    /** The first number in the text, its sign included ("R 50" gives 50, "-6 dB" −6). */
    float numberIn (const juce::String& s)
    {
        const auto at = s.indexOfAnyOf ("+-.0123456789");
        return at < 0 ? 0.0f : s.substring (at).getFloatValue();
    }
}

juce::String sourceName (ModSource s, int number, const engine::Instrument& instrument)
{
    switch (s)
    {
        case ModSource::none:            return "No source";
        case ModSource::velocity:        return "Velocity";
        case ModSource::releaseVelocity: return "Release velocity";
        case ModSource::key:             return "Key";
        case ModSource::random:          return "Random";
        case ModSource::env1:            return "Env 1";
        case ModSource::env2:            return "Env 2";
        case ModSource::env3:            return "Env 3";
        case ModSource::lfo1:            return "LFO 1";
        case ModSource::lfo2:            return "LFO 2";
        case ModSource::lfo3:            return "LFO 3";
        case ModSource::lfo4:            return "LFO 4";
        case ModSource::bend:            return "Pitch bend";
        case ModSource::modWheel:        return "Mod wheel";
        case ModSource::aftertouch:      return "Aftertouch";
        case ModSource::notePressure:    return "Note pressure";
        case ModSource::noteSlide:       return "Note slide";
        case ModSource::noteExpression:  return "Note expression";
        case ModSource::noteVibrato:     return "Note vibrato";
        case ModSource::cc:              return "CC " + juce::String (juce::jlimit (0, 127, number));
        case ModSource::constant:        return "Constant";
        case ModSource::macro:
        {
            const auto n = juce::jlimit (1, engine::numMacros, number);
            const auto& name = instrument.macroNames[(size_t) n - 1];
            const auto plain = "Macro " + juce::String (n);
            return name.isEmpty() || name == plain ? plain : plain + juce::String::fromUTF8 (" \xc2\xb7 ") + name;
        }
    }
    return "No source";
}

juce::String targetName (ModTarget t)
{
    static const std::pair<ModTarget, const char*> named[] {
        { ModTarget::pitch, "Pitch" },                       { ModTarget::sampleSelect, "Sample select" },
        { ModTarget::sampleStart, "Sample start" },          { ModTarget::loopPosition, "Loop position" },
        { ModTarget::loopLength, "Loop length" },            { ModTarget::filter1Cutoff, "Filter 1 cutoff" },
        { ModTarget::filter2Cutoff, "Filter 2 cutoff" },     { ModTarget::filter1Resonance, "Filter 1 resonance" },
        { ModTarget::filter2Resonance, "Filter 2 resonance" }, { ModTarget::drive, "Drive" },
        { ModTarget::blend, "Filter blend" },                { ModTarget::level, "Amp level" },
        { ModTarget::volume, "Volume" },                     { ModTarget::pan, "Pan" },
        { ModTarget::glide, "Glide" },                       { ModTarget::flexSpeed, "Flex speed" },
    };
    for (const auto& [target, name] : named)
        if (target == t)
            return name;

    const auto i = (int) t;
    if (i >= (int) ModTarget::lfo1Rate && i <= (int) ModTarget::lfo4Rate)
        return "LFO " + juce::String (i - (int) ModTarget::lfo1Rate + 1) + " rate";
    if (i >= (int) ModTarget::lfo1Depth && i <= (int) ModTarget::lfo4Depth)
        return "LFO " + juce::String (i - (int) ModTarget::lfo1Depth + 1) + " depth";
    if (i >= (int) ModTarget::env1Delay && i <= (int) ModTarget::env3Release)
    {
        static const char* stages[] { "delay", "attack", "hold", "decay", "release" };
        const auto k = i - (int) ModTarget::env1Delay;
        return "Env " + juce::String (k / 5 + 1) + " " + stages[k % 5];
    }
    if (i >= (int) ModTarget::env1Sustain && i <= (int) ModTarget::env3Sustain)
        return "Env " + juce::String (i - (int) ModTarget::env1Sustain + 1) + " sustain";
    return "No target";
}

juce::String unitName (ModTarget t)
{
    switch (engine::infoOf (t).unit)
    {
        case TargetUnit::semitones:     return "st";
        case TargetUnit::velocitySteps: return "vel";
        case TargetUnit::loopLengths:   return "loops";
        case TargetUnit::octaves:       return times;
        case TargetUnit::decibels:      return "dB";
        case TargetUnit::pan:           return "L/R";
        case TargetUnit::reachFraction:
        case TargetUnit::unit:
        case TargetUnit::gainFactor:    return "%";
        case TargetUnit::none:          break;
    }
    return {};
}

juce::String amountText (ModTarget t, float a)
{
    switch (engine::infoOf (t).unit)
    {
        case TargetUnit::semitones:
            if (t == ModTarget::pitch && std::abs (a) < 1.0f)
                return signedText (a * 100.0f, 0, "ct");
            return signedText (a, t == ModTarget::pitch ? 2 : 1, "st");
        case TargetUnit::velocitySteps: return signedText ((float) juce::roundToInt (a), 0, "vel");
        case TargetUnit::loopLengths:   return signedText (a, 2, "loops");
        case TargetUnit::decibels:      return signedText (a, 1, "dB");
        case TargetUnit::reachFraction:
        case TargetUnit::unit:
        case TargetUnit::gainFactor:    return signedText (a * 100.0f, 0, "%");
        case TargetUnit::octaves:
        {
            const auto factor = std::pow (2.0f, a);
            return times + juce::String (factor, factor < 10.0f ? 2 : 1);
        }
        case TargetUnit::pan:
        {
            const auto v = juce::roundToInt (a * 100.0f);
            return v == 0 ? juce::String ("C") : (v < 0 ? "L " : "R ") + juce::String (std::abs (v));
        }
        case TargetUnit::none: break;
    }
    return signedText (a, 2, {});
}

std::optional<float> parseAmount (ModTarget t, const juce::String& typed)
{
    const auto s = cleaned (typed);
    if (! hasNumber (s))
        return s.equalsIgnoreCase ("c") && engine::infoOf (t).unit == TargetUnit::pan ? std::optional<float> (0.0f) : std::nullopt;

    const auto lower = s.toLowerCase();
    auto v = numberIn (s);
    std::optional<float> amount;

    switch (engine::infoOf (t).unit)
    {
        case TargetUnit::semitones:
            amount = lower.endsWith ("ct") || lower.endsWith ("cent") || lower.endsWith ("cents") ? v / 100.0f : v;
            break;
        case TargetUnit::octaves:
            if (lower.contains ("oct"))
                amount = v;
            else if (v > 0.0f)
                amount = std::log2 (v);
            break;
        case TargetUnit::pan:
            if (lower.startsWith ("l"))
                v = -std::abs (v);
            else if (lower.startsWith ("r"))
                v = std::abs (v);
            amount = v / 100.0f;
            break;
        case TargetUnit::reachFraction:
        case TargetUnit::unit:
        case TargetUnit::gainFactor:
            amount = v / 100.0f;
            break;
        case TargetUnit::velocitySteps:
        case TargetUnit::loopLengths:
        case TargetUnit::decibels:
        case TargetUnit::none:
            amount = v;
            break;
    }

    if (! amount.has_value() || ! std::isfinite (*amount))
        return std::nullopt;
    const auto limit = amountLimit (t);
    return juce::jlimit (-limit, limit, *amount);
}

float amountLimit (ModTarget t)
{
    return std::max (1.0f, engine::infoOf (t).amountLimit);
}

float amountToTravel (ModTarget t, float amount)
{
    const auto x = juce::jlimit (-1.0f, 1.0f, amount / amountLimit (t));
    return 0.5f + 0.5f * (x < 0.0f ? -1.0f : 1.0f) * std::sqrt (std::abs (x));
}

float travelToAmount (ModTarget t, float travel)
{
    const auto x = 2.0f * juce::jlimit (0.0f, 1.0f, travel) - 1.0f;
    return x * std::abs (x) * amountLimit (t);
}

float carryAmount (ModTarget from, ModTarget to, float amount)
{
    return travelToAmount (to, amountToTravel (from, amount));
}

juce::String curveName (engine::CurvePreset c)
{
    switch (c)
    {
        case engine::CurvePreset::linear:    return "Linear";
        case engine::CurvePreset::slowStart: return "Slow start";
        case engine::CurvePreset::fastStart: return "Fast start";
        case engine::CurvePreset::step:      return "Switch";
    }
    return "Linear";
}

juce::String shapeName (engine::LfoShape s)
{
    switch (s)
    {
        case engine::LfoShape::sine:         return "Sine";
        case engine::LfoShape::triangle:     return "Triangle";
        case engine::LfoShape::sawUp:        return "Saw up";
        case engine::LfoShape::sawDown:      return "Saw down";
        case engine::LfoShape::square:       return "Square";
        case engine::LfoShape::sampleHold:   return "Sample and hold";
        case engine::LfoShape::smoothRandom: return "Smooth random";
    }
    return "Sine";
}

juce::String noteValueText (const engine::NoteValue& v)
{
    static const char* names[] { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
    const auto bars = (int) v.division <= (int) engine::SyncDivision::bar1;
    const juce::String base = names[(size_t) v.division];
    switch (v.feel)
    {
        case engine::SyncFeel::dotted:  return base + (bars ? " dotted" : ".");
        case engine::SyncFeel::triplet: return base + (bars ? " triplet" : "T");
        case engine::SyncFeel::straight: break;
    }
    return base;
}

const std::vector<engine::NoteValue>& noteValues()
{
    static const auto list = []
    {
        std::vector<engine::NoteValue> values;
        for (int d = 0; d <= (int) engine::SyncDivision::sixtyFourth; ++d)
            for (auto feel : { engine::SyncFeel::straight, engine::SyncFeel::dotted, engine::SyncFeel::triplet })
                values.push_back ({ (engine::SyncDivision) d, feel });
        std::stable_sort (values.begin(), values.end(), [] (const auto& a, const auto& b) { return a.beats() > b.beats(); });
        return values;
    }();
    return list;
}

float shapedSource (const engine::MatrixSlot::Source& src, float x)
{
    const auto bipolar = engine::infoOf (src.source).bipolar;
    const auto magnitude = std::abs (x);
    float y = magnitude;

    if (! src.points.empty())
    {
        // The breakpoints' x runs over 0 … 127 for a MIDI-valued source, −1 … 1 for a bipolar one (engine NOTES, Mod matrix).
        const auto midi = ! bipolar && src.points.back().first > 1.0f;
        const auto px = bipolar ? x : midi ? x * 127.0f : x;
        y = src.points.front().second;
        for (size_t i = 1; i < src.points.size(); ++i)
        {
            const auto& [x0, y0] = src.points[i - 1];
            const auto& [x1, y1] = src.points[i];
            if (px <= x1 || i + 1 == src.points.size())
            {
                const auto u = x1 > x0 ? juce::jlimit (0.0f, 1.0f, (px - x0) / (x1 - x0)) : 1.0f;
                y = y0 + (y1 - y0) * u;
                break;
            }
        }
        if (bipolar)
            return src.invert ? -y : y;
        return src.invert ? 1.0f - y : y;
    }

    switch (src.curve)
    {
        case engine::CurvePreset::linear:    break;
        case engine::CurvePreset::slowStart: y = magnitude * magnitude; break;
        case engine::CurvePreset::fastStart: y = 1.0f - (1.0f - magnitude) * (1.0f - magnitude); break;
        case engine::CurvePreset::step:      y = magnitude >= 0.5f ? 1.0f : 0.0f; break;
    }
    if (bipolar && x < 0.0f)
        y = -y;
    if (src.invert)
        y = bipolar ? -y : 1.0f - y;
    return y;
}

//==============================================================================
int ActionMenu::add (juce::PopupMenu& into, const juce::String& text, std::function<void()> action, bool enabled, bool ticked)
{
    actions.push_back (std::move (action));
    const auto id = (int) actions.size();
    into.addItem (id, text, enabled, ticked);
    return id;
}

void ActionMenu::run (int itemId) const
{
    if (itemId >= 1 && itemId <= (int) actions.size() && actions[(size_t) itemId - 1] != nullptr)
        actions[(size_t) itemId - 1]();
}

void addSourceItems (ActionMenu& m, juce::PopupMenu& into, const engine::Instrument& instrument, ModSource current, int currentNumber,
                     const std::function<void (ModSource, int)>& choose)
{
    const auto item = [&] (juce::PopupMenu& menu, ModSource s, int number = 0)
    {
        const auto ticked = s == current && (s != ModSource::cc && s != ModSource::macro ? true : number == currentNumber);
        m.add (menu, sourceName (s, number, instrument), [choose, s, number] { choose (s, number); }, true, ticked);
    };

    for (auto s : { ModSource::velocity, ModSource::releaseVelocity, ModSource::key, ModSource::random })
        item (into, s);
    into.addSeparator();
    for (auto s : { ModSource::env1, ModSource::env2, ModSource::env3, ModSource::lfo1, ModSource::lfo2, ModSource::lfo3, ModSource::lfo4 })
        item (into, s);
    into.addSeparator();
    for (auto s : { ModSource::bend, ModSource::modWheel, ModSource::aftertouch, ModSource::notePressure, ModSource::noteSlide,
                    ModSource::noteExpression, ModSource::noteVibrato })
        item (into, s);

    juce::PopupMenu macros;
    for (int n = 1; n <= engine::numMacros; ++n)
        item (macros, ModSource::macro, n);
    into.addSubMenu ("Macro", macros, true, nullptr, current == ModSource::macro);

    juce::PopupMenu ccs;
    for (int bank = 0; bank < 4; ++bank)
    {
        juce::PopupMenu part;
        for (int n = bank * 32; n < bank * 32 + 32; ++n)
            item (part, ModSource::cc, n);
        ccs.addSubMenu ("CC " + juce::String (bank * 32) + juce::String::fromUTF8 ("\xe2\x80\x93") + juce::String (bank * 32 + 31), part, true,
                        nullptr, current == ModSource::cc && currentNumber / 32 == bank);
    }
    into.addSubMenu ("CC", ccs, true, nullptr, current == ModSource::cc);
    item (into, ModSource::constant);
}

void addTargetItems (ActionMenu& m, juce::PopupMenu& into, ModTarget current, const std::function<void (ModTarget)>& choose)
{
    const auto item = [&] (juce::PopupMenu& menu, ModTarget t, const juce::String& text = {})
    {
        m.add (menu, text.isNotEmpty() ? text : targetName (t), [choose, t] { choose (t); }, true, t == current);
    };
    const auto sub = [&] (const juce::String& name, std::initializer_list<ModTarget> list)
    {
        juce::PopupMenu menu;
        auto ticked = false;
        for (auto t : list)
        {
            item (menu, t);
            ticked = ticked || t == current;
        }
        into.addSubMenu (name, menu, true, nullptr, ticked);
    };

    item (into, ModTarget::pitch);
    sub ("Filter", { ModTarget::filter1Cutoff, ModTarget::filter1Resonance, ModTarget::filter2Cutoff, ModTarget::filter2Resonance,
                     ModTarget::drive, ModTarget::blend });
    sub ("Amp", { ModTarget::level, ModTarget::volume, ModTarget::pan });
    sub ("Sample", { ModTarget::sampleSelect, ModTarget::sampleStart, ModTarget::loopPosition, ModTarget::loopLength, ModTarget::flexSpeed });

    juce::PopupMenu envs;
    auto envTicked = false;
    for (int e = 0; e < engine::numEnvelopes; ++e)
    {
        juce::PopupMenu env;
        auto ticked = false;
        for (int stage = 0; stage < 5; ++stage)
        {
            const auto t = engine::envTimeTarget (e, stage);
            item (env, t, targetName (t).fromFirstOccurrenceOf (" ", false, false).fromFirstOccurrenceOf (" ", false, false));
            ticked = ticked || t == current;
            if (stage == 3)
            {
                const auto s = engine::envSustainTarget (e);
                item (env, s, "sustain");
                ticked = ticked || s == current;
            }
        }
        envs.addSubMenu ("Env " + juce::String (e + 1), env, true, nullptr, ticked);
        envTicked = envTicked || ticked;
    }
    into.addSubMenu ("Envelopes", envs, true, nullptr, envTicked);

    juce::PopupMenu lfos;
    auto lfoTicked = false;
    for (int l = 0; l < engine::numLfos; ++l)
    {
        for (auto t : { engine::lfoRateTarget (l), engine::lfoDepthTarget (l) })
        {
            item (lfos, t);
            lfoTicked = lfoTicked || t == current;
        }
    }
    into.addSubMenu ("LFOs", lfos, true, nullptr, lfoTicked);
    item (into, ModTarget::glide);
}

} // namespace agate::ui::mod
