#include "ui/views/quick/QuickView.h"

#include "dsp/build/Samples.h"
#include "dsp/engine/InstrumentModel.h"
#include "dsp/flex/Flex.h"
#include "plugin/InstrumentBuilder.h"
#include "plugin/PluginProcessor.h"
#include "ui/AgateController.h"
#include "ui/FileDrag.h"
#include "ui/InstrumentBinding.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

namespace agate::ui
{

using namespace myzel::workbench;
using quick::QuickWave;

namespace
{
    constexpr int modeRowTop = 8, modeRowHeight = 30, settingsRowHeight = 42, lfoRowHeight = 28, captionHeight = 18;
    constexpr int itemGap = 16, minWaveHeight = 96;

    const char* const lfoShapeNames[] { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Sample and hold", "Smooth random" };

    struct LfoTarget
    {
        engine::ModTarget target;
        const char* name;
        float limit, defaultAmount;
    };
    const LfoTarget lfoTargets[] {
        { engine::ModTarget::pitch, "Pitch", 24.0f, 0.5f },
        { engine::ModTarget::filter1Cutoff, "Cutoff", 96.0f, 12.0f },
        { engine::ModTarget::volume, "Level", 24.0f, 6.0f },
        { engine::ModTarget::pan, "Pan", 1.0f, 0.5f },
    };

    const LfoTarget* targetInfo (engine::ModTarget t)
    {
        for (const auto& info : lfoTargets)
            if (info.target == t)
                return &info;
        return nullptr;
    }

    void ignoreIssues (const engine::ValidationIssue&) {}

    engine::ModSource lfoSource (int lfo) { return lfo == 0 ? engine::ModSource::lfo1 : engine::ModSource::lfo2; }

    /** The first matrix slot an LFO drives (the one Quick shows and edits), or none. */
    template <typename I>
    auto lfoSlot (I& instrument, int lfo) -> decltype (&instrument.matrix.front())
    {
        for (auto& s : instrument.matrix)
            if (s.source.source == lfoSource (lfo))
                return &s;
        return nullptr;
    }

    std::int64_t resolvedEnd (const engine::Zone& z, std::int64_t frames)
    {
        return z.end == engine::endOfSample || z.end > frames ? frames : z.end;
    }

    juce::String msText (float seconds)
    {
        const auto ms = seconds * 1000.0f;
        return (ms < 9.95f ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms))) + " ms";
    }

    juce::String bpmText (double bpm) { return juce::String (bpm, 1); }

    juce::String tempoSourceText (engine::TempoSource s)
    {
        switch (s)
        {
            case engine::TempoSource::acid:       return "from acid chunk";
            case engine::TempoSource::grid:       return "from its length";
            case engine::TempoSource::loopLength: return "from its loop";
            case engine::TempoSource::manual:     break;
        }
        return "from its name";
    }

    /** The Quick sound's one zone (Classic, One Shot) in a copy being edited. */
    engine::Zone* soundZone (engine::Instrument& i)
    {
        const auto v = build::quickView (i);
        return v.has_value() && v->zone.has_value() ? &i.groups.front().zones[*v->zone] : nullptr;
    }

    std::int64_t framesOf (const engine::Instrument& i, const juce::String& sampleId)
    {
        if (const auto* s = i.findSample (sampleId); s != nullptr && s->info.has_value())
            return s->info->frames;
        return 0;
    }

    /** The slice zones in slice order, as templates for a new set (makeSlices). */
    std::vector<engine::Zone> sliceZones (const engine::Instrument& i, const build::QuickView& v)
    {
        std::vector<engine::Zone> zones;
        for (auto n : v.slices)
            zones.push_back (i.groups.front().zones[n]);
        return zones;
    }
}

//==============================================================================
/** Flex for the sound (Classic, One Shot) or every slice: on and off, Follow tempo with the tempos, Speed. */
class QuickView::FlexPill final : public juce::Component
{
public:
    FlexPill()
    {
        flex.setHelp (helpFor ("quickFlex"));
        flex.setTitle ("Flex");
        follow.setHelp (helpFor ("quickFollowTempo"));
        speed.setHelp (helpFor ("quickSpeed"));
        speed.setCompact (true);
        speed.setSegmentFont (true);
        for (auto* c : std::initializer_list<juce::Component*> { &flex, &follow, &speed })
            addAndMakeVisible (c);
    }

    void setTempo (const juce::String& own, const juce::String& source, const juce::String& host)
    {
        if (own == ownTempo && source == tempoSource && host == hostTempo)
            return;
        ownTempo = own;
        tempoSource = source;
        hostTempo = host;
        resized();
        repaint();
    }

    void setOn (bool on)
    {
        if (on != lit)
        {
            lit = on;
            repaint();
        }
    }

    /** 2: the tempos with where the sound's comes from; 1: the tempos alone; 0: no tempos. */
    int idealWidth (int tier) const
    {
        return 12 + labelWidth() + 8 + 26 + 11 + (int) follow.idealWidth() + 8 + (tier > 0 ? tempoWidth (tier > 1) + 8 : 0) + (int) speed.wellWidth() + 10;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme::current();
        const auto area = getLocalBounds().toFloat();
        g.setColour (lit ? t.selectedTint : t.panel);
        g.fillRoundedRectangle (area, 6.0f);

        g.setColour (t.text);
        g.setFont (fonts->sansSemiBold (type::control));
        g.drawText ("Flex", area.withX (12.0f).withWidth ((float) labelWidth()), juce::Justification::centredLeft, false);

        g.setColour (t.line);
        g.fillRect ((float) separatorX, area.getCentreY() - 8.0f, 1.0f, 16.0f);

        const auto font = fonts->mono (type::label);
        g.setFont (font);
        auto text = tempoArea.toFloat();
        const auto draw = [&] (const juce::String& s, juce::Colour c)
        {
            if (s.isEmpty() || text.getWidth() <= 0.0f)
                return;
            g.setColour (c);
            const auto w = std::min (text.getWidth(), textWidth (font, s));
            g.drawText (s, text.removeFromLeft (w), juce::Justification::centredLeft, false);
            text.removeFromLeft (textWidth (font, " "));
        };
        if (! showTempo)
            return;
        draw (ownTempo, t.secondary);
        if (showSource)
            draw (tempoSource, t.secondary);
        draw (juce::String::fromUTF8 ("\xe2\x86\x92"), t.secondary);
        draw (hostTempo, t.text);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        area.removeFromLeft (12 + labelWidth() + 4);
        flex.setBounds (area.removeFromLeft (30));
        area.removeFromLeft (4);
        separatorX = area.getX();
        area.removeFromLeft (8);
        follow.setBounds (area.removeFromLeft ((int) follow.idealWidth()).withSizeKeepingCentre ((int) follow.idealWidth(), 22));
        area.removeFromLeft (8);
        area.removeFromRight (10);
        speed.setBounds (area.removeFromRight ((int) speed.wellWidth()).withSizeKeepingCentre ((int) speed.wellWidth(), 22));
        area.removeFromRight (8);
        showSource = area.getWidth() >= tempoWidth (true);
        showTempo = area.getWidth() >= tempoWidth (false);
        tempoArea = area;
    }

    Switch flex { "Flex" };
    quick::CheckButton follow { "Follow tempo" };
    Segmented speed { "Speed", { juce::String::fromUTF8 ("\xc2\xbd\xc3\x97"), juce::String::fromUTF8 ("1\xc3\x97"),
                                 juce::String::fromUTF8 ("2\xc3\x97") } };

private:
    int labelWidth() const { return (int) std::ceil (textWidth (fonts->sansSemiBold (type::control), "Flex")); }

    int tempoWidth (bool withSource) const
    {
        const auto font = fonts->mono (type::label);
        auto w = textWidth (font, ownTempo + " " + juce::String::fromUTF8 ("\xe2\x86\x92") + " " + hostTempo);
        if (withSource)
            w += textWidth (font, " " + tempoSource);
        return (int) std::ceil (w) + 2;
    }

    juce::SharedResourcePointer<Fonts> fonts;
    juce::String ownTempo, tempoSource, hostTempo;
    juce::Rectangle<int> tempoArea;
    int separatorX = 0;
    bool lit = false, showSource = true, showTempo = true;
};

Switch& QuickView::getFlexSwitch() noexcept { return flexPill->flex; }
Segmented& QuickView::getSpeed() noexcept { return flexPill->speed; }

