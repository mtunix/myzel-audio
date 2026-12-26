#include "ui/views/mod/LfoEditor.h"

#include "common/plugin/TypedNumber.h"
#include "ui/Help.h"
#include "ui/InstrumentBinding.h"
#include "ui/Theme.h"
#include "ui/views/mod/ModMenus.h"

#include <cmath>

namespace agate::ui::mod
{

using myzel::workbench::RingKnob;

namespace
{
    constexpr int labelWidth = 48;     // the LFO's labels are short: the room goes to the shape's name
    constexpr double pictureBpm = 120.0;
    constexpr float minHz = 0.01f, maxHz = 100.0f;

    juce::String lfoName (int lfo) { return "LFO " + juce::String (lfo + 1); }

    /** A fixed pseudo-random value in −1 … 1 for the picture's k-th cycle. */
    float pictureRandom (std::int64_t k)
    {
        auto x = (std::uint32_t) (k * 2654435761u + 0x9e3779b9u);
        x ^= x >> 15;
        x *= 0x2c1b3c6du;
        x ^= x >> 12;
        return (float) (x & 0xffffu) / 32767.5f - 1.0f;
    }
}

double lfoPeriod (const engine::LfoSettings& s)
{
    if (s.sync)
        return s.syncRate.beats() * 60.0 / pictureBpm;
    return 1.0 / juce::jlimit ((double) minHz, (double) maxHz, (double) s.rateHz);
}

float lfoValueAt (const engine::LfoSettings& s, double t)
{
    if (t < s.delay)
        return 0.0f;

    constexpr float pi = juce::MathConstants<float>::pi;
    const auto cycles = (double) s.phase + t / lfoPeriod (s);
    const auto k = (std::int64_t) std::floor (cycles);
    const auto p = (float) (cycles - (double) k);
    float v = 0.0f;
    switch (s.shape)
    {
        case engine::LfoShape::sine:         v = std::sin (2.0f * pi * p); break;
        case engine::LfoShape::triangle:     v = 4.0f * std::abs (std::fmod (p + 0.75f, 1.0f) - 0.5f) - 1.0f; break;
        case engine::LfoShape::sawUp:        v = 2.0f * std::fmod (p + 0.5f, 1.0f) - 1.0f; break;
        case engine::LfoShape::sawDown:      v = -(2.0f * std::fmod (p + 0.5f, 1.0f) - 1.0f); break;
        case engine::LfoShape::square:       v = p < 0.5f ? 1.0f : -1.0f; break;
        case engine::LfoShape::sampleHold:   v = pictureRandom (k); break;
        case engine::LfoShape::smoothRandom:
        {
            const auto a = pictureRandom (k), b = pictureRandom (k + 1);
            v = a + (b - a) * 0.5f * (1.0f - std::cos (pi * p));
            break;
        }
    }

    const auto since = (float) t - s.delay;
    const auto fade = s.fade > 0.0f ? juce::jlimit (0.0f, 1.0f, since / s.fade) : 1.0f;
    return v * fade;
}

//==============================================================================
LfoGraph::LfoGraph (EditorModel& m, int index) : model (m), lfo (index)
{
    setOpaque (true);
    setHelp (helpFor ("modLfoGraph"));
    setTitle (lfoName (lfo) + " picture");
    setWantsKeyboardFocus (false);
}

void LfoGraph::update()
{
    const auto& s = model.instrument().voice.lfo[(size_t) lfo];
    if (! (s == shown))
    {
        shown = s;
        repaint();
    }
}

void LfoGraph::paint (juce::Graphics& g)
{
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto& s = shown;
    juce::String key;
    key << getWidth() << "x" << getHeight() << "@" << scale << juce::String::toHexString ((juce::pointer_sized_int) &theme::current()) << "|"
        << (int) s.shape << "," << s.rateHz << "," << (int) s.sync << "," << (int) s.syncRate.division << "," << (int) s.syncRate.feel << ","
        << s.delay << "," << s.fade << "," << s.phase << "," << (int) s.poly;
    cache.draw (g, key, getLocalBounds(), scale, [this, &s] (juce::Graphics& ig) { render (ig, s); });
}

void LfoGraph::render (juce::Graphics& g, const engine::LfoSettings& s)
{
    const auto& t = theme::current();
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (t.panel);
    g.setColour (t.canvas);
    g.fillRoundedRectangle (bounds, 4.0f);

    // The markers' captions have the top strip, the rate's the bottom one: neither sits on the curve.
    const auto plot = bounds.reduced (10.0f, 0.0f).withTrimmedTop (18.0f).withTrimmedBottom (18.0f);
    const auto y = [&plot] (float v) { return plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, v) * plot.getHeight() * 0.5f; };

