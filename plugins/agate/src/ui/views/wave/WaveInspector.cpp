#include "ui/views/wave/WaveInspector.h"

#include "common/plugin/TypedNumber.h"
#include "common/ui/workbench/EditorShell.h"
#include "dsp/build/ZoneAnalysis.h"
#include "ui/Help.h"
#include "ui/InstrumentBinding.h"
#include "ui/Theme.h"
#include "ui/UiState.h"
#include "ui/views/wave/WaveMarkers.h"
#include "ui/views/wave/WaveView.h"

namespace agate::ui
{

using namespace myzel::workbench;

namespace
{
    constexpr int padX = 14, padTop = 10, padBottom = 12, rowHeight = 22;

    const engine::LoopMode loopModes[] { engine::LoopMode::off, engine::LoopMode::forward, engine::LoopMode::alternate, engine::LoopMode::reverse };
    const float speeds[] { 0.5f, 1.0f, 2.0f };

    juce::String outputText (int out)
    {
        return out < 0 ? juce::String ("Group's") : out == 0 ? juce::String ("Main") : "Out " + juce::String (out + 1);
    }

    juce::String shapeText (engine::LoopCrossfadeShape s)
    {
        switch (s)
        {
            case engine::LoopCrossfadeShape::equalGain:  return "Equal gain";
            case engine::LoopCrossfadeShape::equalPower: return "Equal power";
            case engine::LoopCrossfadeShape::correlated: return "Correlated";
        }
        return {};
    }

    std::optional<float> numberIn (const juce::String& text)
    {
        return myzel::plugin::numberIn (text);
    }
}

//==============================================================================
class WaveInspector::ZoneValue final : public ValueBinding
{
public:
    struct Spec
    {
        const char* helpId;
        juce::String editName;
        juce::NormalisableRange<float> range;
        float defaultValue = 0.0f;
        float stepSize = 0.01f;
        std::function<float (const engine::Zone&, const WaveView&)> get;
        std::function<void (engine::Zone&, float, const WaveView&)> set;
        std::function<juce::String (float)> format;
        std::function<std::optional<float> (const juce::String&)> parse;
    };

    ZoneValue (WaveView& v, Spec s) : view (v), spec (std::move (s)) {}

    const Spec& getSpec() const noexcept { return spec; }

    HelpText help() const override { return helpFor (spec.helpId); }

    float value() const
    {
        const auto* z = view.zone();
        return z != nullptr ? spec.get (*z, view) : spec.defaultValue;
    }

    float position() const override { return spec.range.convertTo0to1 (spec.range.snapToLegalValue (juce::jlimit (spec.range.start, spec.range.end, value()))); }
    float defaultPosition() const override { return spec.range.convertTo0to1 (spec.defaultValue); }
    void begin() override { view.beginZoneGesture (spec.editName); }
    void end() override { view.getModel().endGesture(); }

    void setPosition (float travel) override { write (valueAt (travel)); }

    float stepFrom (float p, float travel) const override
    {
        return visibleStep (p, travel, [this] (float t) { return spec.format (valueAt (t)); });
    }

    juce::String text() const override
    {
        return view.zone() != nullptr ? spec.format (value()) : juce::String::fromUTF8 ("\xe2\x80\x93");
    }

    void setFromText (const juce::String& t) override
    {
        const auto typed = withShownUnit (t, text());
        const auto v = spec.parse != nullptr ? spec.parse (typed) : numberIn (typed);
        if (v.has_value())
            view.editZone (spec.editName, [this, v = spec.range.snapToLegalValue (juce::jlimit (spec.range.start, spec.range.end, *v))] (engine::Zone& z)
                           { spec.set (z, v, view); });
    }

    float step() const override { return spec.stepSize; }
    juce::StringArray parameterIds() const override { return {}; }

private:
    float valueAt (float travel) const
    {
        return spec.range.snapToLegalValue (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, travel)));
    }

    void write (float v)
    {
        const auto apply = [this, v] (engine::Zone& z) { spec.set (z, v, view); };
        if (view.getModel().inGesture())
            view.zoneGestureEdit (apply);
        else
            view.editZone (spec.editName, apply);
    }

    WaveView& view;
    Spec spec;
};