//==============================================================================
QuickView::QuickView (EditorModel& m) : View (m), flexPill (std::make_unique<FlexPill>())
{
    setOpaque (true);
    setTitle ("Quick");
    random.setSeed (0x51756963);

    modes.setHelp (helpFor ("quickMode"));
    modes.getIndex = [this] { return quick().has_value() ? (int) quick()->mode : -1; };
    modes.setIndex = [this] (int i) { chooseMode ((engine::QuickMode) juce::jlimit (0, 3, i)); };
    addAndMakeVisible (modes);
    addAndMakeVisible (*flexPill);
    addAndMakeVisible (wave);

    wave.onMarker = [this] (QuickWave::Marker k, int index, std::int64_t f, QuickWave::Phase p) { markerEdit (k, index, f, p); };
    wave.onSelect = [this] (int slice)
    {
        if (now().has_value() && slice >= 0 && slice < (int) quick()->slices.size())
            model.selectZones ({ model.instrument().groups.front().zones[quick()->slices[(size_t) slice]].id });
    };
    wave.onAudition = [this] (int slice, bool on)
    {
        if (on)
            audition (slice);
        else
            endAudition();
    };
    wave.onAdd = [this] (std::int64_t f) { addMarker (f); };
    wave.onDelete = [this] (int index) { deleteMarker (index); };
    wave.snap = [this] (std::int64_t f) { return snapped (f); };

    auto& pill = *flexPill;
    pill.flex.onClick = [this]
    {
        const auto on = ! flexPill->flex.getToggleState();
        flexEdit (on ? "Flex on" : "Flex off", [on] (engine::FlexSettings& f) { f.enabled = on; });
    };
    pill.follow.onClick = [this]
    {
        const auto follow = ! flexPill->follow.getToggleState();
        flexEdit (follow ? "Follow tempo" : "Keep speed", [follow] (engine::FlexSettings& f)
                  { f.mode = follow ? engine::FlexMode::followTempo : engine::FlexMode::keepSpeed; });
    };
    pill.speed.getIndex = [this]
    {
        const auto* z = quick().has_value() ? (quick()->slices.empty() ? (quick()->zone.has_value() ? &model.instrument().groups.front().zones[*quick()->zone] : nullptr)
                                                                     : &model.instrument().groups.front().zones[quick()->slices.front()])
                                            : nullptr;
        if (z == nullptr || ! z->flex.has_value())
            return 1;
        const auto s = z->flex->speed;
        return juce::approximatelyEqual (s, 0.5f) ? 0 : juce::approximatelyEqual (s, 2.0f) ? 2 : juce::approximatelyEqual (s, 1.0f) ? 1 : -1;
    };
    pill.speed.setIndex = [this] (int i)
    {
        const float speeds[] { 0.5f, 1.0f, 2.0f };
        const auto s = speeds[juce::jlimit (0, 2, i)];
        flexEdit ("Set Flex speed", [s] (engine::FlexSettings& f) { f.speed = s; });
    };

    makeBindings();

    sliceBy.setHelp (helpFor ("quickSliceBy"));
    sliceBy.onClick = [this]
    {
        juce::PopupMenu menu;
        const auto method = model.instrument().quick.has_value() ? model.instrument().quick->slice.method : engine::SliceMethod::transient;
        const char* names[] { "Transients", "Beats", "Equal divisions", "Manual" };
        for (int i = 0; i < 4; ++i)
            menu.addItem (i + 1, names[i], true, (int) method == i);
        showMenu (sliceBy, menu, [this] (int item)
        {
            if (item >= 1 && item <= 4)
                slice ([item] (engine::QuickSettings::Slice& s) { s.method = (engine::SliceMethod) (item - 1); });
        });
    };
    beatDivision.setHelp (helpFor ("quickBeat"));
    beatDivision.setMonoText (true);
    beatDivision.onClick = [this]
    {
        juce::PopupMenu menu;
        const auto now = model.instrument().quick.has_value() ? model.instrument().quick->slice.beatDivision : engine::NoteValue {};
        const std::pair<engine::SyncDivision, const char*> values[] { { engine::SyncDivision::quarter, "1/4" }, { engine::SyncDivision::eighth, "1/8" },
                                                                      { engine::SyncDivision::sixteenth, "1/16" }, { engine::SyncDivision::thirtySecond, "1/32" } };
        for (int i = 0; i < 4; ++i)
            menu.addItem (i + 1, values[i].second, true, now.division == values[i].first && now.feel == engine::SyncFeel::straight);
        showMenu (beatDivision, menu, [this, values] (int item)
        {
            if (item >= 1 && item <= 4)
                slice ([d = values[item - 1].first] (engine::QuickSettings::Slice& s) { s.beatDivision = { d, engine::SyncFeel::straight }; });
        });
    };

    keyMode.setHelp (helpFor ("quickKeys"));
    keyMode.setCompact (true);
    keyMode.getIndex = [this] { return model.instrument().quick.has_value() ? (int) model.instrument().quick->slice.keyMode : 0; };
    keyMode.setIndex = [this] (int i)
    {
        sliceSettingsEdit ("Set slice keys", [i] (engine::QuickSettings::Slice& s) { s.keyMode = (engine::SliceKeyMode) juce::jlimit (0, 2, i); });
    };
    playback.setHelp (helpFor ("quickPlayback"));
    playback.setCompact (true);
    playback.getIndex = [this] { return model.instrument().quick.has_value() ? (int) model.instrument().quick->slice.playMode : 0; };
    playback.setIndex = [this] (int i)
    {
        sliceSettingsEdit ("Set slice playback", [i] (engine::QuickSettings::Slice& s) { s.playMode = (engine::SlicePlayMode) juce::jlimit (0, 1, i); });
    };

    dragMidi.setHelp (helpFor ("quickDragMidi"));
    dragMidi.makeFile = [this] { return dragMidiFile(); };
    dragMidi.onClick = [this] { model.controller().flash ("Drag MIDI", "Drag the button onto a track in the host to drop the slices' pattern there."); };

    loopMode.setHelp (helpFor ("quickLoop"));
    loopMode.setCompact (true);
    loopMode.getIndex = [this]
    {
        const auto* z = quick().has_value() && quick()->zone.has_value() ? &model.instrument().groups.front().zones[*quick()->zone] : nullptr;
        return z != nullptr ? (int) z->loop.mode : 0;
    };
    loopMode.setIndex = [this] (int i)
    {
        now();
        model.edit ("Set loop", [this, i] (engine::Instrument& inst)
        {
            const auto* z = soundZone (inst);
            if (z == nullptr)
                return;
            auto loop = z->loop;
            loop.mode = (engine::LoopMode) juce::jlimit (0, 3, i);
            const auto end = resolvedEnd (*z, soundFrames);
            if (loop.mode != engine::LoopMode::off && (loop.end == engine::endOfSample || loop.end > end || loop.end <= loop.start || loop.start < z->start))
            {
                // A loop turned on with none set: the sound's second half.
                loop.start = z->start + (end - z->start) / 2;
                loop.end = end;
            }
            inst = build::setClassic (std::move (inst), z->rootKey, z->fineTune, loop, random);
        });
    };

    direction.setHelp (helpFor ("quickDirection"));
    direction.setCompact (true);
    direction.getIndex = [this]
    {
        const auto* z = quick().has_value() && quick()->zone.has_value() ? &model.instrument().groups.front().zones[*quick()->zone] : nullptr;
        return z != nullptr && z->reverse ? 1 : 0;
    };
    direction.setIndex = [this] (int i)
    {
        model.edit (i == 1 ? "Reverse the sound" : "Play the sound forwards", [this, i] (engine::Instrument& inst)
        {
            if (const auto* z = soundZone (inst))
                inst = build::setOneShot (std::move (inst), z->fadeIn, z->fadeOut, i == 1, random);
        });
    };

    recordButton.setHelp (helpFor ("quickRecord"));
    recordButton.setText ("Record");
    recordButton.onClick = [this] { toggleRecording(); };
    recordStart.setHelp (helpFor ("quickRecordStart"));
    recordStart.setCompact (true);
    recordStart.getIndex = [this] { return model.instrument().quick.has_value() ? (int) model.instrument().quick->record.start : 0; };
    recordStart.setIndex = [this] (int i)
    {
        model.edit ("Set record start", [i] (engine::Instrument& inst)
                    { build::quickSettings (inst).record.start = (engine::RecordStart) juce::jlimit (0, 1, i); });
    };

    openButton.setHelp (helpFor ("quickOpenInstrument"));
    openButton.setText (juce::String::fromUTF8 ("Open as instrument \xe2\x80\xba"));
    openButton.onClick = [this] { openAsInstrument(); };

    for (int n = 0; n < 2; ++n)
    {
        auto& l = lfos[(size_t) n];
        const auto prefix = "LFO " + juce::String (n + 1) + " ";
        l.shape = std::make_unique<MenuButton> (prefix + "shape");
        l.shape->setHelp (helpFor ("quickLfoShape"));
        l.shape->onClick = [this, n] { showLfoShapeMenu (n); };
        l.target = std::make_unique<MenuButton> (prefix + "target");
        l.target->setHelp (helpFor ("quickLfoTarget"));
        l.target->onClick = [this, n] { showLfoTargetMenu (n); };
        l.rate->setTitle (prefix + "rate");
        l.amount->setTitle (prefix + "amount");
        for (auto* c : std::initializer_list<juce::Component*> { l.shape.get(), l.rate.get(), l.target.get(), l.amount.get() })
            addAndMakeVisible (c);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &sliceBy, sensitivity.get(), &beatDivision, divisions.get(), startKey.get(), &keyMode,
                                                            &playback, sliceFadeIn.get(), sliceFadeOut.get(), &dragMidi, root.get(), fine.get(),
                                                            &loopMode, crossfade.get(), fadeIn.get(), fadeOut.get(), &direction, &recordButton,
                                                            &recordStart, threshold.get(), maxLength.get(), &meter, &openButton })
        addChildComponent (c);

    refresh();
}

QuickView::~QuickView() { endAudition(); }

