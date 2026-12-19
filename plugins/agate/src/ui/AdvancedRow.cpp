#include "ui/AdvancedRow.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/Theme.h"

namespace agate::ui
{

using namespace myzel::workbench;

namespace
{
    constexpr std::int64_t preloadChoices[] { 8192, 16384, 32768, 65536, 131072, 262144 };
    const char* const mpeNames[] { "Off", "Lower zone", "Upper zone", "Both zones" };
}

AdvancedRow::AdvancedRow (AgateController& c, EditorModel& m) : controller (c), model (m)
{
    setOpaque (true);

    const auto own = [this] (auto binding)
    {
        auto* raw = binding.get();
        owned.push_back (std::move (binding));
        return raw;
    };

    auto* volume = own (std::make_unique<ParameterBinding> (controller, params::volume));
    auto* panParam = own (std::make_unique<ParameterBinding> (controller, params::pan));

    const auto dbText = [] (float v) { return withMinus (juce::String (v, 1) + " dB"); };
    const auto panText = [] (float v)
    {
        const auto p = juce::roundToInt (v * 100.0f);
        return p == 0 ? juce::String ("C") : juce::String (std::abs (p)) + (p < 0 ? " L" : " R");
    };

    auto* groupLevel = own (std::make_unique<InstrumentBinding> (model, InstrumentBinding::Spec {
        "groupLevel", "Set group level", { -96.0f, 12.0f, 0.1f, 2.5f }, 0.0f, 0.005f,
        [] (const EditorModel& em) -> std::optional<float>
        {
            if (const auto* g = em.focusGroup())
                return g->levelDb;
            return std::nullopt;
        },
        [] (EditorModel& em, engine::Instrument& i, float v)
        {
            for (auto* g : scopeGroups (em, i))
                g->levelDb = v;
        }, dbText, {} }));
    auto* zoneLevel = own (std::make_unique<InstrumentBinding> (model, InstrumentBinding::Spec {
        "zoneLevel", "Set zone level", { -96.0f, 24.0f, 0.1f, 2.5f }, 0.0f, 0.005f,
        [] (const EditorModel& em) -> std::optional<float>
        {
            if (const auto* z = em.focusZone())
                return z->levelDb;
            return std::nullopt;
        },
        [] (EditorModel& em, engine::Instrument& i, float v)
        {
            for (auto* z : scopeZones (em, i))
                z->levelDb = v;
        }, dbText, {} }));
    auto* groupPan = own (std::make_unique<InstrumentBinding> (model, InstrumentBinding::Spec {
        "groupPan", "Set group pan", { -1.0f, 1.0f, 0.01f }, 0.0f, 0.005f,
        [] (const EditorModel& em) -> std::optional<float>
        {
            if (const auto* g = em.focusGroup())
                return g->pan;
            return std::nullopt;
        },
        [] (EditorModel& em, engine::Instrument& i, float v)
        {
            for (auto* g : scopeGroups (em, i))
                g->pan = v;
        }, panText, {} }));
    auto* zonePan = own (std::make_unique<InstrumentBinding> (model, InstrumentBinding::Spec {
        "zonePan", "Set zone pan", { -1.0f, 1.0f, 0.01f }, 0.0f, 0.005f,
        [] (const EditorModel& em) -> std::optional<float>
        {
            if (const auto* z = em.focusZone())
                return z->pan;
            return std::nullopt;
        },
        [] (EditorModel& em, engine::Instrument& i, float v)
        {
            for (auto* z : scopeZones (em, i))
                z->pan = v;
        }, panText, {} }));
    auto* voices = own (std::make_unique<InstrumentBinding> (model, InstrumentBinding::Spec {
        "polyphony", "Set polyphony", { 1.0f, 256.0f, 1.0f, 0.4f }, 64.0f, 1.0f / 255.0f,
        [] (const EditorModel& em) -> std::optional<float> { return (float) em.instrument().voice.polyphony; },
        [] (EditorModel&, engine::Instrument& i, float v) { i.voice.polyphony = juce::jlimit (1, 256, juce::roundToInt (v)); },
        [] (float v) { return juce::String (juce::roundToInt (v)); }, {} }));

    levelBinding = static_cast<ScopedBinding*> (own (std::make_unique<ScopedBinding> (model, volume, groupLevel, zoneLevel)));
    panBinding = static_cast<ScopedBinding*> (own (std::make_unique<ScopedBinding> (model, panParam, groupPan, zonePan)));

    level = std::make_unique<ValueField> (*levelBinding, "Level");
    pan = std::make_unique<ValueField> (*panBinding, "Pan");
    polyphony = std::make_unique<ValueField> (*voices, "Voices");
    for (auto* f : { level.get(), pan.get(), polyphony.get() })
        addAndMakeVisible (*f);

    voiceMode.setHelp (helpFor (params::polyMode));
    voiceMode.setCompact (true);
    voiceMode.getIndex = [this] { return controller.choice (params::polyMode); };
    voiceMode.setIndex = [this] (int i) { controller.setNormalised (params::polyMode, controller.parameter (params::polyMode).convertTo0to1 ((float) i)); };
    addAndMakeVisible (voiceMode);

    quality.setHelp (helpFor (params::quality));
    quality.setCompact (true);
    quality.getIndex = [this] { return controller.choice (params::quality); };
    quality.setIndex = [this] (int i) { controller.setNormalised (params::quality, controller.parameter (params::quality).convertTo0to1 ((float) i)); };
    addAndMakeVisible (quality);

    const auto menu = [this] (MenuButton& b, const char* helpId, std::function<juce::PopupMenu()> make, std::function<void (int)> perform)
    {
        b.setHelp (helpFor (helpId));
        b.setMonoText (true);
        b.onClick = [this, &b, make, perform]
        {
            if (showMenu != nullptr)
                showMenu (b, make(), [this, perform] (int item)
                {
                    perform (item);
                    update();
                });
        };
        addAndMakeVisible (b);
    };
    menu (preload, "preload", [this] { return preloadMenu(); }, [this] (int i) { performPreloadItem (i); });
    menu (output, "output", [this] { return outputMenu(); }, [this] (int i) { performOutputItem (i); });
    menu (mpe, "mpe", [this] { return mpeMenu(); }, [this] (int i) { performMpeItem (i); });

    update();
}

AdvancedRow::~AdvancedRow() = default;

juce::String AdvancedRow::preloadText (std::int64_t frames)
{
    return juce::String (frames / 1024) + " k";
}

juce::String AdvancedRow::outputText (int out)
{
    return out <= 0 ? juce::String ("Main") : "Out " + juce::String (out + 1);
}

juce::PopupMenu AdvancedRow::preloadMenu() const
{
    juce::PopupMenu m;
    const auto now = controller.getProcessor().preloadFrames();
    for (size_t i = 0; i < std::size (preloadChoices); ++i)
        m.addItem (1 + (int) i, preloadText (preloadChoices[i]) + " frames" + (preloadChoices[i] == 32768 ? " (default)" : ""), true,
                   preloadChoices[i] == now);
    return m;
}

void AdvancedRow::performPreloadItem (int itemId)
{
    if (itemId >= 1 && itemId <= (int) std::size (preloadChoices))
        controller.getProcessor().setPreloadFrames (preloadChoices[(size_t) itemId - 1]);
}

juce::PopupMenu AdvancedRow::outputMenu() const
{
    juce::PopupMenu m;
    const auto scope = model.scope();
    auto current = 0;
    if (scope == engine::UiScope::zone)
    {
        const auto* z = model.focusZone();
        current = z != nullptr ? z->output : -1;
        m.addItem (1, "Group's output", z != nullptr, current < 0);
        m.addSeparator();
    }
    else if (const auto* g = model.focusGroup())
        current = g->output;

    for (int o = 0; o <= 8; ++o)
        m.addItem (10 + o, outputText (o), scope != engine::UiScope::instrument, current == o);
    return m;
}

void AdvancedRow::performOutputItem (int itemId)
{
    const auto out = itemId == 1 ? -1 : itemId - 10;
    if (out < -1 || out > 8)
        return;
    if (model.scope() == engine::UiScope::zone)
        model.edit ("Set zone output", [this, out] (engine::Instrument& i)
        {
            for (auto* z : scopeZones (model, i))
                z->output = out;
        });
    else if (model.scope() == engine::UiScope::group && out >= 0)
        model.edit ("Set group output", [this, out] (engine::Instrument& i)
        {
            for (auto* g : scopeGroups (model, i))
                g->output = out;
        });
}

juce::PopupMenu AdvancedRow::mpeMenu() const
{
    juce::PopupMenu m;
    const auto now = (int) model.instrument().voice.mpe;
    for (int i = 0; i < 4; ++i)
        m.addItem (1 + i, mpeNames[i], true, now == i);
    return m;
}

void AdvancedRow::performMpeItem (int itemId)
{
    if (itemId >= 1 && itemId <= 4)
        model.edit ("Set MPE", [itemId] (engine::Instrument& i) { i.voice.mpe = (engine::MpeMode) (itemId - 1); });
}

void AdvancedRow::update()
{
    const auto key = std::make_tuple ((int) model.scope(), model.instrumentRevision(), model.selectedGroups(), model.selectedZones());
    if (key != scopeKey)
    {
        scopeKey = key;
        level->setDimmed (! levelBinding->editsAtScope());
        level->setHelp (levelBinding->help());
        pan->setDimmed (! panBinding->editsAtScope());
        pan->setHelp (panBinding->help());
    }
    for (auto* f : { level.get(), pan.get(), polyphony.get() })
        f->update();
    voiceMode.update();
    quality.update();

    preload.setText (preloadText (controller.getProcessor().preloadFrames()));

    const auto scope = model.scope();
    juce::String outText = juce::String::fromUTF8 ("\xe2\x80\x94");
    if (scope == engine::UiScope::group)
    {
        if (const auto* g = model.focusGroup())
            outText = outputText (g->output);
    }
    else if (scope == engine::UiScope::zone)
    {
        if (const auto* z = model.focusZone())
            outText = z->output < 0 ? juce::String ("Group's") : outputText (z->output);
    }
    output.setText (outText);
    output.setAlpha (scope == engine::UiScope::instrument ? 0.5f : 1.0f);

    mpe.setText (mpeNames[(int) model.instrument().voice.mpe]);
}

void AdvancedRow::resized()
{
    const auto labelFont = fonts->sans (type::label);
    const auto h = 24;

    // Narrow windows tighten the gaps, then drop the labels the segments explain themselves.
    const auto layoutWith = [&] (int gap, bool segmentLabels, bool apply)
    {
        if (apply)
            labels.clear();
        auto area = getLocalBounds().reduced (16, 0);
        auto used = 0;
        const auto take = [&] (int w)
        {
            auto r = area.removeFromLeft (w);
            used += w;
            return r;
        };
        const auto field = [&] (ValueField& f, float labelW, float boxW)
        {
            if (apply)
                f.setWidths (labelW, boxW);
            const auto w = (int) std::ceil (labelW + ValueField::gap + boxW);
            const auto r = take (w);
            if (apply)
                f.setBounds (r.withSizeKeepingCentre (w, (int) ValueField::height));
            take (gap);
        };
        const auto labelled = [&] (const juce::String& text, juce::Component& c, int w, int ch, bool withLabel)
        {
            if (withLabel)
            {
                const auto r = take ((int) std::ceil (textWidth (labelFont, text)) + 8);
                if (apply)
                    labels.push_back ({ text, r });
            }
            const auto r = take (w);
            if (apply)
                c.setBounds (r.withSizeKeepingCentre (w, ch));
            take (gap);
        };

        field (*level, textWidth (labelFont, "Level"), 64.0f);
        field (*pan, textWidth (labelFont, "Pan"), 48.0f);
        field (*polyphony, textWidth (labelFont, "Voices"), 40.0f);
        labelled ("Mode", voiceMode, (int) std::ceil (voiceMode.wellWidth()), (int) Segmented::wellHeight, segmentLabels);
        labelled ("Quality", quality, (int) std::ceil (quality.wellWidth()), (int) Segmented::wellHeight, segmentLabels);
        labelled ("Preload", preload, 64, h, true);
        labelled ("Output", output, 76, h, true);
        labelled ("MPE", mpe, 100, h, true);
        return used - gap;
    };

    const auto room = getWidth() - 32;
    if (layoutWith (18, true, false) <= room)
        layoutWith (18, true, true);
    else if (layoutWith (12, false, false) <= room)
        layoutWith (12, false, true);
    else
        layoutWith (6, false, true);
    repaint();
}

void AdvancedRow::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.surface);
    g.setColour (t.lineSoft);
    g.fillRect (16, 0, getWidth() - 32, 1);
    g.setColour (t.secondary);
    g.setFont (fonts->sans (type::label));
    for (const auto& [text, r] : labels)
        g.drawText (text, r, juce::Justification::centredLeft, false);
}

} // namespace agate::ui
