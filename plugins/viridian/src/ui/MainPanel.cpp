#include "ui/MainPanel.h"

#include "plugin/PluginProcessor.h"
#include "ui/SlotFace.h"
#include "ui/Texts.h"
#include "ui/UiState.h"

namespace viridian::ui
{

namespace
{
    constexpr int modelRadioGroup = 1;
    constexpr float unusedAlpha = 0.34f;

    juce::String minus() { return juce::String::fromUTF8 ("\xe2\x88\x92"); }
}

MainPanel::MainPanel (PanelController& c)
    : controller (c),
      curve (c, CurveDisplay::Look::glass),
      drawer (c, bubble)
{
    setOpaque (true);
    setSize (metrics::baseWidth, metrics::baseHeight);
    setWantsKeyboardFocus (false);

    curve.setBounds (drawing::snapped (layout::curveWindow()));
    addAndMakeVisible (curve);
    buildControls();
    buildArtwork();
    addChildComponent (drawer);
    addAndMakeVisible (advancedTab);
    addChildComponent (bubble);

    updateMeanings (false);
    applyUiState();

    for (auto& k : modelKeys)
        k->snapLamp();
    for (auto* k : keys())
        k->snapLamp();
}

void MainPanel::buildControls()
{
    auto* um = &controller.getUndoManager();

    // The model keys come first, so the keyboard's order follows the decisions: model, bands, level.
    for (const auto& m : modelInfos())
    {
        const auto i = (int) m.model;
        auto key = std::make_unique<LampButton> (juce::String (m.name).toUpperCase(), LampButton::Shape::wide);
        key->setKeyBounds (layout::modelKey (i));
        setTip (*key, slotface::modelTip (m.model));
        key->setTitle (juce::String (m.name) + " model");
        key->setRadioGroupId (modelRadioGroup, juce::dontSendNotification);
        key->setClickingTogglesState (false);
        key->onClick = [this, i] { modelAttachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (*key);
        modelKeys[(size_t) i] = std::move (key);
    }
    modelAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::model), [this] (float v)
    {
        for (int i = 0; i < numModels; ++i)
            modelKeys[(size_t) i]->setToggleState (i == juce::roundToInt (v), juce::dontSendNotification);
    }, um);
    modelAttachment->sendInitialUpdate();