//==============================================================================
void QuickView::makeBindings()
{
    const auto own = [this] (auto binding) -> ValueBinding&
    {
        bindings.push_back (std::move (binding));
        return *bindings.back();
    };
    const auto field = [] (ValueBinding& b, const juce::String& title, int box)
    {
        auto f = std::make_unique<ValueField> (b, juce::String());
        f->setTitle (title);
        f->setWidths (0.0f, (float) box);
        return f;
    };
    const auto sliceValue = [this] (std::function<float (const engine::QuickSettings::Slice&)> read)
    {
        return [this, read] (const EditorModel& m) -> std::optional<float>
        {
            if (! quick().has_value() || quick()->mode != engine::QuickMode::slice || ! m.instrument().quick.has_value())
                return std::nullopt;
            return read (m.instrument().quick->slice);
        };
    };
    const auto sliceSet = [this] (std::function<void (engine::QuickSettings::Slice&, float)> write)
    {
        return [this, write] (EditorModel& m, engine::Instrument& i, float v)
        {
            auto s = build::quickSettings (i).slice;
            write (s, v);
            int unmapped = 0;
            auto next = build::applySliceSettings (i, s, random, &unmapped);
            if (unmapped > 0)
            {
                m.controller().flash ("Start key", juce::String (unmapped) + " slices would fall beyond key 127: choose a lower start key.");
                return false;
            }
            i = std::move (next);
            return true;
        };
    };

    startKey = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
        "quickStartKey", "Set slice start key", { 0.0f, 127.0f, 1.0f }, 36.0f, 1.0f / 127.0f,
        sliceValue ([] (const auto& s) { return (float) s.startKey; }),
        sliceSet ([] (auto& s, float v) { s.startKey = juce::roundToInt (v); }),
        [] (float v) { return quick::keyName (juce::roundToInt (v)); },
        [] (const juce::String& t) -> std::optional<float>
        {
            if (const auto k = quick::parseKey (t))
                return (float) *k;
            return std::nullopt;
        } })), "Start key", 52);

    const auto fadeSpec = [&] (const char* id, const char* name, bool in)
    {
        return std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
            id, name, { 0.0f, 0.05f, 0.0001f, 0.5f }, in ? 0.001f : 0.005f, 0.02f,
            sliceValue ([in] (const auto& s) { return in ? s.fadeIn : s.fadeOut; }),
            sliceSet ([in] (auto& s, float v) { (in ? s.fadeIn : s.fadeOut) = v; }),
            [] (float v) { return msText (v); }, {} });
    };
    sliceFadeIn = field (own (fadeSpec ("quickSliceFadeIn", "Set slice fade in", true)), "Slice fade in", 60);
    sliceFadeOut = field (own (fadeSpec ("quickSliceFadeOut", "Set slice fade out", false)), "Slice fade out", 60);

    const auto settings = [this] { return model.instrument().quick.has_value() ? model.instrument().quick->slice : engine::QuickSettings::Slice {}; };
    sensitivity = std::make_unique<quick::QuickSlider> (own (std::make_unique<quick::DeferredBinding> (quick::DeferredBinding::Spec {
        "quickSensitivity", { 0.0f, 1.0f, 0.01f }, 0.5f, 0.05f,
        [settings] { return settings().sensitivity; },
        [this] (float v) { slice ([v] (engine::QuickSettings::Slice& s) { s.sensitivity = v; }); },
        [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; } })), "Sensitivity");

    divisions = field (own (std::make_unique<quick::DeferredBinding> (quick::DeferredBinding::Spec {
        "quickDivisions", { 2.0f, 64.0f, 1.0f }, 16.0f, 1.0f / 62.0f,
        [settings] { return (float) settings().divisions; },
        [this] (float v) { slice ([v] (engine::QuickSettings::Slice& s) { s.divisions = juce::roundToInt (v); }); },
        [] (float v) { return juce::String (juce::roundToInt (v)); } })), "Divisions", 48);

    // The sound's zone: Classic and One Shot.
    const auto zoneValue = [this] (std::function<float (const engine::Zone&)> read)
    {
        return [this, read] (const EditorModel& m) -> std::optional<float>
        {
            if (! quick().has_value() || ! quick()->zone.has_value())
                return std::nullopt;
            return read (m.instrument().groups.front().zones[*quick()->zone]);
        };
    };

    root = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
        "quickRoot", "Set root key", { 0.0f, 127.0f, 1.0f }, 60.0f, 1.0f / 127.0f,
        zoneValue ([] (const engine::Zone& z) { return (float) z.rootKey; }),
        [] (EditorModel&, engine::Instrument& i, float v)
        {
            auto* z = soundZone (i);
            if (z == nullptr)
                return false;
            z->rootKey = juce::roundToInt (v);
            return true;
        },
        [] (float v) { return quick::keyName (juce::roundToInt (v)); },
        [] (const juce::String& t) -> std::optional<float>
        {
            if (const auto k = quick::parseKey (t))
                return (float) *k;
            return std::nullopt;
        } })), "Root key", 52);

    fine = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
        "quickFine", "Set fine tune", { -100.0f, 100.0f, 1.0f }, 0.0f, 1.0f / 200.0f,
        zoneValue ([] (const engine::Zone& z) { return z.fineTune; }),
        [] (EditorModel&, engine::Instrument& i, float v)
        {
            auto* z = soundZone (i);
            if (z == nullptr)
                return false;
            z->fineTune = v;
            return true;
        },
        [] (float v) { return signedText (v, 0, "ct"); }, {} })), "Fine tune", 60);

    crossfade = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
        "quickCrossfade", "Set loop crossfade", { 0.0f, 1.0f, 0.001f, 0.4f }, 0.0f, 0.02f,
        zoneValue ([this] (const engine::Zone& z) { return soundRate > 0.0 ? (float) ((double) z.loop.crossfade / soundRate) : 0.0f; }),
        [this] (EditorModel&, engine::Instrument& i, float v)
        {
            const auto* z = soundZone (i);
            if (z == nullptr || soundRate <= 0.0)
                return false;
            auto loop = z->loop;
            loop.crossfade = (std::int64_t) std::llround (v * soundRate);
            i = build::setClassic (std::move (i), z->rootKey, z->fineTune, loop, random);
            return true;
        },
        [] (float v) { return secondsText (v); }, {} })), "Crossfade", 64);

    const auto oneShotFade = [&] (const char* id, const char* name, bool in)
    {
        return std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
            id, name, { 0.0f, 4.0f, 0.001f, 0.35f }, 0.0f, 0.02f,
            zoneValue ([this, in] (const engine::Zone& z) { return soundRate > 0.0 ? (float) ((double) (in ? z.fadeIn : z.fadeOut) / soundRate) : 0.0f; }),
            [this, in] (EditorModel&, engine::Instrument& i, float v)
            {
                const auto* z = soundZone (i);
                if (z == nullptr || soundRate <= 0.0)
                    return false;
                const auto frames = (std::int64_t) std::llround (v * soundRate);
                const auto length = resolvedEnd (*z, soundFrames) - z->start;
                const auto fi = in ? std::min (frames, length - z->fadeOut) : z->fadeIn;
                const auto fo = in ? z->fadeOut : std::min (frames, length - z->fadeIn);
                i = build::setOneShot (std::move (i), std::max<std::int64_t> (0, fi), std::max<std::int64_t> (0, fo), z->reverse, random);
                return true;
            },
            [] (float v) { return secondsText (v); }, {} });
    };
    fadeIn = field (own (oneShotFade ("quickFadeIn", "Set fade in", true)), "Fade in", 64);
    fadeOut = field (own (oneShotFade ("quickFadeOut", "Set fade out", false)), "Fade out", 64);

    const auto recordValue = [] (std::function<float (const engine::QuickSettings::Record&)> read)
    {
        return [read] (const EditorModel& m) -> std::optional<float>
        {
            return read (m.instrument().quick.has_value() ? m.instrument().quick->record : engine::QuickSettings::Record {});
        };
    };
    threshold = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
        "quickThreshold", "Set record threshold", { -90.0f, 0.0f, 1.0f }, -40.0f, 1.0f / 90.0f,
        recordValue ([] (const auto& r) { return r.thresholdDb; }),
        [] (EditorModel&, engine::Instrument& i, float v) { build::quickSettings (i).record.thresholdDb = v; return true; },
        [] (float v) { return withMinus (juce::String (juce::roundToInt (v)) + " dB"); }, {} })), "Threshold", 60);
    maxLength = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
        "quickMaxLength", "Set record length", { 1.0f, 300.0f, 1.0f, 0.4f }, 60.0f, 1.0f / 60.0f,
        recordValue ([] (const auto& r) { return r.maxSeconds; }),
        [] (EditorModel&, engine::Instrument& i, float v) { build::quickSettings (i).record.maxSeconds = v; return true; },
        [] (float v) { return juce::String (juce::roundToInt (v)) + " s"; }, {} })), "Longest take", 52);

    for (int n = 0; n < 2; ++n)
    {
        auto& l = lfos[(size_t) n];
        l.rate = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
            "quickLfoRate", "Set LFO " + juce::String (n + 1) + " rate", { 0.01f, 100.0f, 0.01f, 0.3f }, 5.0f, 0.02f,
            [n] (const EditorModel& m) -> std::optional<float> { return m.instrument().voice.lfo[(size_t) n].rateHz; },
            [n] (EditorModel&, engine::Instrument& i, float v)
            {
                auto& lfo = i.voice.lfo[(size_t) n];
                lfo.rateHz = v;
                lfo.sync = false;
                return true;
            },
            [] (float v) { return juce::String (v, v < 10.0f ? 2 : 1) + " Hz"; }, {} })), "LFO " + juce::String (n + 1) + " rate", 64);

        l.amount = field (own (std::make_unique<quick::QuickBinding> (model, quick::QuickBinding::Spec {
            "quickLfoAmount", "Set LFO " + juce::String (n + 1) + " amount", { -1.0f, 1.0f, 0.001f }, 0.0f, 0.01f,
            [n] (const EditorModel& m) -> std::optional<float>
            {
                const auto* slot = lfoSlot (m.instrument(), n);
                const auto* info = slot != nullptr ? targetInfo (slot->target) : nullptr;
                if (info == nullptr)
                    return std::nullopt;
                return slot->amount / info->limit;
            },
            [n] (EditorModel&, engine::Instrument& i, float v)
            {
                auto* slot = lfoSlot (i, n);
                const auto* info = slot != nullptr ? targetInfo (slot->target) : nullptr;
                if (info == nullptr)
                    return false;
                slot->amount = v * info->limit;
                return true;
            },
            [this, n] (float v)
            {
                const auto* slot = lfoSlot (model.instrument(), n);
                const auto* info = slot != nullptr ? targetInfo (slot->target) : nullptr;
                if (info == nullptr)
                    return juce::String ("Off");
                const auto a = v * info->limit;
                if (info->target == engine::ModTarget::pan)
                    return signedText (a * 100.0f, 0, "%");
                if (info->target == engine::ModTarget::volume)
                    return signedText (a, 1, "dB");
                return signedText (a, std::abs (a) < 10.0f ? 2 : 1, "st");
            }, {} })), "LFO " + juce::String (n + 1) + " amount", 66);
    }
}

//==============================================================================
void QuickView::modelChanged (unsigned changes)
{
    if ((changes & (EditorModel::instrumentChanged | EditorModel::selectionChanged | EditorModel::loadChanged | EditorModel::uiStateChanged
                    | EditorModel::scopeChanged)) != 0)
        refresh();
}

