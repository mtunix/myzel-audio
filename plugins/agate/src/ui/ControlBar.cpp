#include "ui/ControlBar.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

namespace agate::ui
{

using namespace myzel::workbench;

namespace
{
    const char* const filterModeNames[] { "Off", "Low-pass", "Band-pass", "High-pass", "Notch", "Peak", "Ladder" };

    juce::Font capsFont (const Fonts& f) { return f.sansSemiBold (type::caps).withExtraKerningFactor (0.08f); }

    using Get = std::function<std::optional<float> (const EditorModel&)>;
    using Set = std::function<void (EditorModel&, engine::Instrument&, float)>;

    /** An offset of the focus group (get) written to every group the scope selects (set). */
    std::pair<Get, Set> groupOffset (std::function<float& (engine::Offsets&)> field)
    {
        return { [field] (const EditorModel& m) -> std::optional<float>
                 {
                     if (const auto* g = m.focusGroup())
                         return field (const_cast<engine::Offsets&> (g->offsets));
                     return std::nullopt;
                 },
                 [field] (EditorModel& m, engine::Instrument& i, float v)
                 {
                     for (auto* g : scopeGroups (m, i))
                         field (g->offsets) = v;
                 } };
    }

    std::pair<Get, Set> zoneOffset (std::function<float& (engine::Offsets&)> field)
    {
        return { [field] (const EditorModel& m) -> std::optional<float>
                 {
                     if (const auto* z = m.focusZone())
                         return field (const_cast<engine::Offsets&> (z->offsets));
                     return std::nullopt;
                 },
                 [field] (EditorModel& m, engine::Instrument& i, float v)
                 {
                     for (auto* z : scopeZones (m, i))
                         field (z->offsets) = v;
                 } };
    }

    juce::NormalisableRange<float> symmetric (float limit, float interval)
    {
        return { -limit, limit, interval, 0.35f, true };
    }
}

//==============================================================================
ScopeChip::ScopeChip (EditorModel& m) : model (m)
{
    setHelp (helpFor ("scopeChip"));
    setTitle ("In focus");
}

void ScopeChip::update()
{
    juce::String n, text;
    auto newTint = -1;
    const auto* g = model.focusGroup();
    switch (model.scope())
    {
        case engine::UiScope::instrument:
            n = "All groups";
            text = "Groups add their offsets.";
            break;
        case engine::UiScope::group:
            n = g != nullptr ? (g->name.isNotEmpty() ? g->name : juce::String ("Group")) : juce::String ("No group");
            if (model.selectedGroups().size() > 1)
                n << " +" << juce::String ((int) model.selectedGroups().size() - 1);
            text = "Offsets on the instrument's settings.";
            newTint = g != nullptr ? g->tint : -1;
            break;
        case engine::UiScope::zone:
        {
            const auto* z = model.focusZone();
            n = z != nullptr ? (z->name.isNotEmpty() ? z->name : juce::String ("Zone")) : juce::String ("No zone selected");
            if (model.selectedZones().size() > 1)
                n << " +" << juce::String ((int) model.selectedZones().size() - 1);
            text = z != nullptr ? juce::String ("This zone only.") : juce::String ("Select a zone in the view.");
            if (z != nullptr)
                if (const auto* zg = model.findZone (z->id).first)
                    newTint = zg->tint;
            break;
        }
    }

    if (n != name || text != note || newTint != tint)
    {
        name = n;
        note = text;
        tint = newTint;
        setDescription (name + ". " + note);
        repaint();
    }
}

void ScopeChip::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    auto area = getLocalBounds().toFloat();

    auto top = area.removeFromTop (18.0f);
    if (tint >= 0)
    {
        const auto& c = theme::groupTint (t, tint);
        g.setColour (c.fill);
        g.fillRoundedRectangle (top.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 10.0f), 2.0f);
        top.removeFromLeft (6.0f);
    }
    g.setColour (isDimmed() ? t.faint : t.text);
    g.setFont (fonts->sansMedium (type::control));
    g.drawText (fitted (name, fonts->sansMedium (type::control), top.getWidth()), top, juce::Justification::centredLeft, false);

    g.setColour (t.secondary);
    g.setFont (fonts->sans (type::label));
    g.drawFittedText (note, area.toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
}

//==============================================================================
EnvelopeGraph::EnvelopeGraph()
{
    setHelp (helpFor ("ampEnvelope"));
    setTitle ("Amp envelope");
}