    auto bindToggle = [this, um] (LampButton& b, const char* id, juce::Rectangle<float> key)
    {
        b.setKeyBounds (key);
        b.setClickingTogglesState (true);
        addAndMakeVisible (b);
        buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (controller.parameter (id), b, um));
    };

    // Column by column; what each knob says is updateMeanings'.
    for (int i = 0; i < numControls; ++i)
    {
        const auto control = static_cast<Control> (i);
        const auto slot = slotOf (control);
        if (control == shapeControl (slot))
        {
            bindToggle (control == Control::lowShape ? lowShapeKey : highShapeKey, params::controlId (control), layout::shapeKey (slot));
            continue;
        }

        const auto centre = layout::controlCentre (control);
        SlotKnob k { control, nullptr, std::make_unique<KnobScale>() };
        k.scale->setKnobCentre (centre, layout::slotKnobDiameter);
        addAndMakeVisible (*k.scale);

        k.knob = std::make_unique<Knob> (controller.parameter (control), um, slotface::knobStyle (Model::console, false, control));
        k.knob->setValueBubble (&bubble);
        k.knob->setBounds (drawing::snapped (layout::knobBounds (centre, layout::slotKnobDiameter)));
        k.knob->setResetValue ([this, control] { return slotface::resetPosition (controller.readMeanings().model, control); });
        slotKnobs.push_back (std::move (k));
    }
    // Above every scale: neighbouring scales overlap the knobs' bounds.
    for (auto& k : slotKnobs)
        addAndMakeVisible (*k.knob);

    bindToggle (eqInKey, params::eqIn, layout::eqInKey());
    setTip (eqInKey, tips::eqIn());
    bindToggle (altKey, params::alt, layout::altKey());

    auto addKnob = [this, um] (const char* id, juce::Point<float> centre, KnobStyle style, const Tip& tip)
    {
        artwork.knobs.push_back ({ centre, style });
        auto knob = std::make_unique<Knob> (controller.parameter (id), um, style);
        knob->setValueBubble (&bubble);
        setTip (*knob, tip);
        knob->setBounds (drawing::snapped (layout::knobBounds (centre, style.diameter)));
        addAndMakeVisible (*knob);
        knobs.push_back (std::move (knob));
    };

    {
        KnobStyle s;
        s.title = "DRIVE";
        s.diameter = layout::driveDiameter;
        s.hero = true;
        s.dragPixelsForFullRange = 300.0f;
        auto& p = controller.parameter (params::drive);
        for (int db = -12; db <= 24; db += 3)
        {
            const auto position = p.convertTo0to1 ((float) db);
            s.tickPositions.push_back (position);
            if (db % 6 == 0)
                s.marks.push_back ({ position, db == 0 ? juce::String ("0") : (db > 0 ? "+" : minus()) + juce::String (std::abs (db)), true });
        }
        addKnob (params::drive, layout::driveCentre(), s, tips::panelDrag (tips::drive()));
    }
    bindToggle (autoGainKey, params::autoGain, layout::autoGainKey());
    setTip (autoGainKey, tips::autoGain());
    {
        KnobStyle s;
        s.title = "STEREO";
        s.diameter = layout::slotKnobDiameter;
        s.steps = numStereoModes;
        s.ticks = numStereoModes;
        s.dragPixelsForFullRange = 90.0f;
        s.marks = { { 0.0f, "L R", true }, { 0.5f, "MID", false }, { 1.0f, "SIDE", true } };
        addKnob (params::stereo, layout::stereoCentre(), s, tips::stereo());
    }
    {
        KnobStyle s;
        s.title = "OUTPUT";
        s.diameter = layout::slotKnobDiameter;
        s.centreDetent = true;
        s.marks = { { 0.0f, minus() + "24", true }, { 0.5f, "0", false }, { 1.0f, "+24", true } };
        addKnob (params::output, layout::outputCentre(), s, tips::catchesAt (tips::output(), tips::catchesAt0dB));
    }

    advancedTab.setClickingTogglesState (false);
    advancedTab.onClick = [this] { setAdvancedOpen (! drawer.isOpen()); };
}

void MainPanel::buildArtwork()
{
    artwork.grooves.push_back ({ layout::rightGrooveX, 78.0f, layout::rightGrooveX, 600.0f });
    for (int s = 1; s < numSlots; ++s)
    {
        const auto x = layout::left + layout::slotWidth * (float) s;
        artwork.grooves.push_back ({ x, 270.0f, x, 588.0f });
    }

    artwork.wells.push_back (layout::modelKey (0).getUnion (layout::modelKey (numModels - 1)).expanded (7.0f, 8.0f));
    artwork.wells.push_back (layout::eqInKey().expanded (8.0f));
    artwork.wells.push_back (layout::altKey().expanded (8.0f));
}

Knob* MainPanel::findKnob (const juce::String& parameterId) const
{
    for (const auto& k : slotKnobs)
        if (parameterId == params::controlId (k.control))
            return k.knob.get();
    for (const auto& k : knobs)
        if (k->getParameter().getParameterID() == parameterId)
            return k.get();
    return drawer.findKnob (parameterId);
}