    g.setColour (t.grid);
    for (auto v : { -0.5f, 0.5f })
        g.fillRect (juce::Rectangle<float> (bounds.getX(), y (v), bounds.getWidth(), 1.0f));
    g.setColour (t.zeroLine);
    g.fillRect (juce::Rectangle<float> (bounds.getX(), y (0.0f), bounds.getWidth(), 1.0f));

    // From the note-on: the delay, the fade, then at least two cycles and never less time than the two took, so a long
    // delay does not squeeze the shape into a corner.
    const auto period = lfoPeriod (s);
    const auto lead = (double) s.delay + (double) s.fade;
    const auto total = lead + std::max (2.0 * period, lead);
    const auto width = std::max (1, (int) plot.getWidth());
    const auto xOf = [&] (double seconds) { return plot.getX() + (float) (seconds / total) * plot.getWidth(); };

    juce::Path wave;
    for (int i = 0; i <= width; ++i)
    {
        const auto t0 = total * (double) i / (double) width, t1 = total * (double) (i + 1) / (double) width;
        const auto x = plot.getX() + (float) i;
        if ((t1 - t0) / period > 0.25 && t0 >= s.delay)
        {
            // More than a quarter cycle in one pixel: the column spans the shape's range at this moment's fade.
            const auto amplitude = s.fade > 0.0f ? juce::jlimit (0.0f, 1.0f, (float) (t1 - s.delay) / s.fade) : 1.0f;
            if (i == 0)
                wave.startNewSubPath (x, y (amplitude));
            wave.lineTo (x, y (amplitude));
            wave.lineTo (x, y (-amplitude));
            continue;
        }
        const auto v = lfoValueAt (s, t0);
        if (i == 0)
            wave.startNewSubPath (x, y (v));
        else
            wave.lineTo (x, y (v));
    }
    g.setColour (t.signalLine);
    g.strokePath (wave, juce::PathStrokeType (1.5f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

    auto mono = juce::SharedResourcePointer<myzel::workbench::Fonts>()->mono (myzel::workbench::type::axis);
    g.setFont (mono);
    const float dashes[] { 3.0f, 4.0f };
    const auto marker = [&] (double seconds, const juce::String& label)
    {
        const auto x = xOf (seconds);
        g.setColour (t.secondary);
        g.drawDashedLine (juce::Line<float> (x, bounds.getY() + 2.0f, x, bounds.getBottom()), dashes, 2, 1.0f);
        const auto textSpan = myzel::workbench::textWidth (mono, label) + 2.0f;
        const auto left = x + 4.0f + textSpan > bounds.getRight() - 4.0f;
        g.drawText (label, juce::Rectangle<float> (left ? x - 4.0f - textSpan : x + 4.0f, bounds.getY() + 3.0f, textSpan, 12.0f),
                    left ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
    };
    if (s.delay > 0.0f)
        marker (s.delay, "delay " + secondsText (s.delay));
    if (s.fade > 0.0f)
        marker ((double) s.delay + (double) s.fade, "fade");

    g.setColour (t.secondary);
    const auto rate = s.sync ? noteValueText (s.syncRate) + " at 120 BPM" : LfoRateBinding::hertzText (s.rateHz);
    g.drawText (rate, bounds.reduced (8.0f, 3.0f).removeFromBottom (12.0f), juce::Justification::centredRight, false);
}

void LfoGraph::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;

    auto menu = std::make_shared<ActionMenu>();
    menu->menu.addSectionHeader (lfoName (lfo));
    const auto room = (int) model.instrument().matrix.size() < engine::numMatrixSlots;
    for (auto target : { engine::lfoRateTarget (lfo), engine::lfoDepthTarget (lfo) })
        menu->add (menu->menu, "Add modulation to " + targetName (target), [this, target] { addModulation (model, target); }, room);
    showActionMenu (*this, menu);
}

//==============================================================================
LfoRateBinding::LfoRateBinding (EditorModel& m, int index) : model (m), lfo (index) {}

const engine::LfoSettings& LfoRateBinding::settings() const
{
    return model.instrument().voice.lfo[(size_t) lfo];
}

juce::String LfoRateBinding::hertzText (float hz)
{
    return (hz < 100.0f ? juce::String (hz, hz < 10.0f ? 2 : 1) : juce::String (juce::roundToInt (hz))) + " Hz";
}

myzel::workbench::HelpText LfoRateBinding::help() const
{
    return helpFor ("modLfoRate");
}

float LfoRateBinding::position() const
{
    const auto& s = settings();
    if (s.sync)
    {
        const auto& values = noteValues();
        for (size_t i = 0; i < values.size(); ++i)
            if (values[i] == s.syncRate)
                return (float) i / (float) (values.size() - 1);
        return 0.5f;
    }
    return std::log (juce::jlimit (minHz, maxHz, s.rateHz) / minHz) / std::log (maxHz / minHz);
}

float LfoRateBinding::defaultPosition() const
{
    if (settings().sync)
    {
        const auto& values = noteValues();
        for (size_t i = 0; i < values.size(); ++i)
            if (values[i] == engine::NoteValue {})
                return (float) i / (float) (values.size() - 1);
    }
    return std::log (5.0f / minHz) / std::log (maxHz / minHz);
}

void LfoRateBinding::begin()
{
    model.beginGesture ("Set " + lfoName (lfo) + " rate");
}

void LfoRateBinding::write (const std::function<void (engine::LfoSettings&)>& change)
{
    const auto index = (size_t) lfo;
    const auto edit = [index, change] (engine::Instrument& i) { change (i.voice.lfo[index]); };
    if (model.inGesture())
        model.gestureEdit (edit);
    else
        model.edit ("Set " + lfoName (lfo) + " rate", edit);
}

void LfoRateBinding::setPosition (float travel)
{
    travel = juce::jlimit (0.0f, 1.0f, travel);
    if (settings().sync)
    {
        const auto& values = noteValues();
        const auto v = values[(size_t) juce::roundToInt (travel * (float) (values.size() - 1))];
        write ([v] (engine::LfoSettings& s) { s.syncRate = v; });
        return;
    }
    const auto hz = hertzAt (travel);
    write ([hz] (engine::LfoSettings& s) { s.rateHz = hz; });
}

float LfoRateBinding::hertzAt (float travel)
{
    // Two decimals below 10 Hz, as the read-out shows.
    auto hz = minHz * std::pow (maxHz / minHz, juce::jlimit (0.0f, 1.0f, travel));
    hz = hz < 10.0f ? std::round (hz * 100.0f) / 100.0f : std::round (hz * 10.0f) / 10.0f;
    return juce::jlimit (minHz, maxHz, hz);
}

float LfoRateBinding::stepFrom (float p, float travel) const
{
    const auto sync = settings().sync;
    return visibleStep (p, travel, [sync] (float t)
    {
        if (! sync)
            return hertzText (hertzAt (t));
        const auto& values = noteValues();
        return noteValueText (values[(size_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, t) * (float) (values.size() - 1))]);
    });
}

void LfoRateBinding::end()
{
    model.endGesture();
}

juce::String LfoRateBinding::text() const
{
    const auto& s = settings();
    return s.sync ? noteValueText (s.syncRate) : hertzText (s.rateHz);
}

void LfoRateBinding::setFromText (const juce::String& typed)
{
    const auto t = myzel::plugin::plainNumber (typed).trim().toLowerCase().removeCharacters (" ");
    if (settings().sync)
    {
        for (const auto& v : noteValues())
            if (noteValueText (v).toLowerCase().removeCharacters (" ") == t)
            {
                model.endGesture();
                write ([v] (engine::LfoSettings& s) { s.syncRate = v; });
                return;
            }
        return;
    }
    if (! t.containsAnyOf ("0123456789"))
        return;
    const auto hz = juce::jlimit (minHz, maxHz, t.getFloatValue());
    model.endGesture();
    write ([hz] (engine::LfoSettings& s) { s.rateHz = hz; });
}

float LfoRateBinding::step() const
{
    return settings().sync ? 1.0f / (float) (noteValues().size() - 1) : 1.0f / 80.0f;
}

//==============================================================================
LfoPage::LfoPage (EditorModel& m, int index) : model (m), lfo (index), graph (m, index)
{
    addAndMakeVisible (graph);
    const auto name = lfoName (lfo);
    const auto l = (size_t) lfo;

    bindings.push_back (std::make_unique<LfoRateBinding> (model, lfo));
    auto* rate = bindings.back().get();

    using Field = float engine::LfoSettings::*;
    const auto value = [&] (const char* helpId, const juce::String& what, juce::NormalisableRange<float> range, float defaultValue, Field field,
                            std::function<juce::String (float)> format, std::function<std::optional<float> (const juce::String&)> parse)
    {
        bindings.push_back (std::make_unique<VoiceValueBinding> (model, VoiceValueBinding::Spec {
            helpId, "Set " + name + " " + what, range, defaultValue, 1.0f / 40.0f,
            [l, field] (const engine::Instrument& i) { return i.voice.lfo[l].*field; },
            [l, field] (engine::Instrument& i, float v) { i.voice.lfo[l].*field = v; },
            std::move (format), std::move (parse) }));
        return bindings.back().get();
    };

    juce::NormalisableRange<float> seconds (0.0f, 10.0f, 0.0001f);
    seconds.setSkewForCentre (0.5f);
    const auto secondsFormat = [] (float v) { return secondsText (v); };
    auto* delay = value ("modLfoDelay", "delay", seconds, 0.0f, &engine::LfoSettings::delay, secondsFormat, parseSeconds);
    auto* fade = value ("modLfoFade", "fade", seconds, 0.0f, &engine::LfoSettings::fade, secondsFormat, parseSeconds);
    auto* phase = value ("modLfoPhase", "phase", { 0.0f, 1.0f, 1.0f / 360.0f }, 0.0f, &engine::LfoSettings::phase,
                         [] (float v) { return juce::String (juce::roundToInt (v * 360.0f) % 360) + juce::String::fromUTF8 ("\xc2\xb0"); },
                         [] (const juce::String& typed) -> std::optional<float>
                         {
                             const auto typedDegrees = myzel::plugin::numberAnywhereIn (typed);
                             if (! typedDegrees)
                                 return std::nullopt;
                             const auto degrees = std::fmod (*typedDegrees, 360.0f);
                             return (degrees < 0.0f ? degrees + 360.0f : degrees) / 360.0f;
                         });

    const char* labels[] { "Rate", "Delay", "Fade", "Phase" };
    myzel::workbench::ValueBinding* list[] { rate, delay, fade, phase };
    for (size_t i = 0; i < 4; ++i)
    {
        knobs[i] = std::make_unique<RingKnob> (*list[i], labels[i]);
        knobs[i]->setTitle (name + " " + juce::String (labels[i]).toLowerCase());
        addAndMakeVisible (*knobs[i]);
    }

    shape.setHelp (helpFor ("modLfoShape"));
    shape.setTitle (name + " shape");
    shape.onClick = [this]
    {
        auto menu = std::make_shared<ActionMenu>();
        for (int i = 0; i <= (int) engine::LfoShape::smoothRandom; ++i)
        {
            const auto s = (engine::LfoShape) i;
            menu->add (menu->menu, shapeName (s), [this, s] { edit ("Set " + lfoName (lfo) + " shape", [s] (engine::LfoSettings& x) { x.shape = s; }); },
                       true, settings().shape == s);
        }
        showActionMenu (shape, menu);
    };
    addAndMakeVisible (shape);

    const auto segmented = [this] (myzel::workbench::Segmented& seg, const char* helpId, const juce::String& title, const juce::String& label,
                                   std::function<int()> get, std::function<void (int)> set)
    {
        seg.setHelp (helpFor (helpId));
        seg.setTitle (title);
        seg.setLabel (label, (float) labelWidth, false);
        seg.setCompact (true);
        seg.getIndex = std::move (get);
        seg.setIndex = std::move (set);
        addAndMakeVisible (seg);
    };
    segmented (sync, "modLfoSync", name + " rate mode", "Rate", [this] { return settings().sync ? 1 : 0; },
               [this] (int i) { edit ("Set " + lfoName (lfo) + " sync", [i] (engine::LfoSettings& x) { x.sync = i == 1; }); });
    segmented (mode, "modLfoMode", name + " runs", "Runs", [this] { return settings().poly ? 0 : 1; },
               [this] (int i) { edit ("Set " + lfoName (lfo) + " mode", [i] (engine::LfoSettings& x) { x.poly = i == 0; }); });
    segmented (start, "modLfoStart", name + " start", "Start", [this] { return settings().randomPhase ? 1 : 0; },
               [this] (int i) { edit ("Set " + lfoName (lfo) + " start", [i] (engine::LfoSettings& x) { x.randomPhase = i == 1; }); });

    int order = 1;
    for (auto& k : knobs)
        k->setExplicitFocusOrder (order++);
    for (auto* c : std::initializer_list<juce::Component*> { &shape, &sync, &mode, &start })
        c->setExplicitFocusOrder (order++);
}

LfoPage::~LfoPage() = default;

const engine::LfoSettings& LfoPage::settings() const
{
    return model.instrument().voice.lfo[(size_t) lfo];
}

void LfoPage::edit (const juce::String& name, const std::function<void (engine::LfoSettings&)>& change)
{
    const auto l = (size_t) lfo;
    model.edit (name, [l, change] (engine::Instrument& i) { change (i.voice.lfo[l]); });
}

void LfoPage::setCompact (bool c)
{
    if (c != compact)
    {
        compact = c;
        resized();
    }
}

void LfoPage::update()
{
    graph.update();
    for (auto& k : knobs)
        k->update();
    shape.setText (shapeName (settings().shape));
    sync.update();
    mode.update();
    start.update();
    // Phase does nothing while the start is random, and a mono LFO free-runs from the engine's reset (engine NOTES, LFOs).
    knobs[3]->setDimmed (settings().randomPhase || ! settings().poly);
}

void LfoPage::resized()
{
    auto area = getLocalBounds();
    const auto diameter = compact ? 40.0f : 46.0f;
    for (auto& k : knobs)
        k->setDiameter (diameter, true);
    const auto knobHeight = RingKnob::heightFor (diameter, true);

    const auto rowHeight = (int) myzel::workbench::Segmented::wellHeight, rowGap = 6, columnGap = 14;
    auto fields = area.removeFromBottom (2 * rowHeight + rowGap);
    area.removeFromBottom (compact ? 6 : 10);
    auto knobRow = area.removeFromBottom (knobHeight);
    area.removeFromBottom (compact ? 6 : 10);
    graph.setBounds (area);

    // Four knobs in the six-knob grid of the envelope pages, so the rows line up when the tabs change.
    const auto cell = knobRow.getWidth() / 6;
    const auto first = knobRow.getX() + cell;
    for (size_t i = 0; i < 4; ++i)
        knobs[i]->setBounds (first + (int) i * cell, knobRow.getY(), cell, knobHeight);

    const auto columnWidth = (fields.getWidth() - columnGap) / 2;
    const auto cellAt = [&] (int r, int c) { return juce::Rectangle<int> (fields.getX() + c * (columnWidth + columnGap), fields.getY() + r * (rowHeight + rowGap), columnWidth, rowHeight); };
    shapeLabel = cellAt (0, 0).withWidth (labelWidth);
    shape.setBounds (cellAt (0, 0).withTrimmedLeft (labelWidth + 8).withSizeKeepingCentre (columnWidth - labelWidth - 8, 22));
    sync.setBounds (cellAt (0, 1));
    mode.setBounds (cellAt (1, 0));
    start.setBounds (cellAt (1, 1));
}

void LfoPage::paint (juce::Graphics& g)
{
    g.setColour (theme::current().secondary);
    g.setFont (juce::SharedResourcePointer<myzel::workbench::Fonts>()->sans (myzel::workbench::type::label));
    g.drawText ("Shape", shapeLabel, juce::Justification::centredLeft, false);
}

} // namespace agate::ui::mod