//==============================================================================
WaveInspector::WaveInspector (WaveView& v) : view (v)
{
    setOpaque (true);
    setTitle ("Zone inspector");
    setFocusContainerType (FocusContainerType::focusContainer);

    relink.setHelp (helpFor ("waveRelink"));
    relink.onClick = [this] { view.getModel().requestRelink(); };
    addChildComponent (relink);

    const auto keyRange = juce::NormalisableRange<float> (0.0f, 127.0f, 1.0f);
    const auto velRange = juce::NormalisableRange<float> (1.0f, 127.0f, 1.0f);
    const auto keyParse = [] (const juce::String& t) -> std::optional<float>
    {
        const auto k = wave::keyFromText (t);
        return k < 0 ? std::nullopt : std::optional<float> ((float) k);
    };
    const auto keyFormat = [] (float k) { return wave::keyName (juce::roundToInt (k)); };
    const auto intFormat = [] (float x) { return juce::String (juce::roundToInt (x)); };

    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveRoot", "Set zone root", keyRange, 60.0f, 1.0f / 127.0f,
        [] (const engine::Zone& z, const WaveView&) { return (float) z.rootKey; },
        [] (engine::Zone& z, float k, const WaveView&) { z.rootKey = juce::jlimit (0, 127, juce::roundToInt (k)); },
        keyFormat, keyParse }), "Root");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveTune", "Set zone fine tune", { -100.0f, 100.0f, 0.1f }, 0.0f, 0.005f,
        [] (const engine::Zone& z, const WaveView&) { return z.fineTune; },
        [] (engine::Zone& z, float c, const WaveView&) { z.fineTune = juce::jlimit (-100.0f, 100.0f, c); },
        [] (float c) { return signedText (c, 1, "ct"); }, {} }), "Tune");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveKeyLo", "Set zone keys", keyRange, 0.0f, 1.0f / 127.0f,
        [] (const engine::Zone& z, const WaveView&) { return (float) z.keyLo; },
        [] (engine::Zone& z, float k, const WaveView&) { z.keyLo = juce::jlimit (0, z.keyHi, juce::roundToInt (k)); },
        keyFormat, keyParse }), "Keys");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveKeyHi", "Set zone keys", keyRange, 127.0f, 1.0f / 127.0f,
        [] (const engine::Zone& z, const WaveView&) { return (float) z.keyHi; },
        [] (engine::Zone& z, float k, const WaveView&) { z.keyHi = juce::jlimit (z.keyLo, 127, juce::roundToInt (k)); },
        keyFormat, keyParse }), "to");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveVelLo", "Set zone velocities", velRange, 1.0f, 1.0f / 126.0f,
        [] (const engine::Zone& z, const WaveView&) { return (float) z.velLo; },
        [] (engine::Zone& z, float x, const WaveView&) { z.velLo = juce::jlimit (1, z.velHi, juce::roundToInt (x)); },
        intFormat, {} }), "Velocity");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveVelHi", "Set zone velocities", velRange, 127.0f, 1.0f / 126.0f,
        [] (const engine::Zone& z, const WaveView&) { return (float) z.velHi; },
        [] (engine::Zone& z, float x, const WaveView&) { z.velHi = juce::jlimit (z.velLo, 127, juce::roundToInt (x)); },
        intFormat, {} }), "to");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveLevel", "Set zone level", { -96.0f, 24.0f, 0.1f, 2.5f }, 0.0f, 0.005f,
        [] (const engine::Zone& z, const WaveView&) { return z.levelDb; },
        [] (engine::Zone& z, float db, const WaveView&) { z.levelDb = juce::jlimit (-96.0f, 24.0f, db); },
        [] (float db) { return withMinus (juce::String (db, 1) + " dB"); }, {} }), "Level");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "wavePan", "Set zone pan", { -1.0f, 1.0f, 0.01f }, 0.0f, 0.005f,
        [] (const engine::Zone& z, const WaveView&) { return z.pan; },
        [] (engine::Zone& z, float p, const WaveView&) { z.pan = juce::jlimit (-1.0f, 1.0f, p); },
        [] (float p)
        {
            const auto n = juce::roundToInt (p * 100.0f);
            return n == 0 ? juce::String ("C") : juce::String (std::abs (n)) + (n < 0 ? " L" : " R");
        },
        [] (const juce::String& t) -> std::optional<float>
        {
            const auto s = t.trim().toUpperCase();
            if (s == "C")
                return 0.0f;
            const auto n = numberIn (s);
            if (! n.has_value())
                return std::nullopt;
            const auto sign = s.endsWith ("L") ? -1.0f : s.endsWith ("R") ? 1.0f : (*n < 0.0f ? -1.0f : 1.0f);
            return sign * std::abs (*n) / 100.0f;
        } }), "Pan");
    addField (std::make_unique<ZoneValue> (view, ZoneValue::Spec {
        "waveCrossfade", "Set loop crossfade", { 0.0f, 2000.0f, 0.1f, 0.4f }, 0.0f, 0.005f,
        [] (const engine::Zone& z, const WaveView& w) { return w.fileRate() > 0.0 ? (float) ((double) z.loop.crossfade * 1000.0 / w.fileRate()) : -1.0f; },
        [] (engine::Zone& z, float ms, const WaveView& w)
        {
            if (w.fileRate() <= 0.0)
                return;
            const auto frames = w.fileFrames();
            const auto f = (std::int64_t) std::llround ((double) ms * w.fileRate() / 1000.0);
            wave::moveMarker (z, wave::Marker::crossfade, wave::markerFrame (z, wave::Marker::loopEnd, frames) - f, frames);
        },
        [] (float ms) { return ms < 0.0f ? juce::String::fromUTF8 ("\xe2\x80\x93") : ms < 1000.0f ? (ms < 10.0f ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms))) + " ms" : juce::String (ms / 1000.0f, 2) + " s"; },
        [] (const juce::String& t) -> std::optional<float>
        {
            const auto n = numberIn (t);
            if (! n.has_value())
                return std::nullopt;
            const auto s = t.trim().toLowerCase();
            return s.endsWith ("s") && ! s.endsWith ("ms") ? *n * 1000.0f : *n;
        } }), "Crossfade");

    setSwitch (oneShot, "waveOneShot", [] (const engine::Zone& z) { return z.oneShot; },
               [] (engine::Zone& z) { z.oneShot = ! z.oneShot; }, "Set one shot");
    setSwitch (playToEnd, "wavePlayToEnd", [] (const engine::Zone& z) { return z.loop.playToEndOnRelease; },
               [] (engine::Zone& z) { z.loop.playToEndOnRelease = ! z.loop.playToEndOnRelease; }, "Set play to end on release");
    setSwitch (flex, "waveFlex", [] (const engine::Zone& z) { return z.flex.has_value() && z.flex->enabled; },
               [] (engine::Zone& z)
               {
                   if (! z.flex.has_value())
                       z.flex = engine::FlexSettings {};
                   z.flex->enabled = ! z.flex->enabled;
               }, "Set Flex");
    setSwitch (followTempo, "waveFollowTempo", [] (const engine::Zone& z) { return z.flex.has_value() && z.flex->mode == engine::FlexMode::followTempo; },
               [] (engine::Zone& z)
               {
                   if (! z.flex.has_value())
                       z.flex = engine::FlexSettings {};
                   z.flex->mode = z.flex->mode == engine::FlexMode::followTempo ? engine::FlexMode::keepSpeed : engine::FlexMode::followTempo;
               }, "Set Follow tempo");

    snap.setHelp (helpFor ("waveSnap"));
    snap.setTitle ("Snap to zero crossings");
    snap.onClick = [this]
    {
        view.getModel().setUiValue (uistate::snap, ! view.snapOn());
        update();
    };
    addAndMakeVisible (snap);

    loopMode.setHelp (helpFor ("waveLoopMode"));
    loopMode.setCompact (true);
    loopMode.getIndex = [this]
    {
        const auto* z = view.zone();
        if (z == nullptr)
            return 0;
        for (int i = 0; i < 4; ++i)
            if (loopModes[i] == z->loop.mode)
                return i;
        return 0;
    };
    loopMode.setIndex = [this] (int i)
    {
        view.editZone ("Set loop mode", [i] (engine::Zone& z) { z.loop.mode = loopModes[juce::jlimit (0, 3, i)]; });
    };
    loopMode.isItemDimmed = [this] (int i)
    {
        const auto* z = view.zone();
        return i > 0 && z != nullptr && z->oneShot;
    };
    addAndMakeVisible (loopMode);

    flexType.setHelp (helpFor ("waveFlexType"));
    flexType.setCompact (true);
    flexType.getIndex = [this]
    {
        const auto* z = view.zone();
        return z != nullptr && z->flex.has_value() && z->flex->type == engine::FlexType::tonal ? 1 : 0;
    };
    flexType.setIndex = [this] (int i)
    {
        view.editZone ("Set Flex type", [i] (engine::Zone& z)
        {
            if (! z.flex.has_value())
                z.flex = engine::FlexSettings {};
            z.flex->type = i == 1 ? engine::FlexType::tonal : engine::FlexType::rhythmic;
        });
    };
    addAndMakeVisible (flexType);

    speed.setHelp (helpFor ("waveSpeed"));
    speed.setCompact (true);
    speed.getIndex = [this]
    {
        const auto* z = view.zone();
        const auto s = z != nullptr && z->flex.has_value() ? z->flex->speed : 1.0f;
        return s < 0.75f ? 0 : s > 1.5f ? 2 : 1;
    };
    speed.setIndex = [this] (int i)
    {
        view.editZone ("Set Flex speed", [i] (engine::Zone& z)
        {
            if (! z.flex.has_value())
                z.flex = engine::FlexSettings {};
            z.flex->speed = speeds[juce::jlimit (0, 2, i)];
        });
    };
    addAndMakeVisible (speed);

    const auto menu = [this] (MenuButton& b, const char* helpId, std::function<juce::PopupMenu()> make, std::function<void (int)> perform)
    {
        b.setHelp (helpFor (helpId));
        b.setMonoText (false);
        b.setSmall (true);
        b.onClick = [this, &b, make, perform] { showMenu (b, make(), perform); };
        addAndMakeVisible (b);
    };
    menu (output, "waveOutput", [this] { return outputMenu(); }, [this] (int i) { performOutputItem (i); });
    menu (shape, "waveCrossfadeShape", [this] { return shapeMenu(); }, [this] (int i) { performShapeItem (i); });
    menu (crop, "waveCrop", [this] { return cropMenu(); }, [this] (int i) { performCropItem (i); });
    crop.setText (juce::String::fromUTF8 ("Crop\xe2\x80\xa6"));

    autoLoop.setHelp (helpFor ("waveAutoLoop"));
    autoLoop.onClick = [this] { view.runZoneJob ((int) build::ZoneJob::autoLoop); };
    addAndMakeVisible (autoLoop);

    normalise.setHelp (helpFor ("waveNormalise"));
    normalise.onClick = [this] { view.runZoneJob ((int) build::ZoneJob::normalise); };
    addAndMakeVisible (normalise);

    findRoot.setHelp (helpFor ("waveFindRoot"));
    findRoot.onClick = [this] { view.runZoneJob ((int) build::ZoneJob::rootKey); };
    addAndMakeVisible (findRoot);

    // Tab follows the panel top to bottom.
    int order = 1;
    for (auto* c : std::initializer_list<juce::Component*> {
             fields[0].get(), fields[1].get(), fields[2].get(), fields[3].get(), fields[4].get(), fields[5].get(), fields[6].get(),
             fields[7].get(), &output, &oneShot, &loopMode, fields[8].get(), &shape, &playToEnd, &snap, &flex, &flexType,
             &followTempo, &speed, &autoLoop, &crop, &normalise, &findRoot })
        c->setExplicitFocusOrder (order++);

    autoLoopCover = std::make_unique<DisabledCover> (autoLoop, [] { return juce::String ("Auto-loop"); });
    cropCover = std::make_unique<DisabledCover> (crop, [] { return juce::String::fromUTF8 ("Crop\xe2\x80\xa6"); });
    update();
}