void MainPanel::updateMeanings (bool animate)
{
    const auto m = controller.readMeanings();
    if (meaningsShown && m == shown)
        return;

    const auto fade = animate && meaningsShown;
    const auto previous = shown;
    const auto first = ! meaningsShown;
    shown = m;
    meaningsShown = true;

    for (auto& k : slotKnobs)
    {
        const auto& c = controlInfo (m.model, m.alt, k.control);
        const auto unused = slotface::isUnused (c);
        const auto style = slotface::knobStyle (m.model, m.alt, k.control);
        k.knob->setStyle (style);
        k.knob->refreshValueText();
        k.knob->setTitle (slotface::controlTip (m.model, m.alt, k.control).title);
        k.knob->setEnabled (! unused);
        k.knob->setAlpha (unused ? unusedAlpha : 1.0f);
        k.scale->setAlpha (c.kind == Kind::dim ? unusedAlpha : 1.0f);
        k.scale->setStyle (style, fade);

        auto tip = slotface::controlTip (m.model, m.alt, k.control);
        if (! unused)
            tip = style.centreDetent ? tips::catchesAt (tip, tips::catchesAt0dB) : tips::panelDrag (tip);
        setTip (*k.knob, tip);
    }

    for (const auto control : { Control::lowShape, Control::highShape })
    {
        auto& key = getShapeKey (slotOf (control));
        const auto unused = slotface::isUnused (controlInfo (m.model, m.alt, control));
        key.setLabel (slotface::legend (m.model, m.alt, control));
        key.setTitle (slotface::slotName (slotOf (control)).toLowerCase() + " shape");
        key.setDimmed (unused);
        key.setEnabled (! unused);
        key.setAlpha (unused ? 0.5f : 1.0f);
        setTip (key, slotface::controlTip (m.model, m.alt, control));
    }

    if (first || m.model != previous.model)
    {
        repaint();
        const auto& a = info (m.model).alt;
        altKey.setLabel (a.active ? a.legend : "ALT");
        altKey.setTitle (a.active ? juce::String (a.legend) : juce::String ("Alt"));
        altKey.setDimmed (! a.active);
        altKey.setEnabled (a.active);
        altKey.setAlpha (a.active ? 1.0f : 0.5f);
        setTip (altKey, slotface::altTip (m.model));
    }
}

int MainPanel::getBaseHeight() const noexcept
{
    return metrics::baseHeight + (drawer.isOpen() ? juce::roundToInt (layout::deckHeight) : 0);
}

void MainPanel::setAdvancedOpen (bool shouldBeOpen)
{
    controller.getHost().getUiState().setProperty (uistate::advancedOpen, shouldBeOpen, nullptr);
    drawer.setOpen (shouldBeOpen);
    advancedTab.setOpenState (shouldBeOpen);
    setSize (metrics::baseWidth, getBaseHeight());
    if (onBaseSizeChanged != nullptr)
        onBaseSizeChanged();
    if (refreshHeader != nullptr)
        refreshHeader();
}

void MainPanel::applyUiState()
{
    const auto open = (bool) controller.getHost().getUiState().getProperty (uistate::advancedOpen, false);
    if (open != drawer.isOpen())
        setAdvancedOpen (open);
    advancedTab.setOpenState (open);
}

void MainPanel::animateFrame (float dt)
{
    updateMeanings (true);

    for (auto& k : modelKeys)
        k->tick (dt);
    for (auto* k : keys())
        k->tick (dt);
    for (auto& k : slotKnobs)
        k.scale->tick (dt);

    const auto curveChanged = controller.updateCurve();
    const auto analyserMoved = controller.updateAnalyser (dt);
    curve.tick (dt, curveChanged || analyserMoved);
    drawer.tick (dt);
}

void MainPanel::resized()
{
    drawer.setBounds (layout::deck().toNearestInt());
    advancedTab.setBounds (layout::advancedTab (drawer.isOpen()).toNearestInt());
}

void MainPanel::paint (juce::Graphics& g)
{
    const auto panelArea = juce::Rectangle<float> ((float) metrics::baseWidth, (float) metrics::baseHeight);

    panelLayer.draw (g, panelArea, [this] (juce::Graphics& lg, juce::Rectangle<float> area, float scale)
    {
        const auto panel = area.withTrimmedTop (metrics::headerHeight);
        renderPanelArtwork (lg, panel, artwork, *fonts, scale);

        lg.setGradientFill (juce::ColourGradient (juce::Colour (0x70000000), 0.0f, panel.getY(),
                                                  juce::Colour (0x00000000), 0.0f, panel.getY() + 9.0f, false));
        lg.fillRect (panel.withHeight (9.0f));
    });

    // Not in the layer: a slot the model lacks dims whole.
    const auto font = drawing::tracked (fonts->legend (metrics::legendSize), metrics::legendTracking);
    for (int s = 0; s < numSlots; ++s)
    {
        const auto slot = static_cast<Slot> (s);
        const auto beside = shapeControl (slot) != noControl;
        const auto alpha = slotface::isMissing (shown.model, shown.alt, slot) ? unusedAlpha : 1.0f;
        drawing::drawLegend (g, slotface::slotName (slot), font, layout::slotTitle (slot),
                             beside ? juce::Justification::centredRight : juce::Justification::centred,
                             Theme::palette().legend.withMultipliedAlpha (alpha));
    }
}

} // namespace viridian::ui