void EnvelopeGraph::setShape (float attack, float decay, float sustain, float release)
{
    if (juce::approximatelyEqual (attack, a) && juce::approximatelyEqual (decay, d) && juce::approximatelyEqual (sustain, s)
        && juce::approximatelyEqual (release, r))
        return;
    a = attack;
    d = decay;
    s = sustain;
    r = release;
    repaint();
}

void EnvelopeGraph::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat();
    g.setColour (t.canvas);
    g.fillRoundedRectangle (area, 3.0f);

    // Times on a square-root scale, so a 2 ms attack and a 4 s release both read; the held part a fixed share.
    const auto plot = area.reduced (6.0f, 6.0f);
    const auto scaled = [] (float seconds) { return std::sqrt (std::max (0.0f, seconds)); };
    const auto total = scaled (a) + scaled (d) + scaled (r);
    const auto timeWidth = plot.getWidth() * 0.78f;
    const auto unit = total > 0.0f ? timeWidth / total : 0.0f;
    const auto hold = plot.getWidth() - timeWidth;
    const auto y = [&] (float level) { return plot.getBottom() - juce::jlimit (0.0f, 1.0f, level) * plot.getHeight(); };

    auto x = plot.getX();
    juce::Path p;
    p.startNewSubPath (x, plot.getBottom());
    x += scaled (a) * unit;
    p.lineTo (x, y (1.0f));
    x += scaled (d) * unit;
    p.lineTo (x, y (s));
    x += hold;
    p.lineTo (x, y (s));
    x += scaled (r) * unit;
    p.lineTo (x, plot.getBottom());

    auto fill = p;
    fill.lineTo (plot.getX(), plot.getBottom());
    fill.closeSubPath();
    g.setColour (t.signalFill);
    g.fillPath (fill);
    g.setColour (isDimmed() ? t.faint : t.signalLine);
    g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
ControlBar::ControlBar (AgateController& c, EditorModel& m) : controller (c), model (m), chip (m)
{
    setOpaque (true);
    makeBindings();

    editAt.setHelp (helpFor ("editAt"));
    editAt.getIndex = [this] { return (int) model.scope(); };
    editAt.setIndex = [this] (int i) { model.setScope ((engine::UiScope) juce::jlimit (0, 2, i)); };
    addAndMakeVisible (editAt);
    addAndMakeVisible (chip);

    pitchKnob = knob (*pitchBinding, "Tune");
    glideKnob = knob (*glideBinding, "Glide");

    filterSelect.setHelp (helpFor ("filterSelect"));
    filterSelect.setCompact (true);
    filterSelect.getIndex = [this] { return selectedFilter; };
    filterSelect.setIndex = [this] (int i)
    {
        selectedFilter = juce::jlimit (0, 1, i);
        update();
    };
    addAndMakeVisible (filterSelect);

    filterType.setHelp (helpFor ("filterType"));
    filterType.onClick = [this]
    {
        if (showMenu != nullptr)
            showMenu (filterType, filterTypeMenu(), [this] (int item) { performFilterTypeItem (item); });
    };
    addAndMakeVisible (filterType);

    cutoffKnob = knob (*cutoffBinding, "Cutoff");
    resonanceKnob = knob (*resonanceBinding, "Res");
    driveKnob = knob (*driveBinding, "Drive");

    addAndMakeVisible (envelope);
    const char* envLabels[] { "A", "D", "S", "R" };
    for (size_t i = 0; i < envFields.size(); ++i)
    {
        envFields[i] = std::make_unique<ValueField> (*envBindings[i], envLabels[i]);
        addAndMakeVisible (*envFields[i]);
    }

    for (size_t i = 0; i < macroKnobs.size(); ++i)
    {
        macroKnobs[i] = std::make_unique<RingKnob> (*macroBindings[i], "Macro " + juce::String ((int) i + 1));
        addChildComponent (*macroKnobs[i]);
    }

    more.setHelp (helpFor ("more"));
    more.onClick = [this] { model.setUiValue (uistate::advancedOpen, ! (bool) model.uiValue (uistate::advancedOpen, false)); };
    addAndMakeVisible (more);

    update();
}

ControlBar::~ControlBar() = default;

std::unique_ptr<RingKnob> ControlBar::knob (ValueBinding& b, const juce::String& label)
{
    auto k = std::make_unique<RingKnob> (b, label);
    addAndMakeVisible (*k);
    return k;
}