WaveInspector::~WaveInspector() = default;

ValueField& WaveInspector::addField (std::unique_ptr<ZoneValue> value, const juce::String& label)
{
    auto f = std::make_unique<ValueField> (*value, label);
    f->setHelp (value->help());
    addAndMakeVisible (*f);
    values.push_back (std::move (value));
    fields.push_back (std::move (f));
    return *fields.back();
}

ValueField& WaveInspector::field (const juce::String& helpId)
{
    for (size_t i = 0; i < values.size(); ++i)
        if (helpId == values[i]->getSpec().helpId)
            return *fields[i];
    jassertfalse;
    return *fields.front();
}

void WaveInspector::setSwitch (Switch& s, const char* helpId, std::function<bool (const engine::Zone&)> get,
                               std::function<void (engine::Zone&)> toggle, const juce::String& editName)
{
    s.setHelp (helpFor (helpId));
    s.setTitle (helpFor (helpId).title);
    s.onClick = [this, toggle, editName]
    {
        view.editZone (editName, toggle);
        update();
    };
    addAndMakeVisible (s);
    zoneSwitches.push_back ({ &s, std::move (get) });
}

void WaveInspector::showMenu (juce::Component& target, juce::PopupMenu m, std::function<void (int)> chosen)
{
    if (auto* shell = findParentComponentOfClass<EditorShell>())
        shell->showMenu (target, std::move (m), [this, chosen] (int item)
        {
            chosen (item);
            update();
        });
}