const std::optional<build::QuickView>& QuickView::quick() const
{
    if (const auto revision = model.instrumentRevision(); viewRevision != revision)
    {
        view = build::quickView (model.instrument());
        viewRevision = revision;
    }
    return view;
}

const std::optional<build::QuickView>& QuickView::now()
{
    model.catchUp();
    if (shownRevision != model.instrumentRevision())
        refresh();
    return quick();
}

void QuickView::readSound()
{
    const auto& inst = model.instrument();
    shownRevision = model.instrumentRevision();
    soundName = {};
    soundInfo = {};
    soundFrames = 0;
    soundRate = 0.0;
    sliceHandles.clear();
    zoneHandle = engine::noHandle;

    juce::String key;
    stream::SampleSource source;
    if (quick().has_value() && quick()->sampleId.isNotEmpty())
    {
        const auto* ref = inst.findSample (quick()->sampleId);
        soundName = ref != nullptr ? (ref->name.isNotEmpty() ? ref->name : juce::File (ref->path).getFileName()) : juce::String ("Sound");
        soundFrames = framesOf (inst, quick()->sampleId);
        soundRate = build::sampleRateOf (inst, quick()->sampleId);

        for (const auto& loc : model.sampleLocations())
            if (loc.sampleId == quick()->sampleId && loc.status == formats::SampleStatus::found && ref != nullptr)
            {
                source = { loc.file, ref->container, ref->fingerprint };
                key = quick()->sampleId + "|" + loc.file.getFullPathName() + "|" + ref->container.entry + "|" + juce::String (ref->container.index)
                      + "|" + juce::String::toHexString ((juce::int64) ref->fingerprint.xxh64);
            }

        // A sound whose header the document did not cache takes its length from the reading.
        if (const auto* s = peaks.summary(); s != nullptr && s->key == key && soundFrames <= 0)
        {
            soundFrames = s->frames;
            soundRate = s->rate;
        }

        const auto& zones = inst.groups.front().zones;
        for (auto i : quick()->slices)
            sliceHandles.push_back (zones[i].handle);
        if (quick()->zone.has_value())
            zoneHandle = zones[*quick()->zone].handle;

        soundInfo = juce::String (" ") + juce::String::fromUTF8 ("\xc2\xb7 ") + juce::String ((double) soundFrames / std::max (1.0, soundRate), 2) + " s "
                    + juce::String::fromUTF8 ("\xc2\xb7 ") + juce::String (soundRate / 1000.0, 1) + " kHz";
        if (! quick()->slices.empty())
            soundInfo << " " << juce::String::fromUTF8 ("\xc2\xb7 ") << juce::String ((int) quick()->slices.size()) << " slices";
    }
    peaks.request (key, source);
}

QuickWave::Content QuickView::makeContent() const
{
    QuickWave::Content c;
    const auto& inst = model.instrument();

    if (! quick().has_value())
    {
        c.message = "Quick plays one sound. This instrument has " + juce::String ((int) inst.groups.size()) + " groups"
                    + (inst.groups.size() == 1 ? juce::String (" with several sounds") : juce::String()) + ": edit it in the Map.";
        if (inst.groups.size() == 1)
            c.message = "Quick plays one sound, and this group maps several: edit it in the Map.";
        return c;
    }

    c.mode = quick()->mode;
    if (quick()->sampleId.isEmpty())
    {
        c.message = quick()->mode == engine::QuickMode::record ? "Press Record to capture the input; the take lands in Classic."
                                                              : "Drop a sound here, or choose Record to capture one.";
        return c;
    }

    c.frames = soundFrames;
    c.rate = soundRate;
    const auto& zones = inst.groups.front().zones;

    if (! quick()->slices.empty())
    {
        c.markers = build::sliceMarkers (inst);
        if (! c.markers.empty() && c.markers.back() == engine::endOfSample)
            c.markers.back() = soundFrames;
        for (auto i : quick()->slices)
            c.keys.push_back (zones[i].rootKey);

        if (const auto* focus = model.focusZone())
            for (size_t n = 0; n < quick()->slices.size(); ++n)
                if (zones[quick()->slices[n]].id == focus->id)
                    c.selected = (int) n;

        const auto& first = zones[quick()->slices.front()];
        if (first.flex.has_value() && first.flex->tempo > 0.0 && soundRate > 0.0)
            c.beatFrames = 60.0 / first.flex->tempo * soundRate;
        c.start = c.markers.empty() ? 0 : c.markers.front();
        c.end = c.markers.empty() ? soundFrames : c.markers.back();
    }
    else if (quick()->zone.has_value())
    {
        const auto& z = zones[*quick()->zone];
        c.start = z.start;
        c.end = resolvedEnd (z, soundFrames);
        c.loopMode = z.loop.mode;
        c.loopStart = z.loop.start;
        c.loopEnd = z.loop.end == engine::endOfSample ? c.end : z.loop.end;
        c.crossfade = z.loop.crossfade;
        c.fadeIn = z.fadeIn;
        c.fadeOut = z.fadeOut;
        c.reverse = z.reverse;
        if (z.flex.has_value() && z.flex->tempo > 0.0 && soundRate > 0.0)
            c.beatFrames = 60.0 / z.flex->tempo * soundRate;
    }
    else
    {
        c.start = 0;
        c.end = soundFrames;
    }

    // Record shows what Classic would play, without its marks.
    if (c.mode == engine::QuickMode::record)
        c.loopMode = engine::LoopMode::off;
    return c;
}

void QuickView::refresh()
{
    wave.setZoom (juce::jlimit (1, 8, model.uiValue (uistate::quickZoom, "1").toString().getIntValue()));
    readSound();
    if (held.has_value())
    {
        // An undo, a drop or a new slicing under the press: what it plays is no longer what the view shows.
        const auto* z = model.findZone (held->zoneId).second;
        if (z == nullptr || z->rootKey != held->key || z->sampleId != held->sampleId || z->start != held->start || z->end != held->end)
            endAudition();
    }
    wave.setContent (makeContent());
    wave.setPeaks (peaks.summary(), peaksRevision);

    const auto mode = quick().has_value() ? quick()->mode : engine::QuickMode::classic;
    const auto quickShown = quick().has_value();
    const auto hasSound = quickShown && quick()->sampleId.isNotEmpty();
    const auto slices = quickShown && mode == engine::QuickMode::slice;

    modes.setDimmed (! quickShown);
    modes.update();

    // Flex: every slice's, else the sound's zone's.
    const engine::Zone* flexZone = nullptr;
    if (hasSound)
    {
        const auto& zones = model.instrument().groups.front().zones;
        flexZone = ! quick()->slices.empty() ? &zones[quick()->slices.front()] : quick()->zone.has_value() ? &zones[*quick()->zone] : nullptr;
    }
    const auto flex = flexZone != nullptr && flexZone->flex.has_value() ? *flexZone->flex : engine::FlexSettings {};
    auto& pill = *flexPill;
    pill.setVisible (hasSound && mode != engine::QuickMode::record);
    pill.flex.setToggleState (flex.enabled, juce::dontSendNotification);
    pill.follow.setToggleState (flex.mode == engine::FlexMode::followTempo, juce::dontSendNotification);
    pill.setOn (flex.enabled);
    pill.speed.update();
    const auto host = model.processor().getHostTempo();
    pill.setTempo (bpmText (flex.tempo) + " BPM", tempoSourceText (flex.tempoSource), host > 0.0 ? bpmText (host) : juce::String ("no host tempo"));

    for (auto* c : std::initializer_list<Segmented*> { &keyMode, &playback, &loopMode, &direction, &recordStart })
        c->update();
    for (auto* f : { startKey.get(), sliceFadeIn.get(), sliceFadeOut.get(), divisions.get(), root.get(), fine.get(), crossfade.get(), fadeIn.get(),
                     fadeOut.get(), threshold.get(), maxLength.get() })
        f->update();
    sensitivity->update();

    if (const auto* z = quick().has_value() && quick()->zone.has_value() ? &model.instrument().groups.front().zones[*quick()->zone] : nullptr)
        crossfade->setDimmed (z->loop.mode == engine::LoopMode::off);
    threshold->setDimmed (model.instrument().quick.has_value() && model.instrument().quick->record.start == engine::RecordStart::now);

    const auto method = model.instrument().quick.has_value() ? model.instrument().quick->slice.method : engine::SliceMethod::transient;
    const char* methodNames[] { "Transients", "Beats", "Equal", "Manual" };
    sliceBy.setText (methodNames[(int) method]);
    const auto beat = model.instrument().quick.has_value() ? model.instrument().quick->slice.beatDivision : engine::NoteValue {};
    beatDivision.setText ("1/" + juce::String (juce::roundToInt (4.0 / beat.beats())));
    dragMidi.setEnabled (slices && ! quick()->slices.empty());
    openButton.setText (quickShown ? juce::String::fromUTF8 ("Open as instrument \xe2\x80\xba") : juce::String::fromUTF8 ("Show the Map \xe2\x80\xba"));

    for (int n = 0; n < 2; ++n)
    {
        auto& l = lfos[(size_t) n];
        const auto& settings = model.instrument().voice.lfo[(size_t) n];
        l.shape->setText (lfoShapeNames[(int) settings.shape]);
        const auto* slot = lfoSlot (model.instrument(), n);
        const auto* info = slot != nullptr ? targetInfo (slot->target) : nullptr;
        juce::String target = juce::String::fromUTF8 ("\xe2\x86\x92 ") + (info != nullptr ? juce::String (info->name) : juce::String ("Off"));
        if (info != nullptr && slot->via.source == engine::ModSource::modWheel)
            target << juce::String::fromUTF8 (" \xc2\xb7 wheel");
        l.target->setText (target);
        l.rate->update();
        l.amount->update();
        l.amount->setDimmed (info == nullptr);
        l.rate->setDimmed (info == nullptr);
    }

    captionText = slices && ! quick()->slices.empty()
                      ? "Slices 1" + juce::String::fromUTF8 ("\xe2\x80\x93") + juce::String ((int) quick()->slices.size()) + " play from "
                            + quick::keyName (model.instrument().groups.front().zones[quick()->slices.front()].rootKey) + "; the bar above the keys marks them."
                      : juce::String();

    resized();
    repaint();
}