void ControlBar::makeBindings()
{
    const auto f = [this] { return (size_t) selectedFilter; };

    // Instrument scope: the host parameters.
    auto* tune = own<ParameterBinding> (controller, params::tune);
    auto* glide = own<ParameterBinding> (controller, params::glide);
    auto* cutoff = own<ParameterBinding> (controller, ParameterBinding::IdSource ([this] { return selectedFilter == 0 ? params::filter1Cutoff : params::filter2Cutoff; }));
    auto* resonance = own<ParameterBinding> (controller, ParameterBinding::IdSource ([this] { return selectedFilter == 0 ? params::filter1Resonance : params::filter2Resonance; }));
    const char* envIds[] { params::ampAttack, params::ampDecay, params::ampSustain, params::ampRelease };
    std::array<ValueBinding*, 4> envParams {};
    for (size_t i = 0; i < 4; ++i)
        envParams[i] = own<ParameterBinding> (controller, envIds[i]);
    for (size_t i = 0; i < 8; ++i)
        macroBindings[i] = own<ParameterBinding> (controller, params::macroIds()[(int) i].toRawUTF8());

    auto* drive = own<InstrumentBinding> (model, InstrumentBinding::Spec {
        "drive", "Set drive", { 0.0f, 1.0f, 0.001f }, 0.0f, 0.01f,
        [] (const EditorModel& m) -> std::optional<float> { return m.instrument().voice.drive; },
        [] (EditorModel&, engine::Instrument& i, float v) { i.voice.drive = v; },
        [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }, {} });

    // Zone scope: Fine is the zone's own tuning.
    auto* fine = own<InstrumentBinding> (model, InstrumentBinding::Spec {
        "zoneFine", "Set zone fine tune", { -100.0f, 100.0f, 1.0f }, 0.0f, 1.0f / 200.0f,
        [] (const EditorModel& m) -> std::optional<float>
        {
            if (const auto* z = m.focusZone())
                return z->fineTune;
            return std::nullopt;
        },
        [] (EditorModel& m, engine::Instrument& i, float v)
        {
            for (auto* z : scopeZones (m, i))
                z->fineTune = v;
        },
        [] (float v) { return signedText (v, 0, "ct"); }, {} });

    // Group and zone scope: the offsets.
    const auto offsetSpec = [&] (const char* helpId, const juce::String& name, juce::NormalisableRange<float> range, float stepSize,
                                 std::pair<Get, Set> access, std::function<juce::String (float)> format)
    {
        return own<InstrumentBinding> (model, InstrumentBinding::Spec { helpId, name, range, 0.0f, stepSize, access.first, access.second, format, {} });
    };

    const auto cutoffText = [] (float v) { return signedText (v, 1, "st"); };
    const auto unitText = [] (float v) { return signedText (v, 2, {}); };
    const auto percentText = [] (float v) { return signedText (v * 100.0f, 0, "%"); };

    auto* groupCutoff = offsetSpec ("offsetCutoff", "Set group cutoff offset", symmetric (120.0f, 0.1f), 1.0f / 240.0f,
                                    groupOffset ([f] (engine::Offsets& o) -> float& { return o.cutoff[f()]; }), cutoffText);
    auto* zoneCutoff = offsetSpec ("offsetCutoff", "Set zone cutoff offset", symmetric (120.0f, 0.1f), 1.0f / 240.0f,
                                   zoneOffset ([f] (engine::Offsets& o) -> float& { return o.cutoff[f()]; }), cutoffText);
    auto* groupRes = offsetSpec ("offsetResonance", "Set group resonance offset", { -1.0f, 1.0f, 0.01f }, 0.01f,
                                 groupOffset ([f] (engine::Offsets& o) -> float& { return o.resonance[f()]; }), unitText);
    auto* zoneRes = offsetSpec ("offsetResonance", "Set zone resonance offset", { -1.0f, 1.0f, 0.01f }, 0.01f,
                                zoneOffset ([f] (engine::Offsets& o) -> float& { return o.resonance[f()]; }), unitText);
    auto* groupDrive = offsetSpec ("offsetDrive", "Set group drive offset", { -1.0f, 1.0f, 0.01f }, 0.01f,
                                   groupOffset ([] (engine::Offsets& o) -> float& { return o.drive; }), percentText);
    auto* zoneDrive = offsetSpec ("offsetDrive", "Set zone drive offset", { -1.0f, 1.0f, 0.01f }, 0.01f,
                                  zoneOffset ([] (engine::Offsets& o) -> float& { return o.drive; }), percentText);

    // ENV 1's stages: attack is index 1, decay 3, release 4 of delay, attack, hold, decay, release.
    const char* envHelp[] { "offsetAttack", "offsetDecay", "offsetSustain", "offsetRelease" };
    const char* envNames[] { "attack", "decay", "sustain", "release" };
    const size_t envStage[] { 1, 3, 0, 4 };
    for (size_t i = 0; i < 4; ++i)
    {
        const auto isSustain = i == 2;
        const auto stage = envStage[i];
        auto field = [isSustain, stage] (engine::Offsets& o) -> float& { return isSustain ? o.envSustain[0] : o.envTime[0][stage]; };
        const auto range = isSustain ? juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f) : symmetric (20.0f, 0.001f);
        const auto format = isSustain ? std::function<juce::String (float)> (percentText)
                                      : std::function<juce::String (float)> ([] (float v) { return (v > 0.0f ? "+" : "") + secondsText (v); });
        auto* groupEnv = offsetSpec (envHelp[i], juce::String ("Set group ") + envNames[i] + " offset", range, 0.01f, groupOffset (field), format);
        auto* zoneEnv = offsetSpec (envHelp[i], juce::String ("Set zone ") + envNames[i] + " offset", range, 0.01f, zoneOffset (field), format);
        envBindings[i] = own<ScopedBinding> (model, envParams[i], groupEnv, zoneEnv);
    }

    // Groups carry no pitch of their own (src/dsp/engine/NOTES.md, Offsets): Pitch dims there.
    pitchBinding = own<ScopedBinding> (model, tune, nullptr, fine);
    glideBinding = own<ScopedBinding> (model, glide, nullptr, nullptr);
    cutoffBinding = own<ScopedBinding> (model, cutoff, groupCutoff, zoneCutoff);
    resonanceBinding = own<ScopedBinding> (model, resonance, groupRes, zoneRes);
    driveBinding = own<ScopedBinding> (model, drive, groupDrive, zoneDrive);
}