//==============================================================================
juce::PopupMenu WaveInspector::outputMenu() const
{
    juce::PopupMenu m;
    const auto* z = view.zone();
    const auto current = z != nullptr ? z->output : -1;
    m.addItem (1, "Group's output", z != nullptr, current < 0);
    m.addSeparator();
    for (int o = 0; o <= 8; ++o)
        m.addItem (10 + o, o == 0 ? juce::String ("Main") : "Out " + juce::String (o + 1), z != nullptr, current == o);
    return m;
}

void WaveInspector::performOutputItem (int itemId)
{
    const auto out = itemId == 1 ? -1 : itemId - 10;
    if (out >= -1 && out <= 8)
        view.editZone ("Set zone output", [out] (engine::Zone& z) { z.output = out; });
}

juce::PopupMenu WaveInspector::shapeMenu() const
{
    juce::PopupMenu m;
    const auto* z = view.zone();
    const auto s = z != nullptr ? z->loop.crossfadeShape : engine::LoopCrossfadeShape::equalPower;
    m.addItem (1, "Equal gain", z != nullptr, s == engine::LoopCrossfadeShape::equalGain);
    m.addItem (2, "Equal power", z != nullptr, s == engine::LoopCrossfadeShape::equalPower);
    m.addItem (3, "Correlated", z != nullptr, s == engine::LoopCrossfadeShape::correlated);
    return m;
}