//==============================================================================
void QuickView::frame (double)
{
    if (replacing != nullptr && replacing->finished())
    {
        const auto failed = replacing->status() != build::Operation::Status::done;
        replacing.reset();
        auto& history = model.processor().getUndoManager();
        if (failed && history.canUndo() && history.getUndoDescription() == "Clear the sound")
            model.controller().undo();
    }

    if (peaks.poll())
    {
        ++peaksRevision;
        if (soundFrames <= 0)
            wave.setContent ((readSound(), makeContent()));
        wave.setPeaks (peaks.summary(), peaksRevision);
    }

    // The voices on the sound: playheads, and the slices they light.
    const auto& tele = model.telemetry();
    std::vector<std::int64_t> heads;
    std::vector<int> lit;
    for (const auto& v : tele.voices)
    {
        if (v.zone == engine::noHandle)
            continue;
        if (v.zone == zoneHandle)
            heads.push_back (v.frame);
        for (size_t n = 0; n < sliceHandles.size(); ++n)
            if (sliceHandles[n] == v.zone)
            {
                heads.push_back (v.frame);
                lit.push_back ((int) n);
            }
    }
    std::sort (heads.begin(), heads.end());
    std::sort (lit.begin(), lit.end());
    lit.erase (std::unique (lit.begin(), lit.end()), lit.end());
    wave.setPlayheads (std::move (heads), std::move (lit));
    wave.frame();

    if (quick().has_value() && quick()->mode == engine::QuickMode::record)
    {
        const auto peak = model.processor().getRecorder().takePeak();
        const auto db = peak > 0.0f ? juce::Decibels::gainToDecibels (peak, -90.0f) : -90.0f;
        // A peak meter's fall: 24 dB a second, as the lane's meters.
        meterDb = std::max (db, meterDb - 24.0f / 60.0f);
        const auto& q = model.instrument().quick;
        const auto start = q.has_value() ? q->record.start : engine::RecordStart::now;
        meter.setLevel (meterDb, start == engine::RecordStart::threshold ? std::optional<float> (q->record.thresholdDb) : std::nullopt);
    }

    updateTexts();
}

std::shared_ptr<build::RecordOperation> QuickView::recordingOperation() const
{
    auto op = recording.lock();
    return op != nullptr && ! op->finished() ? op : nullptr;
}

void QuickView::updateTexts()
{
    juce::String text;
    auto buttonText = juce::String ("Record");
    auto progress = -1.0f;

    if (const auto op = recordingOperation())
    {
        buttonText = "Stop";
        switch (op->stage())
        {
            case build::RecordOperation::Stage::waiting:
            {
                const auto& q = model.instrument().quick;
                text = q.has_value() && q->record.start == engine::RecordStart::threshold
                           ? "Waiting for " + withMinus (juce::String (juce::roundToInt (q->record.thresholdDb)) + " dB")
                           : juce::String ("Waiting for audio");
                break;
            }
            case build::RecordOperation::Stage::recording:
            {
                const auto rate = model.processor().getRecorder().rate();
                text = "Recording " + juce::String ((double) op->framesRecorded() / std::max (1.0, rate), 1) + " s";
                break;
            }
            case build::RecordOperation::Stage::writing:   text = "Writing the take"; buttonText = "Writing"; break;
            case build::RecordOperation::Stage::analysing: text = "Finding its pitch"; buttonText = "Loading"; break;
        }
    }
    else if (quick().has_value() && quick()->mode == engine::QuickMode::record && ! model.processor().isRecordInputOn())
    {
        text = "The Record input is off: turn on the plugin's second input in the host.";
    }

    if (model.operationProgress() >= 0.0f && model.operationName().isNotEmpty() && recordingOperation() == nullptr)
        progress = model.operationProgress();

    if (text != recordText)
    {
        recordText = text;
        repaint();
    }
    recordButton.setText (buttonText);
    recordButton.setProgress (recordingOperation() != nullptr ? 1.0f : -1.0f);

    // An operation under way (slicing, a drop) shows on the mode row.
    const auto info = progress >= 0.0f ? model.operationName() + " " + juce::String (juce::roundToInt (progress * 100.0f)) + " %" : juce::String();
    if (info != operationText)
    {
        operationText = info;
        repaint (0, 0, getWidth(), modeRowTop + modeRowHeight);
    }
}

//==============================================================================
void QuickView::chooseMode (engine::QuickMode mode)
{
    if (! now().has_value())
    {
        model.controller().flash ("Mode", "Quick shows an instrument of one group playing one sound.");
        return;
    }
    if (mode == quick()->mode)
        return;
    model.endGesture();
    model.follow (model.builder().setQuickMode (mode));
}

void QuickView::slice (const std::function<void (engine::QuickSettings::Slice&)>& change)
{
    if (! now().has_value() || quick()->sampleId.isEmpty())
        return;
    auto s = model.instrument().quick.has_value() ? model.instrument().quick->slice : engine::QuickSettings::Slice {};
    change (s);
    model.endGesture();
    model.follow (model.builder().slice (s));
}

bool QuickView::sliceSettingsEdit (const juce::String& name, const std::function<void (engine::QuickSettings::Slice&)>& change)
{
    if (! now().has_value() || quick()->slices.empty())
        return false;
    auto refused = false;
    const auto done = model.edit (name, [&] (engine::Instrument& i)
    {
        auto s = build::quickSettings (i).slice;
        change (s);
        int unmapped = 0;
        auto next = build::applySliceSettings (i, s, random, &unmapped);
        if (unmapped > 0)
            refused = true;
        else
            i = std::move (next);
    });
    if (refused)
        model.controller().flash (name.fromFirstOccurrenceOf ("Set ", false, false).toUpperCase().substring (0, 1)
                                      + name.fromFirstOccurrenceOf ("Set ", false, false).substring (1),
                                  "Slices would fall beyond key 127: choose a lower start key.");
    return done;
}

void QuickView::flexEdit (const juce::String& name, const std::function<void (engine::FlexSettings&)>& change)
{
    if (! now().has_value() || quick()->sampleId.isEmpty())
        return;
    model.edit (name, [&] (engine::Instrument& i)
    {
        const auto v = build::quickView (i);
        if (! v.has_value())
            return;
        auto& zones = i.groups.front().zones;
        if (! v->slices.empty())
        {
            auto f = zones[v->slices.front()].flex.value_or (engine::FlexSettings {});
            change (f);
            i = build::setSliceFlex (std::move (i), f.enabled, f.type, f.mode, f.speed);
        }
        else if (v->zone.has_value())
        {
            auto f = zones[*v->zone].flex.value_or (engine::FlexSettings {});
            change (f);
            zones[*v->zone].flex = f;
        }
    });
}

void QuickView::audition (int sliceIndex)
{
    endAudition();

    if (! now().has_value() || quick()->sampleId.isEmpty())
        return;
    const auto& zones = model.instrument().groups.front().zones;
    const engine::Zone* z = nullptr;
    if (sliceIndex >= 0 && sliceIndex < (int) quick()->slices.size())
        z = &zones[quick()->slices[(size_t) sliceIndex]];
    else if (quick()->zone.has_value())
        z = &zones[*quick()->zone];
    else if (! quick()->slices.empty())
        z = &zones[quick()->slices.front()];
    if (z == nullptr || z->rootKey < 0)
        return;
    held = Audition { z->rootKey, z->id, z->sampleId, z->start, z->end };
    model.playKey (held->key, 0.8f, true);
}

void QuickView::endAudition()
{
    if (held.has_value())
        model.playKey (held->key, 0.0f, false);
    held.reset();
}

void QuickView::visibilityChanged()
{
    if (! isVisible())
        endAudition();
}

std::int64_t QuickView::snapped (std::int64_t f) const
{
    // Snap in Slice: the sixteenth-note grid of the sound's tempo, from its first slice.
    const auto& c = wave.content();
    if (! usesSnap() || ! (bool) model.uiValue (uistate::snap, true) || c.beatFrames <= 0.0 || c.markers.empty())
        return f;
    const auto grid = c.beatFrames / 4.0;
    const auto origin = c.markers.front();
    return origin + (std::int64_t) std::llround (std::round ((double) (f - origin) / grid) * grid);
}

//==============================================================================
namespace
{
    /** The slice set rebuilt on new markers with these templates, as the hand set them (Manual); false past key 127. */
    bool rebuildSlices (engine::Instrument& i, std::vector<std::int64_t> markers, const std::vector<engine::Zone>& templates, juce::Random& random)
    {
        const auto v = build::quickView (i);
        if (! v.has_value() || v->slices.empty() || markers.size() < 2)
            return false;

        auto& q = build::quickSettings (i);
        auto settings = q.slice;
        settings.method = engine::SliceMethod::manual;
        const auto end = markers.back();
        markers.pop_back();
        int unmapped = 0;
        auto zones = build::makeSlices (v->sampleId, markers, end, build::sampleRateOf (i, v->sampleId), settings, templates, std::nullopt,
                                        random, &unmapped);
        if (unmapped > 0)
            return false;
        i.groups.front().zones = std::move (zones);
        q.slice = settings;
        q.mode = engine::QuickMode::slice;
        engine::validate (i, ignoreIssues, random);
        return true;
    }

    std::int64_t minimumSlice (double rate) { return std::max<std::int64_t> (64, (std::int64_t) (rate * 0.005)); }
}

void QuickView::selectSlice (int slice)
{
    if (quick().has_value() && slice < (int) quick()->slices.size())
        model.selectZones ({ model.instrument().groups.front().zones[quick()->slices[(size_t) slice]].id });
    // At once: the next key or click before a frame counts the markers the wave shows.
    refresh();
}