std::vector<ValueControl*> ControlBar::valueControls()
{
    std::vector<ValueControl*> out { pitchKnob.get(), glideKnob.get(), cutoffKnob.get(), resonanceKnob.get(), driveKnob.get() };
    for (auto& e : envFields)
        out.push_back (e.get());
    for (int i = 0; i < shownMacros; ++i)
        out.push_back (macroKnobs[(size_t) i].get());
    return out;
}

//==============================================================================
juce::String ControlBar::filterTypeText (const engine::FilterSettings& f)
{
    const auto name = juce::String (filterModeNames[(int) f.mode]);
    if (f.mode == engine::FilterMode::off || f.mode == engine::FilterMode::ladder)
        return name;
    return name + (f.slope24 ? " 24" : " 12");
}

juce::PopupMenu ControlBar::filterTypeMenu() const
{
    const auto& f = model.instrument().voice.filters[(size_t) selectedFilter];
    juce::PopupMenu m;
    for (int i = 0; i < 7; ++i)
        m.addItem (1 + i, filterModeNames[i], true, (int) f.mode == i);
    m.addSeparator();
    const auto slopes = f.mode != engine::FilterMode::off && f.mode != engine::FilterMode::ladder;
    m.addItem (20, "12 dB per octave", slopes, slopes && ! f.slope24);
    m.addItem (21, "24 dB per octave", slopes, slopes && f.slope24);
    return m;
}

void ControlBar::performFilterTypeItem (int itemId)
{
    const auto index = (size_t) selectedFilter;
    if (itemId >= 1 && itemId <= 7)
        model.edit ("Set filter type", [index, itemId] (engine::Instrument& i) { i.voice.filters[index].mode = (engine::FilterMode) (itemId - 1); });
    else if (itemId == 20 || itemId == 21)
        model.edit ("Set filter slope", [index, itemId] (engine::Instrument& i) { i.voice.filters[index].slope24 = itemId == 21; });
    update();
}

//==============================================================================
void ControlBar::setCompact (bool c)
{
    if (c == compact)
        return;
    compact = c;
    editAt.setCompact (c);
    resized();
}