void WaveInspector::performShapeItem (int itemId)
{
    if (itemId < 1 || itemId > 3)
        return;
    const auto s = itemId == 1 ? engine::LoopCrossfadeShape::equalGain
                 : itemId == 2 ? engine::LoopCrossfadeShape::equalPower : engine::LoopCrossfadeShape::correlated;
    view.editZone ("Set crossfade shape", [s] (engine::Zone& z) { z.loop.crossfadeShape = s; });
}

juce::PopupMenu WaveInspector::cropMenu() const
{
    juce::PopupMenu m;
    const auto ok = view.zone() != nullptr;
    m.addItem (1, "Crop to the audible part", ok);
    m.addItem (2, "Crop to a new file", ok && view.source().has_value());
    return m;
}

void WaveInspector::performCropItem (int itemId)
{
    if (itemId == 1)
        view.runZoneJob ((int) build::ZoneJob::crop);
    else if (itemId == 2)
        view.cropToNewFile();
}

//==============================================================================
void WaveInspector::update()
{
    const auto* z = view.zone();
    const auto has = z != nullptr;
    const auto looping = has && wave::loops (*z);
    const auto flexOn = has && z->flex.has_value() && z->flex->enabled;

    // Without a zone the panel says so and shows no controls.
    if (has != showingZone)
    {
        showingZone = has;
        for (auto* c : getChildren())
            c->setVisible (has);
        resized();
    }
    if (const auto wantRelink = has && view.sampleUnavailable(); wantRelink != relink.isVisible() || noteText().isNotEmpty() == noteArea.isEmpty())
        resized();

    for (size_t i = 0; i < fields.size(); ++i)
    {
        const auto isCrossfade = juce::String (values[i]->getSpec().helpId) == "waveCrossfade";
        fields[i]->setEnabled (has);
        fields[i]->setDimmed (! has || (isCrossfade && ! looping));
        fields[i]->update();
    }

    for (auto& [s, get] : zoneSwitches)
    {
        s->setEnabled (has);
        const auto on = has && get (*z);
        if (s->getToggleState() != on)
            s->setToggleState (on, juce::dontSendNotification);
    }
    if (snap.getToggleState() != view.snapOn())
        snap.setToggleState (view.snapOn(), juce::dontSendNotification);

    for (auto* seg : { &loopMode, &flexType, &speed })
        seg->setEnabled (has);
    loopMode.update();
    flexType.setDimmed (! flexOn);
    speed.setDimmed (! flexOn);
    flexType.update();
    speed.update();

    output.setEnabled (has);
    output.setText (has ? outputText (z->output) : juce::String::fromUTF8 ("\xe2\x80\x93"));
    shape.setEnabled (has);
    shape.setText (has ? shapeText (z->loop.crossfadeShape) : juce::String::fromUTF8 ("\xe2\x80\x93"));

    const auto* op = view.runningOperation();
    const auto working = op != nullptr && ! op->finished();
    autoLoop.setText (working && op->name() == "Auto-loop" ? juce::String::fromUTF8 ("Finding\xe2\x80\xa6")
                      : view.chosenCandidate() >= 0 ? juce::String ("Next loop") : juce::String ("Auto-loop"));
    autoLoop.setProgress (working ? op->progress() : -1.0f);
    // The operations read the sample: without its audio they would only fail.
    const auto audio = has && view.source().has_value();
    autoLoop.setEnabled (audio);
    crop.setEnabled (audio);
    normalise.setEnabled (audio);
    findRoot.setEnabled (audio);

    juce::String sig;
    sig << getWidth() << "x" << getHeight() << "/" << (int) theme::currentName() << "/" << view.zoneId() << "/" << view.fileRate() << "/"
        << view.fileFrames() << "/" << (view.source().has_value() ? 1 : 0);
    if (z != nullptr)
        sig << "/" << z->name << "/" << z->sampleId << "/" << noteText();
    if (sig != shown)
    {
        shown = sig;
        repaint();
    }
}