bool QuickView::addMarker (std::int64_t frame)
{
    if (! now().has_value() || quick()->slices.empty())
        return false;

    auto markers = build::sliceMarkers (model.instrument());
    if (markers.back() == engine::endOfSample)
        markers.back() = soundFrames;
    const auto gap = minimumSlice (soundRate);
    auto at = -1;
    for (int n = 0; n + 1 < (int) markers.size(); ++n)
        if (frame >= markers[(size_t) n] + gap && frame <= markers[(size_t) n + 1] - gap)
            at = n;
    if (at < 0)
    {
        model.controller().flash ("Add marker", "A slice needs room on both sides of a new marker.");
        return false;
    }
    if ((int) markers.size() - 1 >= build::maxSlices)
    {
        model.controller().flash ("Add marker", "A sound holds at most " + juce::String (build::maxSlices) + " slices.");
        return false;
    }

    auto templates = sliceZones (model.instrument(), *quick());
    templates.insert (templates.begin() + at + 1, templates[(size_t) at]);
    markers.insert (markers.begin() + at + 1, frame);

    auto refused = false;
    const auto done = model.edit ("Add slice marker", [&] (engine::Instrument& i)
    {
        auto next = i;
        if (rebuildSlices (next, markers, templates, random))
            i = std::move (next);
        else
            refused = true;
    });
    if (refused)
        model.controller().flash ("Add marker", "The new slice would fall beyond key 127: choose a lower start key.");
    if (done)
        selectSlice (at + 1);
    return done;
}

bool QuickView::deleteMarker (int index)
{
    if (! now().has_value() || index < 1 || index >= (int) quick()->slices.size())
        return false;

    auto markers = build::sliceMarkers (model.instrument());
    if (markers.back() == engine::endOfSample)
        markers.back() = soundFrames;
    auto templates = sliceZones (model.instrument(), *quick());
    templates.erase (templates.begin() + index);
    markers.erase (markers.begin() + index);

    const auto done = model.edit ("Delete slice marker", [&] (engine::Instrument& i)
    {
        auto next = i;
        if (rebuildSlices (next, markers, templates, random))
            i = std::move (next);
    });
    if (done)
        selectSlice (index - 1);
    return done;
}

void QuickView::markerEdit (QuickWave::Marker kind, int index, std::int64_t frame, QuickWave::Phase phase)
{
    if (phase == QuickWave::Phase::begin)
        now();
    if (! quick().has_value())
        return;

    if (phase == QuickWave::Phase::begin)
    {
        const char* names[] { "Move slice marker", "Move start", "Move end", "Move loop start", "Move loop end", "Set fade in", "Set fade out" };
        model.beginGesture (names[(int) kind]);
        return;
    }
    if (phase == QuickWave::Phase::end)
    {
        model.endGesture();
        return;
    }
    if (! model.inGesture())
        return;

    const auto frames = soundFrames;
    const auto gap = minimumSlice (soundRate);
    model.gestureEdit ([&] (engine::Instrument& i)
    {
        const auto v = build::quickView (i);
        if (! v.has_value())
            return;

        if (kind == QuickWave::Marker::slice)
        {
            auto markers = build::sliceMarkers (i);
            if (markers.back() == engine::endOfSample)
                markers.back() = frames;
            if (index < 1 || index + 1 >= (int) markers.size())
                return;
            markers[(size_t) index] = juce::jlimit (markers[(size_t) index - 1] + gap, markers[(size_t) index + 1] - gap, frame);
            auto next = i;
            if (rebuildSlices (next, markers, sliceZones (i, *v), random))
                i = std::move (next);
            return;
        }

        auto* z = soundZone (i);
        if (z == nullptr)
            return;
        const auto end = resolvedEnd (*z, frames);
        const auto looping = z->loop.mode != engine::LoopMode::off;
        auto loop = z->loop;
        if (loop.end == engine::endOfSample)
            loop.end = end;

        switch (kind)
        {
            case QuickWave::Marker::start:
                z->start = juce::jlimit<std::int64_t> (0, std::max<std::int64_t> (0, (looping ? loop.start : end) - gap), frame);
                z->anchor = std::max (z->anchor, z->start);
                z->fadeIn = std::min (z->fadeIn, end - z->start);
                break;
            case QuickWave::Marker::end:
                z->end = juce::jlimit<std::int64_t> (std::min (frames, (looping ? loop.end : z->start) + gap), frames, frame);
                z->fadeOut = std::min (z->fadeOut, z->end - z->start);
                break;
            case QuickWave::Marker::loopStart:
                loop.start = juce::jlimit<std::int64_t> (z->start, std::max (z->start, loop.end - gap), frame);
                i = build::setClassic (std::move (i), z->rootKey, z->fineTune, loop, random);
                break;
            case QuickWave::Marker::loopEnd:
                loop.end = juce::jlimit<std::int64_t> (std::min (end, loop.start + gap), end, frame);
                i = build::setClassic (std::move (i), z->rootKey, z->fineTune, loop, random);
                break;
            case QuickWave::Marker::fadeIn:
            {
                const auto fi = juce::jlimit<std::int64_t> (0, std::max<std::int64_t> (0, end - z->start - z->fadeOut), frame - z->start);
                i = build::setOneShot (std::move (i), fi, z->fadeOut, z->reverse, random);
                break;
            }
            case QuickWave::Marker::fadeOut:
            {
                const auto fo = juce::jlimit<std::int64_t> (0, std::max<std::int64_t> (0, end - z->start - z->fadeIn), end - frame);
                i = build::setOneShot (std::move (i), z->fadeIn, fo, z->reverse, random);
                break;
            }
            case QuickWave::Marker::slice:
                break;
        }
    });
}

juce::File QuickView::dragMidiFile()
{
    if (! now().has_value() || quick()->slices.empty())
    {
        model.controller().flash ("Drag MIDI", "Drag MIDI carries the slices' pattern: choose Slice first.");
        return {};
    }
    model.endGesture();
    const auto file = model.builder().dragMidi();
    if (file == juce::File())
        model.controller().flash ("Drag MIDI", "The pattern could not be written.");
    return file;
}

void QuickView::openAsInstrument()
{
    model.endGesture();
    if (const auto* g = model.focusGroup())
        model.selectGroups ({ g->id });
    model.setView (engine::UiView::map);
}

void QuickView::toggleRecording()
{
    if (! now().has_value())
    {
        model.controller().flash ("Record", "Quick records into an instrument of one group; open a new instrument to record.");
        return;
    }
    if (const auto op = recordingOperation())
    {
        if (op->stage() == build::RecordOperation::Stage::waiting || op->stage() == build::RecordOperation::Stage::recording)
            model.builder().stopRecording();
        return;
    }
    model.endGesture();
    auto op = model.builder().record();
    recording = op;
    model.follow (op);
}

void QuickView::showMenu (juce::Component& target, juce::PopupMenu menu, std::function<void (int)> chosen)
{
    juce::Component::SafePointer<QuickView> safe (this);
    myzel::workbench::openMenu (std::move (menu), juce::PopupMenu::Options().withTargetComponent (&target), [safe, chosen] (int item)
    {
        if (safe != nullptr && item > 0)
            chosen (item);
    });
}

void QuickView::showLfoShapeMenu (int lfo)
{
    juce::PopupMenu menu;
    const auto now = (int) model.instrument().voice.lfo[(size_t) lfo].shape;
    for (int i = 0; i < 7; ++i)
        menu.addItem (i + 1, lfoShapeNames[i], true, i == now);
    showMenu (*lfos[(size_t) lfo].shape, menu, [this, lfo] (int item)
    {
        model.edit ("Set LFO " + juce::String (lfo + 1) + " shape",
                    [lfo, item] (engine::Instrument& i) { i.voice.lfo[(size_t) lfo].shape = (engine::LfoShape) juce::jlimit (0, 6, item - 1); });
    });
}

void QuickView::showLfoTargetMenu (int lfo)
{
    juce::PopupMenu menu;
    const auto* slot = lfoSlot (model.instrument(), lfo);
    const auto now = slot != nullptr ? slot->target : engine::ModTarget::none;
    menu.addItem (1, "Off", true, targetInfo (now) == nullptr);
    for (int i = 0; i < 4; ++i)
        menu.addItem (i + 2, lfoTargets[i].name, true, lfoTargets[i].target == now);
    showMenu (*lfos[(size_t) lfo].target, menu, [this, lfo] (int item)
    {
        const auto target = item <= 1 ? engine::ModTarget::none : lfoTargets[item - 2].target;
        auto full = false;
        model.edit ("Set LFO " + juce::String (lfo + 1) + " target", [&] (engine::Instrument& i)
        {
            auto* s = lfoSlot (i, lfo);
            if (s == nullptr)
            {
                if (target == engine::ModTarget::none)
                    return;
                if ((int) i.matrix.size() >= engine::numMatrixSlots)
                {
                    full = true;
                    return;
                }
                engine::MatrixSlot added;
                added.id = engine::drawId (engine::IdKind::slot, random, [&i] (const juce::String& id)
                                           { return std::any_of (i.matrix.begin(), i.matrix.end(), [&id] (const auto& m) { return m.id == id; }); });
                added.source.source = lfoSource (lfo);
                added.handle = engine::newHandle();
                i.matrix.push_back (added);
                s = &i.matrix.back();
            }
            if (s->target == target)
                return;
            s->target = target;
            if (const auto* info = targetInfo (target))
                s->amount = s->amountAtViaMin = 0.0f, s->amount = info->defaultAmount;
        });
        if (full)
            model.controller().flash ("LFO target", "The mod matrix is full: free a slot in the Mod view first.");
    });
}

//==============================================================================
bool QuickView::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (! quick().has_value())
        return false;
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;wave;aif;aiff;aifc;flac;ogg"))
            return true;
    return false;
}

void QuickView::fileDragEnter (const juce::StringArray&, int, int)
{
    dragOver = true;
    wave.setDropHighlight (true);
    repaint();
}