void ControlBar::update()
{
    editAt.update();
    filterSelect.update();
    chip.update();

    const auto scope = model.scope();
    const auto& instrument = model.instrument();

    // What follows the scope, the selection and the data: only when one of them moved.
    const auto key = std::make_tuple ((int) scope, model.instrumentRevision(), model.selectedGroups(), model.selectedZones(), selectedFilter);
    if (key != scopeKey)
    {
        scopeKey = key;
        pitchKnob->setLabel (scope == engine::UiScope::zone ? "Fine" : "Tune");
        const std::pair<ValueControl*, ScopedBinding*> controls[] {
            { pitchKnob.get(), pitchBinding }, { glideKnob.get(), glideBinding }, { cutoffKnob.get(), cutoffBinding },
            { resonanceKnob.get(), resonanceBinding }, { driveKnob.get(), driveBinding },
            { envFields[0].get(), envBindings[0] }, { envFields[1].get(), envBindings[1] },
            { envFields[2].get(), envBindings[2] }, { envFields[3].get(), envBindings[3] } };
        for (const auto& [c, b] : controls)
        {
            c->setDimmed (! b->editsAtScope());
            c->setHelp (b->help());
        }

        // Offsets swing both ways from 0, so their arcs start at the middle.
        const auto origin = scope == engine::UiScope::instrument ? 0.0f : 0.5f;
        for (auto* k : { cutoffKnob.get(), resonanceKnob.get(), driveKnob.get() })
            if (! juce::approximatelyEqual (k->getArcOrigin(), origin))
                k->setArcOrigin (origin);
        if (! juce::approximatelyEqual (pitchKnob->getArcOrigin(), 0.5f))
            pitchKnob->setArcOrigin (0.5f);

        filterType.setText (filterTypeText (instrument.voice.filters[(size_t) selectedFilter]));
    }

    for (auto* k : { pitchKnob.get(), glideKnob.get(), cutoffKnob.get(), resonanceKnob.get(), driveKnob.get() })
        k->update();
    for (auto& f : envFields)
        f->update();

    for (size_t i = 0; i < macroKnobs.size(); ++i)
    {
        auto& k = *macroKnobs[i];
        const auto name = instrument.macroNames[i].isNotEmpty() ? instrument.macroNames[i] : "Macro " + juce::String ((int) i + 1);
        if (k.getLabel() != name)
            k.setLabel (name);
        k.update();
    }

    // The picture: the instrument's envelope plus the focus's offsets at the scope.
    auto attack = controller.parameter (params::ampAttack).convertFrom0to1 (controller.normalised (params::ampAttack));
    auto decay = controller.parameter (params::ampDecay).convertFrom0to1 (controller.normalised (params::ampDecay));
    auto sustain = controller.parameter (params::ampSustain).convertFrom0to1 (controller.normalised (params::ampSustain));
    auto release = controller.parameter (params::ampRelease).convertFrom0to1 (controller.normalised (params::ampRelease));
    // The parameters are in ms and percent (src/plugin/Parameters.h); the offsets in seconds and 0 … 1.
    attack /= 1000.0f;
    decay /= 1000.0f;
    release /= 1000.0f;
    sustain /= 100.0f;
    const auto addOffsets = [&] (const engine::Offsets& o)
    {
        attack += o.envTime[0][1];
        decay += o.envTime[0][3];
        release += o.envTime[0][4];
        sustain += o.envSustain[0];
    };
    if (scope != engine::UiScope::instrument)
        if (const auto* g = model.focusGroup())
            addOffsets (g->offsets);
    if (scope == engine::UiScope::zone)
        if (const auto* z = model.focusZone())
            addOffsets (z->offsets);
    envelope.setShape (attack, decay, sustain, release);

    more.setOn ((bool) model.uiValue (uistate::advancedOpen, false));
}