void WaveInspector::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);

    const auto* z = view.zone();
    if (z == nullptr)
    {
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::control));
        g.drawFittedText ("Select a zone to inspect it.", getLocalBounds().reduced (padX, 0).withHeight (60).withY (padTop),
                          juce::Justification::topLeft, 2);
        return;
    }

    auto title = titleArea;
    juce::String format;
    if (const auto* data = view.peakData())
        format = wave::fixed (data->rate / 1000.0, std::fmod (data->rate, 1000.0) < 0.5 ? 0 : 1) + "k"
               + (data->bits > 0 ? juce::String::fromUTF8 (" \xc2\xb7 ") + juce::String (data->bits) + " bit" : juce::String());
    g.setFont (fonts->mono (type::label));
    g.setColour (t.secondary);
    const auto formatWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (fonts->mono (type::label), format));
    g.drawText (format, title.removeFromRight (formatWidth), juce::Justification::centredRight, false);
    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (13.0f));
    g.drawText (z->name.isNotEmpty() ? z->name : z->id, title.withTrimmedRight (8), juce::Justification::centredLeft, true);

    if (! noteArea.isEmpty())
    {
        auto note = noteArea;
        if (! view.source().has_value())
        {
            // The Map's missing mark before the note; caution stays Bypass's (common/DESIGN.md, Lane palette).
            const auto box = note.removeFromLeft (14).toFloat().withSizeKeepingCentre (8.0f, 8.0f).withY ((float) note.getY() + 4.0f);
            g.setColour (t.secondary);
            g.drawRect (box, 1.0f);
            g.drawLine (box.getX(), box.getBottom(), box.getRight(), box.getY(), 1.0f);
        }
        g.setColour (t.text);
        g.setFont (fonts->sans (type::label));
        g.drawFittedText (noteText(), note, juce::Justification::centredLeft, 2, 1.0f);
    }

    g.setColour (t.lineSoft);
    for (const auto& d : dividers)
        g.fillRect (d);

    g.setFont (fonts->sans (type::control));
    g.setColour (t.secondary);
    if (! loopCaption.isEmpty())
        g.drawText ("Loop", loopCaption, juce::Justification::centredLeft, false);
    g.drawText ("Output", output.getBounds().withX (padX).withRight (output.getX() - 4), juce::Justification::centredLeft, false);

    g.setColour (t.text);
    for (const auto& [label, area] : switchLabels)
        g.drawText (label, area, juce::Justification::centredLeft, true);
}

juce::String WaveInspector::noteText() const
{
    if (view.zone() == nullptr)
        return {};
    return view.source().has_value() ? view.flexStatus() : view.audioStatus();
}

