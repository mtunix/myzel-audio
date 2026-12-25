#include "ui/SlotFace.h"

#include "dsp/EqParams.h"
#include "plugin/Parameters.h"
#include "ui/CurveModel.h"
#include "ui/Texts.h"

#include <cmath>

namespace viridian::ui::slotface
{

namespace
{
    juce::String minus() { return juce::String::fromUTF8 ("\xe2\x88\x92"); }

    /** "60", "1.6K", "12K": as frequencies are printed on a panel. */
    juce::String hzMark (float hz)
    {
        if (hz < 1000.0f)
            return juce::String (juce::roundToInt (hz));
        const auto k = hz / 1000.0f;
        const auto whole = std::abs (k - std::round (k)) < 0.05f;
        return (whole ? juce::String (juce::roundToInt (k)) : juce::String (k, 1)) + "K";
    }

    juce::String dbMark (float db)
    {
        const auto n = juce::roundToInt (db);
        return n == 0 ? juce::String ("0") : (n > 0 ? "+" : minus()) + juce::String (std::abs (n));
    }

    juce::String markText (const ControlInfo& c, float value)
    {
        if (c.unit == Unit::hz)
            return hzMark (value);
        if (c.unit == Unit::db)
            return dbMark (value);
        if (c.unit == Unit::q)
            return juce::String (value, 1);
        return juce::String (juce::roundToInt (value));
    }

    /** Prints the first, the last and every mark in between that keeps clear of its neighbours. */
    void addMarks (KnobStyle& s, const std::vector<std::pair<float, juce::String>>& candidates, float clearance)
    {
        if (candidates.empty())
            return;

        const auto last = candidates.back().first;
        auto previous = -1.0f;
        for (size_t i = 0; i < candidates.size(); ++i)
        {
            const auto& [position, text] = candidates[i];
            const auto isEnd = i == 0 || i + 1 == candidates.size();
            if (isEnd || (position - previous >= clearance && last - position >= clearance))
            {
                s.marks.push_back ({ position, text, isEnd });
                previous = position;
            }
        }
    }

    void steppedScale (KnobStyle& s, const ControlInfo& c)
    {
        const auto n = numPositions (c);
        s.steps = n;
        s.ticks = n;
        s.dragPixelsForFullRange = juce::jmax (180.0f, 18.0f * (float) n);

        std::vector<std::pair<float, juce::String>> marks;
        for (int i = 0; i < n; ++i)
        {
            const auto position = detentPosition (c, i);
            const auto v = map (c, position);
            marks.emplace_back (position, v.off ? juce::String ("OFF") : markText (c, v.value));
        }
        // Up to seven positions fit round the knob; more print every other one.
        addMarks (s, marks, n <= 7 ? 0.1f : 0.17f);
    }

    void frequencyScale (KnobStyle& s, const ControlInfo& c)
    {
        s.ticks = 0;
        std::vector<std::pair<float, juce::String>> marks;
        if (c.off == OffAt::start)
        {
            marks.emplace_back (0.0f, "OFF");
            s.tickPositions.push_back (0.0f);
        }
        for (float decade = 10.0f; decade < 1.0e5f; decade *= 10.0f)
            for (const auto step : { 1.0f, 2.0f, 5.0f })
            {
                const auto hz = decade * step;
                if (hz < c.min * 0.999f || hz > c.max * 1.001f)
                    continue;
                const auto position = positionOf (c, hz);
                // The first and last few percent belong to Off.
                if ((c.off == OffAt::start && position < 0.12f) || (c.off == OffAt::end && position > 0.88f))
                    continue;
                marks.emplace_back (position, hzMark (hz));
                s.tickPositions.push_back (position);
            }
        if (c.off == OffAt::end)
        {
            marks.emplace_back (1.0f, "OFF");
            s.tickPositions.push_back (1.0f);
        }
        addMarks (s, marks, 0.14f);
    }

    juce::String valuesText (const ControlInfo& c)
    {
        juce::StringArray values;
        for (int i = 0; i < numPositions (c); ++i)
        {
            const auto v = map (c, detentPosition (c, i));
            if (v.off)
                values.add ("Off");
            else if (c.unit == Unit::hz)
                values.add (v.value < 1000.0f ? juce::String (juce::roundToInt (v.value)) + " Hz"
                                              : hzMark (v.value).replace ("K", " kHz"));
            else
                values.add (dbMark (v.value) + " dB");
        }
        const auto last = values[values.size() - 1];
        values.remove (values.size() - 1);
        return values.joinIntoString (", ") + " and " + last;
    }

    juce::String slotWords (Slot s)
    {
        static const std::array<const char*, (size_t) numSlots> words { "High-pass", "Low", "Low-Mid", "High-Mid", "High", "Low-pass" };
        return words[(size_t) s];
    }