void QuickView::fileDragExit (const juce::StringArray&)
{
    dragOver = false;
    wave.setDropHighlight (false);
    repaint();
}

void QuickView::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragExit (files);
    dropFiles (files);
}

bool QuickView::isInterestedInDragSource (const SourceDetails& d) { return isInterestedInFileDrag (filedrag::filesIn (d.description)); }
void QuickView::itemDragEnter (const SourceDetails& d) { fileDragEnter (filedrag::filesIn (d.description), 0, 0); }
void QuickView::itemDragExit (const SourceDetails& d) { fileDragExit (filedrag::filesIn (d.description)); }
void QuickView::itemDropped (const SourceDetails& d) { filesDropped (filedrag::filesIn (d.description), 0, 0); }

bool QuickView::dropFiles (const juce::StringArray& files)
{
    if (! now().has_value())
        return false;

    juce::File sound;
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;wave;aif;aiff;aifc;flac;ogg"))
        {
            sound = juce::File (f);
            break;
        }
    if (sound == juce::File())
        return false;

    const auto slicing = quick()->mode == engine::QuickMode::slice;
    model.endGesture();

    // Quick holds one sound: the old one leaves first (its own undo step), so the drop fills the empty group; a drop that
    // fails or is cancelled takes that step back (frame), so the old sound returns.
    auto cleared = false;
    if (quick()->sampleId.isNotEmpty())
        cleared = model.edit ("Clear the sound", [] (engine::Instrument& i)
        {
            if (i.groups.size() != 1)
                return;
            i.groups.front().zones.clear();
            auto& q = build::quickSettings (i);
            q.unknown.erase ("classic", "zones");
            q.unknown.erase ("slice", "zones");
            build::dropUnusedSamples (i);
        });

    build::DropSettings settings;
    settings.target = slicing ? build::DropTarget::slice : build::DropTarget::optimized;
    if (const auto bpm = model.processor().getHostTempo(); bpm > 0.0)
        settings.hostTempo = bpm;
    auto op = model.follow (model.builder().drop ({ sound }, settings));
    replacing = cleared ? op : nullptr;
    if (files.size() > 1)
        model.controller().flash ("Quick", "Quick plays one sound: " + sound.getFileName() + " replaced it, the other files were left out.");
    return true;
}

