#include "ui/StudioPanel.h"

#include "plugin/PluginProcessor.h"
#include "ui/SlotFace.h"
#include "ui/Texts.h"

namespace viridian::ui
{

namespace
{
    constexpr int modelRadioGroup = 1101, stereoRadioGroup = 1102, modeRadioGroup = 1103, speedRadioGroup = 1104;
    constexpr float peakFallPerSecond = 0.35f;      // about 3.7 dB a second

    std::vector<StudioMeters::Channel> channels (ViridianProcessor& p)
    {
        auto& m = p.getMeters();
        return { { "IN",  [&m] { return m.inputRms.load (std::memory_order_relaxed); }, [&m] { return m.inputPeak.exchange (0.0f, std::memory_order_relaxed); } },
                 { "OUT", [&m] { return m.outputRms.load (std::memory_order_relaxed); }, [&m] { return m.outputPeak.exchange (0.0f, std::memory_order_relaxed); } } };
    }

    /** The row a control takes in its slot's card. */
    int rowOf (Control c) noexcept
    {
        const auto slot = slotOf (c);
        return c == frequencyControl (slot) ? 0 : c == gainControl (slot) ? 1 : 2;
    }
}

StudioPanel::StudioPanel (PanelController& c)
    : controller (c),
      graph (c, CurveDisplay::Look::card),
      meters (channels (c.getProcessor()), std::nullopt, tips::meters())
{
    setOpaque (true);
    setSize (metrics::baseWidth, metrics::baseHeight);
    setWantsKeyboardFocus (false);

    buildControls();
    graph.setBounds (studio::graph().toNearestInt());
    graph.onActiveSlotChanged = [this] { repaint (0, (int) studio::slotCardsTop - 2, (int) studio::graphCard().getRight() + 2, metrics::baseHeight); };
    addAndMakeVisible (graph);
    meters.setBounds (studio::meters().toNearestInt());
    addAndMakeVisible (meters);

    updateMeanings();
}

StudioPanel::~StudioPanel() = default;

StudioSlider& StudioPanel::addSlider (const char* id, const juce::String& label, juce::Rectangle<float> bounds, const Tip& tip)
{
    auto slider = std::make_unique<StudioSlider> (controller.parameter (id), &controller.getUndoManager(), label);
    slider->setBounds (bounds.toNearestInt());
    setTip (*slider, tip);
    addAndMakeVisible (*slider);
    sliders.push_back (std::move (slider));
    return *sliders.back();
}

void StudioPanel::addToggle (StudioToggle& toggle, const char* id, juce::Rectangle<float> bounds)
{
    toggle.setBounds (bounds.toNearestInt());
    toggle.setClickingTogglesState (true);
    addAndMakeVisible (toggle);
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (controller.parameter (id), toggle, &controller.getUndoManager()));
}