    /** What the control does, in one sentence. */
    juce::String describe (Model m, const ControlInfo& c, Control control)
    {
        const auto slot = slotOf (control);

        if (control == Control::hpfFreq)
            return "Takes out everything below this frequency: rumble, stage noise, mud.";
        if (control == Control::lpfFreq)
            return "Takes out everything above this frequency: fizz and hiss.";

        if (m == Model::passive)
            for (const auto& [which, words] : std::initializer_list<std::pair<Control, const char*>> {
                     { Control::lowFreq,  "Where the low boost and the low cut start to work." },
                     { Control::lowGain,  "Lifts the lows below the frequency, by up to 14 dB. 0 is flat." },
                     { Control::lowQ,     "Turns the lows down, by up to 22 dB; 0 is flat. Used with Boost, it leaves the bottom up and dips the low mids above it." },
                     { Control::lmFreq,   "The middle of the dip." },
                     { Control::lmGain,   "Cuts a dip into the mids, by up to 10 dB. 0 is flat." },
                     { Control::hmFreq,   "The middle of the high boost." },
                     { Control::hmGain,   "Lifts the highs around the frequency: by up to 15 dB with Bandwidth at Broad, 22 at Sharp. 0 is flat." },
                     { Control::hmQ,      "The width of the high boost: sharp and tall, or broad and gentle." },
                     { Control::highFreq, "Where the high cut starts to work." },
                     { Control::highGain, "Turns the top end down, by up to 20 dB. 0 is flat." } })
                if (control == which)
                    return words;

        if (control == frequencyControl (slot))
            return "Where the " + slotWords (slot).toLowerCase() + " band works.";
        if (control == gainControl (slot))
            return "Lifts or cuts the " + slotWords (slot).toLowerCase() + " band.";
        if (control == Control::lowShape || control == Control::highShape)
            return juce::String (c.kind == Kind::toggle ? c.onName : "Bell") + " works around the frequency; "
                   + juce::String (c.kind == Kind::toggle ? c.offName : "Shelf").toLowerCase() + " on everything "
                   + (control == Control::lowShape ? "below it." : "above it.");
        return "How narrow the band is: low is wide, high is narrow.";
    }

    juce::String goodForText (Model m)
    {
        switch (m)
        {
            case Model::passive:      return "Kick and bass,Vocals,Mix bus";
            case Model::inductor:     return "Drums,Vocals,Guitars";
            case Model::proportional: return "Drums,Guitars,Anything that needs punch";
            case Model::console:      return "Every channel,Surgical mids,Drums";
            case Model::mastering:    return "Mix bus,Mastering,Repairs";
        }
        return {};
    }