//==============================================================================
juce::String QuickView::zoomText() const
{
    if (! quick().has_value() || quick()->sampleId.isEmpty())
        return {};
    if (wave.getZoom() <= 1)
        return "Whole";

    const auto range = wave.visibleRange();
    const auto span = (double) (range.getEnd() - range.getStart());
    if (const auto beat = wave.content().beatFrames; beat > 0.0)
    {
        const auto bars = span / (beat * 4.0);
        if (bars >= 0.95)
            return (bars < 9.95 ? juce::String (bars, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") : juce::String (juce::roundToInt (bars)))
                 + (bars < 1.05 ? " bar" : " bars");
        return juce::String (juce::roundToInt (span / beat)) + " beats";
    }
    return juce::String (span / std::max (1.0, soundRate), 2) + " s";
}

juce::PopupMenu QuickView::zoomMenu()
{
    juce::PopupMenu menu;
    const char* names[] { "Whole sound", "A half", "A quarter", "An eighth" };
    for (int i = 0; i < 4; ++i)
        menu.addItem (i + 1, names[i], true, wave.getZoom() == (1 << i));
    return menu;
}

void QuickView::zoomChosen (int itemId)
{
    const auto factor = 1 << juce::jlimit (0, 3, itemId - 1);
    wave.setZoom (factor);
    model.setUiValue (uistate::quickZoom, juce::String (factor));
}

bool QuickView::usesSnap() const
{
    return quick().has_value() && quick()->mode == engine::QuickMode::slice && wave.content().beatFrames > 0.0;
}

juce::Range<int> QuickView::keyboardKeys() const
{
    if (! quick().has_value() || quick()->sampleId.isEmpty())
        return { 0, -1 };
    const auto& zones = model.instrument().groups.front().zones;
    if (quick()->zone.has_value())
    {
        // Classic and One Shot: two octaves either side of the root.
        const auto lo = juce::jlimit (0, 128 - 49, zones[*quick()->zone].rootKey - 24);
        return { lo, lo + 49 };
    }
    if (quick()->slices.empty())
        return { 0, -1 };
    auto lo = 127, hi = 0;
    for (auto n : quick()->slices)
    {
        lo = std::min (lo, zones[n].keyLo);
        hi = std::max (hi, zones[n].keyHi);
    }
    // At least three octaves, as the mock: the slices' bar reads against the keys around it.
    return { lo, std::min (128, std::max (hi + 1, lo + 36)) };
}

juce::String QuickView::modeSummary() const
{
    const auto dot = juce::String::fromUTF8 (" \xc2\xb7 ");
    if (const auto op = recordingOperation(); op != nullptr && op->stage() == build::RecordOperation::Stage::recording)
        return recordText + dot + model.controller().defaultSummary();

    if (! quick().has_value() || quick()->sampleId.isEmpty() || quick()->mode == engine::QuickMode::record)
        return {};
    const auto& zones = model.instrument().groups.front().zones;
    const auto& z = ! quick()->slices.empty() ? zones[quick()->slices.front()] : quick()->zone.has_value() ? zones[*quick()->zone] : zones.front();
    const auto host = model.processor().getHostTempo();
    if (z.flex.has_value() && z.flex->enabled && soundRate > 0.0 && ! flex::acceptsFileRate (soundRate))
        return flex::fileRateRefusal (soundRate);
    if (! z.flex.has_value() || ! z.flex->enabled || z.flex->mode != engine::FlexMode::followTempo || host <= 0.0)
        return {};
    return "Flex" + dot + juce::String (juce::roundToInt (z.flex->tempo)) + juce::String::fromUTF8 (" \xe2\x86\x92 ") + juce::String (juce::roundToInt (host))
           + " BPM" + dot + model.controller().defaultSummary();
}

//==============================================================================
std::vector<QuickView::Item> QuickView::settingsItems()
{
    std::vector<Item> items;
    if (! quick().has_value() || (quick()->sampleId.isEmpty() && quick()->mode != engine::QuickMode::record))
        return items;

    switch (quick()->mode)
    {
        case engine::QuickMode::slice:
        {
            items.push_back ({ &sliceBy, 112, "Slice by" });
            const auto method = model.instrument().quick.has_value() ? model.instrument().quick->slice.method : engine::SliceMethod::transient;
            if (method == engine::SliceMethod::transient)
                items.push_back ({ sensitivity.get(), 168, {} });
            else if (method == engine::SliceMethod::beat)
                items.push_back ({ &beatDivision, 72, "Every" });
            else if (method == engine::SliceMethod::equal)
                items.push_back ({ divisions.get(), 48 + (int) ValueField::gap, "Slices" });
            items.push_back ({ startKey.get(), 52 + (int) ValueField::gap, "Start key" });
            items.push_back ({ &keyMode, (int) keyMode.wellWidth(), "Keys" });
            items.push_back ({ &playback, (int) playback.wellWidth(), "Playback" });
            items.push_back ({ sliceFadeIn.get(), 60 + (int) ValueField::gap, "Fade in" });
            items.push_back ({ sliceFadeOut.get(), 60 + (int) ValueField::gap, "Fade out" });
            break;
        }
        case engine::QuickMode::classic:
            items.push_back ({ root.get(), 52 + (int) ValueField::gap, "Root" });
            items.push_back ({ fine.get(), 60 + (int) ValueField::gap, "Fine" });
            items.push_back ({ &loopMode, (int) loopMode.wellWidth(), "Loop" });
            items.push_back ({ crossfade.get(), 64 + (int) ValueField::gap, "Crossfade" });
            break;
        case engine::QuickMode::oneShot:
            items.push_back ({ root.get(), 52 + (int) ValueField::gap, "Root" });
            items.push_back ({ fine.get(), 60 + (int) ValueField::gap, "Fine" });
            items.push_back ({ fadeIn.get(), 64 + (int) ValueField::gap, "Fade in" });
            items.push_back ({ fadeOut.get(), 64 + (int) ValueField::gap, "Fade out" });
            items.push_back ({ &direction, (int) direction.wellWidth(), "Direction" });
            break;
        case engine::QuickMode::record:
            items.push_back ({ &recordButton, 92, {} });
            items.push_back ({ &recordStart, (int) recordStart.wellWidth(), "Start" });
            items.push_back ({ threshold.get(), 60 + (int) ValueField::gap, "Threshold" });
            items.push_back ({ maxLength.get(), 52 + (int) ValueField::gap, "Longest" });
            items.push_back ({ &meter, 168, {} });
            break;
    }
    return items;
}

std::vector<QuickView::Item> QuickView::actionItems()
{
    std::vector<Item> items;
    if (quick().has_value() && quick()->mode == engine::QuickMode::slice)
        items.push_back ({ &dragMidi, (int) dragMidi.idealWidth(), {} });
    if (quick().has_value() && quick()->sampleId.isEmpty())
        return items;
    items.push_back ({ &openButton, juce::roundToInt (textWidth (juce::SharedResourcePointer<Fonts>()->sansSemiBold (type::button), openButton.getButtonText())) + 48, {} });
    return items;
}

std::vector<QuickView::Item> QuickView::lfoItems()
{
    std::vector<Item> items;
    for (auto& l : lfos)
    {
        items.push_back ({ l.shape.get(), 104, {} });
        items.push_back ({ l.rate.get(), 64 + (int) ValueField::gap, {} });
        items.push_back ({ l.target.get(), 118, {} });
        items.push_back ({ l.amount.get(), 66 + (int) ValueField::gap, {} });
    }
    return items;
}

int QuickView::flow (const std::vector<Item>& items, juce::Rectangle<int> area, int rowHeight, bool labelled, bool place)
{
    auto rows = items.empty() ? 0 : 1;
    auto x = area.getX();
    for (const auto& item : items)
    {
        if (x > area.getX() && x + item.width > area.getRight())
        {
            ++rows;
            x = area.getX();
        }
        if (place)
        {
            const auto top = area.getY() + (rows - 1) * rowHeight;
            const auto controlTop = labelled ? top + 15 : top;
            const auto controlHeight = rowHeight - (labelled ? 15 : 0) - 2;
            auto bounds = juce::Rectangle<int> (x, controlTop, item.width, controlHeight);
            if (dynamic_cast<ValueField*> (item.component) != nullptr)
                bounds = bounds.withX (x - (int) ValueField::gap);
            if (item.component == sensitivity.get() || item.component == &meter)
                bounds = juce::Rectangle<int> (x, top, item.width, rowHeight - 2);
            item.component->setBounds (bounds);
            item.component->setVisible (true);
            item.component->setExplicitFocusOrder (nextFocus++);
            if (item.label.isNotEmpty())
                labels.emplace_back (juce::Rectangle<int> (x, top, item.width + 40, 14), item.label);
        }
        x += item.width + itemGap;
    }
    return rows;
}

void QuickView::layoutRows (juce::Rectangle<int>& area)
{
    for (auto* c : controls())
        c->setVisible (false);
    labels.clear();

    auto settings = settingsItems();
    auto actions = actionItems();

    // Actions sit at the right end of the last settings row, unless that leaves the settings too little room.
    auto actionsWidth = 0;
    for (const auto& a : actions)
        actionsWidth += a.width + (actionsWidth > 0 ? 10 : 0);
    const auto shareRow = settings.empty() || area.getWidth() - actionsWidth - itemGap >= 240;
    const auto settingsWidth = area.withTrimmedRight (shareRow ? actionsWidth + itemGap : 0);
    const auto settingsRows = std::max (1, flow (settings, settingsWidth, settingsRowHeight, true, false));
    const auto rows = settings.empty() && actions.empty() ? 0 : settingsRows + (shareRow ? 0 : 1);

    // The LFOs: "LFO n" with shape, rate, target and amount; side by side where both fit, else one under the other.
    constexpr int lfoLabel = 44, lfoGap = 32;
    auto lfo = lfoItems();
    auto lfoWidth = lfoLabel;
    for (size_t i = 0; i < 4 && i < lfo.size(); ++i)
        lfoWidth += lfo[i].width + (i < 3 ? itemGap : 0);
    const auto lfoNeeded = ! quick().has_value() ? 0 : 2 * lfoWidth + lfoGap <= area.getWidth() ? 1 : 2;

    const auto caption = captionText.isNotEmpty() ? captionHeight : 0;
    auto bottom = area.getBottom() - 4 - caption;
    const auto waveTop = area.getY();
    auto lfoRows = lfoNeeded;
    if (bottom - waveTop - rows * settingsRowHeight - lfoRows * lfoRowHeight - 16 < minWaveHeight)
        lfoRows = 0;

    const auto lfoArea = juce::Rectangle<int> (area.getX(), bottom - lfoRows * lfoRowHeight, area.getWidth(), lfoRows * lfoRowHeight);
    bottom = lfoArea.getY() - (lfoRows > 0 ? 6 : 0);
    auto settingsArea = juce::Rectangle<int> (area.getX(), bottom - rows * settingsRowHeight, area.getWidth(), rows * settingsRowHeight);
    wave.setBounds (area.getX(), waveTop, area.getWidth(), std::max (40, settingsArea.getY() - 10 - waveTop));

    flow (settings, settingsArea.withTrimmedRight (shareRow ? actionsWidth + itemGap : 0), settingsRowHeight, true, true);
    auto actionRow = settingsArea.removeFromBottom (settingsRowHeight);
    for (auto it = actions.rbegin(); it != actions.rend(); ++it)
    {
        it->component->setBounds (actionRow.removeFromRight (it->width).withTrimmedTop (settingsRowHeight - 32).withHeight (30));
        it->component->setVisible (true);
        actionRow.removeFromRight (10);
    }
    for (const auto& a : actions)
        a.component->setExplicitFocusOrder (nextFocus++);

    if (lfoRows > 0)
    {
        for (int n = 0; n < 2; ++n)
        {
            const auto row = lfoRows == 1 ? lfoArea.withTrimmedLeft (n * (lfoWidth + lfoGap)).withWidth (lfoWidth)
                                          : lfoArea.withTrimmedTop (n * lfoRowHeight).withHeight (lfoRowHeight).withWidth (lfoWidth);
            labels.emplace_back (row.withWidth (lfoLabel).withSizeKeepingCentre (lfoLabel, 18), "LFO " + juce::String (n + 1));
            flow ({ lfo.begin() + 4 * n, lfo.begin() + 4 * n + 4 }, row.withTrimmedLeft (lfoLabel), lfoRowHeight, false, true);
        }
        for (auto& item : lfo)
            item.component->setBounds (item.component->getBounds().withSizeKeepingCentre (item.component->getWidth(), 24));
    }

    area.setTop (area.getBottom());
}

void QuickView::resized()
{
    auto area = getLocalBounds().reduced (sideMargin, 0);

    auto modeRow = juce::Rectangle<int> (area.getX(), modeRowTop, area.getWidth(), modeRowHeight);
    modes.setBounds (modeRow.removeFromLeft ((int) modes.wellWidth()).withSizeKeepingCentre ((int) modes.wellWidth(), (int) Segmented::wellHeight + 2));
    modeRow.removeFromLeft (14);
    if (flexPill->isVisible())
    {
        // The pill before the sound's name: its tempos go first when the row runs short, then the name.
        const auto room = modeRow.getWidth();
        const auto width = room - 240 >= flexPill->idealWidth (2) ? flexPill->idealWidth (2)
                         : room - 120 >= flexPill->idealWidth (1) ? flexPill->idealWidth (1)
                                                                  : std::min (room, flexPill->idealWidth (0));
        flexPill->setBounds (modeRow.removeFromRight (std::max (0, width)));
    }

    // Tab follows the page: the modes, Flex, the wave, then the rows as they are laid out.
    modes.setExplicitFocusOrder (1);
    flexPill->setExplicitFocusOrder (2);
    wave.setExplicitFocusOrder (3);
    nextFocus = 4;
    area.setTop (modeRowTop + modeRowHeight + 10);
    layoutRows (area);
}

std::vector<juce::Component*> QuickView::controls()
{
    std::vector<juce::Component*> list { &sliceBy, sensitivity.get(), &beatDivision, divisions.get(), startKey.get(), &keyMode, &playback,
                                         sliceFadeIn.get(), sliceFadeOut.get(), &dragMidi, root.get(), fine.get(), &loopMode, crossfade.get(),
                                         fadeIn.get(), fadeOut.get(), &direction, &recordButton, &recordStart, threshold.get(), maxLength.get(),
                                         &meter, &openButton };
    for (auto& l : lfos)
        for (auto* c : std::initializer_list<juce::Component*> { l.shape.get(), l.rate.get(), l.target.get(), l.amount.get() })
            list.push_back (c);
    return list;
}

//==============================================================================
void QuickView::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);
    juce::SharedResourcePointer<Fonts> fonts;

    // The sound's name and what it is, beside the modes.
    const auto infoLeft = modes.getRight() + 14;
    const auto infoRight = flexPill->isVisible() ? flexPill->getX() - 12 : getWidth() - sideMargin;
    if (infoRight > infoLeft + 40)
    {
        auto info = juce::Rectangle<float> ((float) infoLeft, (float) modeRowTop, (float) (infoRight - infoLeft), (float) modeRowHeight);
        const auto font = fonts->mono (type::label);
        g.setFont (font);
        if (operationText.isNotEmpty())
        {
            g.setColour (t.secondary);
            g.drawText (fitted (operationText, font, info.getWidth()), info, juce::Justification::centredLeft, false);
        }
        else if (soundName.isNotEmpty())
        {
            const auto nameWidth = std::min (textWidth (font, soundName), std::max (info.getWidth() * 0.4f, info.getWidth() - textWidth (font, soundInfo)));
            g.setColour (t.text);
            g.drawText (fitted (soundName, font, nameWidth), info.removeFromLeft (nameWidth), juce::Justification::centredLeft, false);
            g.setColour (t.secondary);
            g.drawText (fitted (soundInfo, font, info.getWidth()), info, juce::Justification::centredLeft, false);
        }
    }

    g.setFont (fonts->sans (type::label));
    g.setColour (t.secondary);
    for (const auto& [area, text] : labels)
        g.drawText (text, area, juce::Justification::centredLeft, false);

    if (quick().has_value() && quick()->mode == engine::QuickMode::slice && model.instrument().quick.has_value()
        && model.instrument().quick->slice.method == engine::SliceMethod::manual && sliceBy.isVisible())
        g.drawText ("Double-click the wave to add a marker.", sliceBy.getBounds().translated (sliceBy.getWidth() + itemGap, 0).withWidth (220),
                    juce::Justification::centredLeft, false);

    if (recordText.isNotEmpty() && meter.isVisible())
    {
        g.setColour (t.secondary);
        const auto right = openButton.isVisible() ? openButton.getX() - 12 : getWidth() - sideMargin;
        const auto r = juce::Rectangle<int> (meter.getRight() + itemGap, meter.getY() + 14, std::max (0, right - meter.getRight() - itemGap), 24);
        g.drawFittedText (recordText, r, juce::Justification::centredLeft, 2, 1.0f);
    }

    if (captionText.isNotEmpty())
        g.drawText (captionText, juce::Rectangle<int> (sideMargin, getHeight() - captionHeight - 2, getWidth() - 2 * sideMargin, captionHeight),
                    juce::Justification::centredLeft, false);
}

void QuickView::paintOverChildren (juce::Graphics& g)
{
    if (dragOver)
    {
        g.setColour (theme::current().accentText);
        g.drawRect (getLocalBounds(), 2);
    }
}

} // namespace agate::ui