void StudioPanel::buildControls()
{
    using namespace studio;
    auto* um = &controller.getUndoManager();

    for (const auto& m : modelInfos())
    {
        const auto i = (int) m.model;
        auto row = std::make_unique<ModelRow> (i, m.name, m.tagline);
        row->setBounds (modelRow (i).toNearestInt());
        setTip (*row, slotface::modelTip (m.model));
        row->setRadioGroupId (modelRadioGroup, juce::dontSendNotification);
        row->setClickingTogglesState (false);
        row->onClick = [this, i] { modelAttachment->setValueAsCompleteGesture ((float) i); };
        row->onStep = [this, i] (int delta)
        {
            const auto next = juce::jlimit (0, numModels - 1, i + delta);
            modelAttachment->setValueAsCompleteGesture ((float) next);
            modelRows[(size_t) next]->grabKeyboardFocus();
        };
        addAndMakeVisible (*row);
        modelRows[(size_t) i] = std::move (row);
    }
    modelAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::model), [this] (float v)
    {
        for (int i = 0; i < numModels; ++i)
            modelRows[(size_t) i]->setToggleState (i == juce::roundToInt (v), juce::dontSendNotification);
    }, um);
    modelAttachment->sendInitialUpdate();

    addToggle (altKey, params::alt, switchFor (0));
    addToggle (eqInKey, params::eqIn, switchFor (1));
    eqInKey.setTitle ("EQ In");
    setTip (eqInKey, tips::eqIn());

    static constexpr std::array styles { StudioToggle::Style::segmentLeft, StudioToggle::Style::chip, StudioToggle::Style::segmentRight };
    const auto names = params::stereoModeNames();
    for (int i = 0; i < numStereoModes; ++i)
    {
        auto key = std::make_unique<StudioToggle> (names[i].toUpperCase(), styles[(size_t) i]);
        key->setBounds (stereoKey (i).toNearestInt());
        key->setTitle ("Stereo: " + names[i]);
        key->setRadioGroupId (stereoRadioGroup, juce::dontSendNotification);
        key->setClickingTogglesState (false);
        key->onClick = [this, i] { stereoAttachment->setValueAsCompleteGesture ((float) i); };
        setTip (*key, tips::stereo());
        addAndMakeVisible (*key);
        stereoKeys[(size_t) i] = std::move (key);
    }
    stereoAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::stereo), [this] (float v)
    {
        for (int i = 0; i < numStereoModes; ++i)
            stereoKeys[(size_t) i]->setToggleState (i == juce::roundToInt (v), juce::dontSendNotification);
    }, um);
    stereoAttachment->sendInitialUpdate();

    auto addKeys = [this] (std::array<std::unique_ptr<StudioToggle>, 3>& keys, int radioGroup, std::array<const char*, 3> labels,
                           const juce::String& name, const Tip& tip, auto area, auto choose)
    {
        for (int i = 0; i < 3; ++i)
        {
            auto key = std::make_unique<StudioToggle> (labels[(size_t) i], StudioToggle::Style::chip);
            key->setBounds (area (i).toNearestInt());
            key->setTitle (name + " " + juce::String (labels[(size_t) i]).toLowerCase());
            key->setRadioGroupId (radioGroup, juce::dontSendNotification);
            key->setClickingTogglesState (false);
            key->onClick = [this, choose, i]
            {
                choose (i);
                refreshAnalyserKeys();
            };
            setTip (*key, tip);
            addAndMakeVisible (*key);
            keys[(size_t) i] = std::move (key);
        }
    };
    addKeys (modeKeys, modeRadioGroup, { "OFF", "POST", "PRE + POST" }, "Analyser", tips::analyserMode(), [] (int i) { return modeChip (i); },
             [this] (int i) { controller.setAnalyserMode (static_cast<PanelController::AnalyserMode> (i)); });
    addKeys (speedKeys, speedRadioGroup, { "SLOW", "MED", "FAST" }, "Analyser speed", tips::analyserSpeed(), [] (int i) { return speedChip (i); },
             [this] (int i) { controller.setAnalyserSpeed (static_cast<AnalyserSpeed> (i)); });
    refreshAnalyserKeys();

    for (int i = 0; i < numControls; ++i)
    {
        const auto control = static_cast<Control> (i);
        const auto slot = slotOf (control);
        if (control == shapeControl (slot))
        {
            addToggle (control == Control::lowShape ? lowShapeKey : highShapeKey, params::controlId (control), shapeChip (slot));
            continue;
        }
        auto& s = addSlider (params::controlId (control), slotface::placeName (control), slotRow (slot, rowOf (control)), {});
        s.setValueToText ([this, control] (float position)
        {
            const auto m = controller.readMeanings();
            return params::controlText (m.model, m.alt, control, position);
        });
        s.setTextToValue ([this, control] (const juce::String& text)
        {
            const auto m = controller.readMeanings();
            return params::controlPositionFromText (m.model, m.alt, control, text);
        });
        s.setResetValue ([this, control] { return slotface::resetPosition (controller.readMeanings().model, control); });
        s.setFillFromRight (control == Control::lpfFreq);
        slotSliders[(size_t) i] = &s;
    }

    auto& drive = addSlider (params::drive, "DRIVE", outputRow (0), tips::drive().withContext ("The line below shows the level that meets the circuit; 0 dBFS is +18 dBu."));
    drive.setCaption ([this] { return shownCaption; });
    addToggle (autoGainKey, params::autoGain, autoGainSwitch());
    autoGainKey.setTitle ("Auto Gain");
    setTip (autoGainKey, tips::autoGain());
    addSlider (params::output, "OUTPUT", outputRow (1), tips::output()).setBipolar (true);
    addSlider (params::tolerance, "TOLERANCE", outputRow (2), tips::tolerance());
    addSlider (params::noise, "NOISE", outputRow (3), tips::noise());
}

StudioSlider* StudioPanel::findSlider (const juce::String& parameterId) const
{
    for (const auto& s : sliders)
        if (s->getParameter().getParameterID() == parameterId)
            return s.get();
    return nullptr;
}

void StudioPanel::refreshAnalyserKeys()
{
    for (int i = 0; i < 3; ++i)
    {
        modeKeys[(size_t) i]->setToggleState (i == (int) controller.getAnalyserMode(), juce::dontSendNotification);
        speedKeys[(size_t) i]->setToggleState (i == (int) controller.getAnalyserSpeed(), juce::dontSendNotification);
        speedKeys[(size_t) i]->setDimmed (controller.getAnalyserMode() == PanelController::AnalyserMode::off);
    }
}