void WaveInspector::resized()
{
    auto area = getLocalBounds().withTrimmedTop (padTop).withTrimmedBottom (padBottom).reduced (padX, 0);
    const auto w = area.getWidth();
    const auto half = (w - 10) / 2;
    dividers.clear();
    switchLabels.clear();
    hidden = 0;

    const auto hasNote = noteText().isNotEmpty();
    const auto buttons = 2 * 28 + 6;
    const auto rows = 11;
    const auto fixed = 20 + (hasNote ? 30 : 0) + rows * rowHeight + 16 + 2 * 9 + buttons;
    // Short of height, the Snap row goes first: the toolbar's Snap is the same switch.
    const auto showSnap = area.getHeight() >= fixed + 2 * (rows + 4);
    const auto gap = juce::jlimit (2, 6, (area.getHeight() - (showSnap ? fixed : fixed - rowHeight)) / (rows + 4));

    titleArea = area.removeFromTop (20);
    area.removeFromTop (gap + 2);
    noteArea = hasNote ? area.removeFromTop (28) : juce::Rectangle<int>();
    if (hasNote)
        area.removeFromTop (gap);
    relink.setVisible (hasNote && view.sampleUnavailable());
    if (relink.isVisible())
    {
        const auto relinkWidth = (int) std::ceil (relink.idealWidth());
        relink.setBounds (noteArea.removeFromRight (relinkWidth).withSizeKeepingCentre (relinkWidth, 24));
        noteArea.removeFromRight (8);
    }

    const auto row = [&] { auto r = area.removeFromTop (rowHeight); area.removeFromTop (gap); return r; };
    const auto pair = [&] (int a, int b, float labelA, float labelB)
    {
        auto r = row();
        fields[(size_t) a]->setBounds (r.removeFromLeft (half));
        fields[(size_t) a]->setWidths (labelA, (float) half - labelA - ValueField::gap);
        r.removeFromLeft (10);
        fields[(size_t) b]->setBounds (r);
        fields[(size_t) b]->setWidths (labelB, (float) r.getWidth() - labelB - ValueField::gap);
    };
    const auto switchRow = [&] (Switch& s, const juce::String& label, juce::Rectangle<int> r)
    {
        s.setBounds (r.removeFromRight (28));
        s.setVisible (showingZone);
        switchLabels.push_back ({ label, r.withTrimmedRight (4) });
    };
    const auto divider = [&]
    {
        area.removeFromTop (2);
        dividers.push_back (area.removeFromTop (1));
        area.removeFromTop (4 + gap);
    };

    pair (0, 1, 30.0f, 30.0f);      // Root, Tune
    pair (2, 3, 54.0f, 16.0f);      // Keys … to
    pair (4, 5, 54.0f, 16.0f);      // Velocity … to
    pair (6, 7, 34.0f, 26.0f);      // Level, Pan
    {
        auto r = row();
        auto shot = r.removeFromRight (96);
        r.removeFromRight (12);
        output.setBounds (r.withTrimmedLeft (50));
        switchRow (oneShot, "One shot", shot);
    }
    divider();

    loopCaption = area.removeFromTop (16);
    loopMode.setBounds (area.removeFromTop ((int) Segmented::wellHeight));
    area.removeFromTop (gap + 2);
    {
        auto r = row();
        fields[8]->setBounds (r.removeFromLeft (half + 20));
        fields[8]->setWidths (62.0f, (float) half + 20.0f - 62.0f - ValueField::gap);
        r.removeFromLeft (6);
        shape.setBounds (r);
    }
    switchRow (playToEnd, "Play to end on release", row());
    if (showSnap)
        switchRow (snap, "Snap to zero crossings", row());
    else
    {
        snap.setVisible (false);
        ++hidden;
    }
    divider();

    {
        auto r = row();
        auto left = r.removeFromLeft (half);
        switchRow (flex, "Flex", left);
        r.removeFromLeft (10);
        flexType.setBounds (r.withSizeKeepingCentre (r.getWidth(), (int) Segmented::wellHeight));
    }
    {
        auto r = row();
        auto left = r.removeFromLeft (half);
        switchRow (followTempo, "Follow tempo", left);
        r.removeFromLeft (10);
        speed.setBounds (r.withSizeKeepingCentre (r.getWidth(), (int) Segmented::wellHeight));
    }

    auto foot = getLocalBounds().withTrimmedBottom (padBottom).reduced (padX, 0).removeFromBottom (buttons);
    auto top = foot.removeFromTop (28);
    crop.setBounds (top.removeFromRight (84));
    top.removeFromRight (6);
    autoLoop.setBounds (top);
    foot.removeFromTop (6);
    normalise.setBounds (foot.removeFromLeft ((foot.getWidth() - 6) / 2));
    foot.removeFromLeft (6);
    findRoot.setBounds (foot);

    shown.clear();
}

} // namespace agate::ui