    juce::String modelText (Model m)
    {
        switch (m)
        {
            case Model::passive:      return "A passive program EQ with a valve amp behind it. Wide, slow curves; boost and cut at the same low frequency work together instead of cancelling. Its dials are flat at 0, so a knob in its middle already boosts or cuts: double-click it, or start from the preset Init Passive.";
            case Model::inductor:     return "A class-A module with transformers and coils in the mids. Musical curves on switched frequencies that thicken when driven.";
            case Model::proportional: return "A discrete module with stepped gains. Small moves are wide, big moves get narrow by themselves.";
            case Model::console:      return "A console channel EQ, fully variable, with two generations of curves.";
            case Model::mastering:    return "A clean four-band parametric for fine moves: wide ranges, low distortion, no colour until you drive it.";
        }
        return {};
    }
}

juce::String slotName (Slot s) { return slotWords (s).toUpperCase(); }

juce::String slotLetters (Slot s)
{
    static const std::array<const char*, (size_t) numSlots> letters { "HP", "L", "LM", "HM", "H", "LP" };
    return letters[(size_t) s];
}

juce::String placeName (Control c)
{
    const auto slot = slotOf (c);
    if (c == frequencyControl (slot))
        return "FREQ";
    if (c == gainControl (slot))
        return "GAIN";
    return c == shapeControl (slot) ? "BELL" : "Q";
}

bool isUnused (const ControlInfo& c) noexcept { return c.kind == Kind::dim || c.kind == Kind::fixed; }

bool isMissing (Model m, bool altOn, Slot s) noexcept
{
    for (const auto c : { frequencyControl (s), gainControl (s), qControl (s), shapeControl (s) })
        if (c != noControl && controlInfo (m, altOn, c).kind != Kind::dim)
            return false;
    return true;
}

bool isBipolar (const ControlInfo& c) noexcept { return c.unit == Unit::db && ! isUnused (c); }

float resetPosition (Model m, Control c) noexcept
{
    const auto flat = controlInfo (m, false, c).flat;
    return flat >= 0.0f ? flat : defaultPosition (c);
}

juce::String legend (Model m, bool altOn, Control control)
{
    const auto& c = controlInfo (m, altOn, control);
    if (c.kind == Kind::dim)
        return placeName (control);
    if (c.kind == Kind::toggle)
        return juce::String (c.onName).toUpperCase();
    if (c.kind == Kind::fixed)
        return c.unit == Unit::hz ? hzMark (c.min).replace ("K", " kHz") + (c.min < 1000.0f ? " Hz" : "")
                                  : "Q " + juce::String (c.min, 2);
    return c.legend;
}

KnobStyle knobStyle (Model m, bool altOn, Control control)
{
    const auto& c = controlInfo (m, altOn, control);
    KnobStyle s;
    s.title = legend (m, altOn, control);
    s.diameter = layout::slotKnobDiameter;

    if (isUnused (c))
    {
        s.ticks = 0;
        return s;
    }

    if (c.kind == Kind::stepped)
    {
        steppedScale (s, c);
        return s;
    }

    switch (c.unit)
    {
        case Unit::hz:
            frequencyScale (s, c);
            break;

        case Unit::db:
            s.centreDetent = isBipolar (c);
            s.marks = { { 0.0f, dbMark (c.min), true }, { 0.5f, "0", false }, { 1.0f, dbMark (c.max), true } };
            break;

        case Unit::q:
            s.ticks = 7;
            s.marks = { { 0.0f, markText (c, c.min), true }, { 1.0f, markText (c, c.max), true } };
            if (const auto one = positionOf (c, 1.0f); one > 0.2f && one < 0.8f)
                s.marks.insert (s.marks.begin() + 1, { one, "1", false });
            break;

        case Unit::dial:
            if (control == Control::hmQ)
                s.marks = { { 0.0f, "SHARP", true }, { 1.0f, "BROAD", true } };
            else
                s.marks = { { 0.0f, "0", true }, { 0.5f, "5", false }, { 1.0f, "10", true } };
            break;

        case Unit::none:
            break;
    }
    return s;
}

myzel::ui::Tip controlTip (Model m, bool altOn, Control control)
{
    const auto& c = controlInfo (m, altOn, control);
    const auto slot = slotOf (control);
    const juce::String modelName = info (m).name;

    juce::String title = slotWords (slot);
    if (gainControl (slot) != noControl)
    {
        auto word = legend (m, altOn, control);
        if (c.kind == Kind::fixed || c.kind == Kind::toggle)
            word = control == frequencyControl (slot) ? "FREQ" : c.kind == Kind::toggle ? "shape" : "Q";
        title += " " + (word == "FREQ" ? juce::String ("frequency") : word == "Q" ? juce::String ("Q") : word.toLowerCase());
    }

    auto tip = tips::Tip (describe (m, c, control)).withTitle (title).withTag (modelName).withManual (params::controlId (control));

    switch (c.kind)
    {
        case Kind::dim:
            return tip.withContext ("Unused on " + modelName + ". It keeps its place for the other models.");
        case Kind::fixed:
            return tip.withContext ("Fixed at " + params::controlText (m, altOn, control, 0.0f) + " on " + modelName + ".");
        case Kind::toggle:
            return tip.withState (tips::Tip::State::button).withTag (modelName);
        case Kind::stepped:
            return tip.withContext ("Switched: " + valuesText (c) + ".");
        case Kind::continuous:
            break;
    }

    // Only the later curves and the coil model tie the width to the gain or the switch.
    if (m == Model::inductor && control == Control::lmGain)
        return tip.withContext ("HI-Q makes this bell narrower.");
    return tip;
}

myzel::ui::Tip modelTip (Model m)
{
    return tips::Tip (modelText (m)).withTitle (info (m).name).withTag ("Model")
        .withGoodFor (juce::StringArray::fromTokens (goodForText (m), ",", {}))
        .withContext ("Changing the model never moves a knob: each one takes the same positions its own way.")
        .withManual (params::model);
}

myzel::ui::Tip altTip (Model m)
{
    const auto& a = info (m).alt;
    const juce::String name = info (m).name;
    if (! a.active)
        return tips::Tip ("A second set of curves or filters, on the models that have one: Inductor, Proportional and Console.")
            .withTitle ("Alt").withTag (name).withContext ("Unused on " + name + ".").withManual (params::alt);

    auto text = juce::String (a.meaning);
    return tips::Tip (text + ".").withTitle (a.title)
        .withState (tips::Tip::State::button).withContext ("The Alt switch of " + name + ".").withManual (params::alt);
}

} // namespace viridian::ui::slotface