void StudioPanel::updateMeanings()
{
    const auto m = controller.readMeanings();
    if (meaningsShown && m == shown)
        return;
    shown = m;
    meaningsShown = true;

    for (int i = 0; i < numControls; ++i)
    {
        const auto control = static_cast<Control> (i);
        const auto& c = controlInfo (m.model, m.alt, control);
        const auto unused = slotface::isUnused (c);
        const auto tip = slotface::controlTip (m.model, m.alt, control);

        if (auto* s = slotSliders[(size_t) i])
        {
            s->setLabel (c.kind == Kind::fixed ? slotface::placeName (control) : slotface::legend (m.model, m.alt, control));
            s->setTitle (tip.title);     // a screen reader hears no card: "Low frequency", not "FREQ"
            s->setBipolar (slotface::isBipolar (c));
            s->setSteps (c.kind == Kind::stepped ? numPositions (c) : 0);
            s->setDimmed (unused);
            s->setEnabled (! unused);
            setTip (*s, tip);
            s->repaint();
            continue;
        }

        auto& key = getShapeKey (slotOf (control));
        key.setLabel (slotface::legend (m.model, m.alt, control));
        key.setTitle (slotface::slotName (slotOf (control)).toLowerCase() + " shape");
        key.setDimmed (unused);
        key.setEnabled (! unused);
        setTip (key, tip);
    }

    const auto& a = info (m.model).alt;
    altKey.setTitle (a.active ? juce::String (a.legend) : juce::String ("Alt"));
    altKey.setDimmed (! a.active);
    altKey.setEnabled (a.active);
    setTip (altKey, slotface::altTip (m.model));
    repaint();
}

void StudioPanel::animateFrame (float dt)
{
    updateMeanings();
    refreshAnalyserKeys();

    const auto curveChanged = controller.updateCurve();
    const auto analyserMoved = controller.updateAnalyser (dt);
    graph.tick (dt, curveChanged || analyserMoved);

    // The meters take the peaks, so the caption follows the block RMS and adds a sine's 3 dB.
    const auto level = juce::MathConstants<float>::sqrt2 * controller.getProcessor().getMeters().inputRms.load (std::memory_order_relaxed);
    heldPeak = juce::jmax (level, heldPeak * std::pow (1.0f - peakFallPerSecond, dt));
    meters.tick (dt);

    juce::String caption;
    if (heldPeak > 1.0e-3f)
    {
        const auto dbu = juce::roundToInt (PanelController::circuitLevelDbu (heldPeak, controller.getProcessor().getState().getRawParameterValue (params::drive)->load()));
        caption = "about " + juce::String (dbu > 0 ? "+" : "") + juce::String (dbu) + " dBu in the circuit";
    }
    if (caption != shownCaption)
    {
        shownCaption = caption;
        findSlider (params::drive)->repaint();
    }
}

void StudioPanel::paint (juce::Graphics& g)
{
    using namespace studio;
    const auto& sp = Theme::studio();
    g.fillAll (sp.background);

    drawCard (g, modelCard(), "MODEL", *fonts);
    drawCard (g, graphCard(), "CURVE", *fonts);
    drawCard (g, outputCard(), "LEVEL", *fonts);

    const auto active = graph.getActiveSlot();
    for (int s = 0; s < numSlots; ++s)
    {
        const auto slot = static_cast<Slot> (s);
        const auto card = slotCard (slot);
        {
            // The card stays; its title dims with the controls on it.
            drawCard (g, card, {}, *fonts);
            const auto missing = slotface::isMissing (shown.model, shown.alt, slot);
            g.setFont (drawing::tracked (fonts->legend (titleSize), titleTracking));
            g.setColour (sp.title.withMultipliedAlpha (missing ? 0.5f : 1.0f));
            g.drawText (slotface::slotName (slot), card.reduced (cardPad, 0.0f).withHeight (cardTitleHeight), juce::Justification::centredLeft, false);
        }
        if (active == slot)
        {
            g.setColour (sp.accent.withAlpha (0.7f));
            g.drawRoundedRectangle (card.reduced (0.5f), cardCorner, 1.2f);
        }
    }

    g.setFont (drawing::tracked (fonts->legend (labelSize), labelTracking));
    const auto& a = info (shown.model).alt;
    g.setColour (sp.textDim.withMultipliedAlpha (a.active ? 1.0f : 0.5f));
    g.drawText (a.active ? a.legend : "ALT", switchRow (0), juce::Justification::centredLeft, false);
    g.setColour (sp.textDim);
    g.drawText ("EQ IN", switchRow (1), juce::Justification::centredLeft, false);
    g.drawText ("AUTO GAIN", autoGainRow(), juce::Justification::centredLeft, false);
    g.drawText ("EQ WORKS ON", switchRow (2).translated (0.0f, -6.0f), juce::Justification::centredLeft, false);
}

} // namespace viridian::ui