void ControlBar::resized()
{
    sections.clear();
    auto area = getLocalBounds().reduced (16, 0).withTrimmedTop (compact ? 8 : 10).withTrimmedBottom (compact ? 6 : 10);
    const auto titleHeight = 14;
    const auto gap = compact ? 10 : 14;
    const auto knobD = compact ? 40.0f : 46.0f;
    const auto bigD = compact ? 48.0f : 56.0f;
    const auto knobH = RingKnob::heightFor (bigD, compact);
    const auto knobW = 58;

    const auto section = [&] (const juce::String& title, int width)
    {
        auto r = area.removeFromLeft (width);
        area.removeFromLeft (gap);
        sections.push_back ({ title, r.withHeight (titleHeight) });
        return r.withTrimmedTop (titleHeight + 4);
    };

    // More keeps its place at the right whatever the width; the envelope and the macros share what is left.
    const auto moreWidth = (int) std::ceil (more.idealWidth());
    auto moreArea = area.removeFromRight (moreWidth);
    more.setBounds (moreArea.withTrimmedTop (titleHeight + 4).removeFromTop (24));
    area.removeFromRight (gap);

    // Edit at: the segmented scope over the chip.
    {
        auto r = section ("EDIT AT", std::max (168, (int) std::ceil (editAt.wellWidth())));
        editAt.setBounds (r.removeFromTop ((int) Segmented::wellHeight).withWidth (std::min (r.getWidth(), (int) std::ceil (editAt.wellWidth()))));
        r.removeFromTop (6);
        chip.setBounds (r.withHeight (std::min (r.getHeight(), 44)));
    }

    const auto placeKnob = [&] (RingKnob& k, juce::Rectangle<int>& r, float d, int w)
    {
        k.setDiameter (d, compact);
        k.setBounds (r.removeFromLeft (w).withHeight (knobH).withY (r.getY() + (knobH - RingKnob::heightFor (d, compact))));
    };

    {
        auto r = section ("PITCH", knobW * 2 + 4);
        placeKnob (*pitchKnob, r, knobD, knobW);
        r.removeFromLeft (4);
        placeKnob (*glideKnob, r, knobD, knobW);
    }

    {
        auto r = section ("FILTER", 112 + 6 + knobW * 3 + 2);
        auto column = r.removeFromLeft (112);
        filterSelect.setBounds (column.removeFromTop ((int) Segmented::wellHeight).withWidth (std::min (column.getWidth(), (int) std::ceil (filterSelect.wellWidth()))));
        column.removeFromTop (6);
        filterType.setBounds (column.removeFromTop (24));
        r.removeFromLeft (6);
        placeKnob (*cutoffKnob, r, bigD, knobW + 2);
        placeKnob (*resonanceKnob, r, knobD, knobW);
        placeKnob (*driveKnob, r, knobD, knobW);
    }

    // The envelope: its picture over four read-outs where there is room, else the read-outs alone in two rows.
    {
        const auto fieldW = 80;     // "+300 ms" in the mono face, the box's padding and the one-letter label
        const auto full = area.getWidth() >= 4 * fieldW;
        auto r = section ("AMP ENVELOPE", full ? 4 * fieldW : std::min (area.getWidth(), 2 * fieldW + 8));
        const auto fieldsHeight = (int) ValueField::height;
        envelope.setVisible (full);
        if (full)
        {
            envelope.setBounds (r.removeFromTop (std::max (24, r.getHeight() - fieldsHeight - 6)));
            r.removeFromTop (6);
        }
        for (int i = 0; i < 4; ++i)
        {
            auto& field = *envFields[(size_t) i];
            const auto row = full ? 0 : i / 2;
            const auto column = full ? i : i % 2;
            const auto w = full ? fieldW : (r.getWidth() - 8) / 2;
            field.setWidths (8.0f, (float) w - 8.0f - ValueField::gap - 2.0f);
            field.setBounds (r.getX() + column * (w + (full ? 0 : 8)), r.getY() + row * (fieldsHeight + 6), w, fieldsHeight);
        }
    }

    const auto fits = juce::jlimit (0, 8, (area.getWidth() + 4) / (knobW + 4));
    shownMacros = fits;
    if (fits > 0)
    {
        auto r = section ("MACROS", fits * (knobW + 4) - 4);
        for (int i = 0; i < 8; ++i)
        {
            auto& k = *macroKnobs[(size_t) i];
            k.setVisible (i < fits);
            if (i < fits)
            {
                placeKnob (k, r, knobD, knobW);
                r.removeFromLeft (4);
            }
        }
    }
    else
        for (auto& k : macroKnobs)
            k->setVisible (false);

    repaint();
}

void ControlBar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.surface);
    g.setColour (t.line);
    g.fillRect (0, 0, getWidth(), 1);

    g.setColour (t.secondary);
    g.setFont (capsFont (*fonts));
    for (const auto& s : sections)
        g.drawText (s.title, s.area, juce::Justification::centredLeft, false);
}

} // namespace agate::ui
