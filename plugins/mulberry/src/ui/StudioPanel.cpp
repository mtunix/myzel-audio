#include "ui/StudioPanel.h"

#include "common/plugin/TypedNumber.h"
#include "common/ui/LockBadge.h"
#include "dsp/NoteValues.h"
#include "plugin/PluginProcessor.h"
#include "ui/EchoMap.h"
#include "ui/Texts.h"

namespace mulberry::ui
{

namespace
{
    constexpr int machineRadioGroup = 1101, modeRadioGroup = 1102;

    std::function<float (const juce::String&)> millisecondsFromText (juce::RangedAudioParameter& p)
    {
        return [&p] (const juce::String& text)
        {
            const auto t = myzel::plugin::plainNumber (text).trim().toLowerCase();
            if (! t.containsAnyOf ("0123456789"))
                return -1.0f;
            const auto value = t.getFloatValue();
            return p.convertTo0to1 ((t.endsWith ("s") && ! t.endsWith ("ms")) ? value * 1000.0f : value);
        };
    }

    float noteFromText (const juce::String& text)
    {
        const auto index = PanelController::noteIndexFromText (text);
        return index < 0 ? -1.0f : (float) index / (float) (notes::count - 1);
    }

    int noteIndex (float v01) { return juce::roundToInt (v01 * (float) (notes::count - 1)); }
}

//==============================================================================
StudioEcho::StudioEcho()
{
    setTitle ("Echo graph");
    setTip (*this, tips::echoMap ("Echo graph"));
}

void StudioEcho::setShape (const EchoShape& s)
{
    if (hasShape && s == shape)
        return;
    hasShape = true;
    shape = s;
    span = chooseSpan (shape);
    events = echoEvents (shape, span);
    repaint();
}

juce::Rectangle<float> StudioEcho::lane (int index) const
{
    auto a = getLocalBounds().toFloat().withTrimmedBottom (16.0f).withTrimmedLeft (18.0f);
    const auto h = (a.getHeight() - 8.0f) * 0.5f;
    return index == 0 ? a.withHeight (h) : a.withTrimmedTop (h + 8.0f);
}

float StudioEcho::xFor (float ms) const
{
    const auto a = lane (0);
    return a.getX() + a.getWidth() * std::clamp (ms / span, 0.0f, 1.0f);
}

juce::Rectangle<float> StudioEcho::stepArea (int k) const
{
    const auto n = std::clamp (shape.plan.steps, 1, dsp::maxPatternSteps);
    if (shape.plan.mode != Mode::pattern || k < 0 || k >= n)
        return {};
    const auto stepLength = 1.0f / (float) n;
    const auto t = ((float) (k + 1) * stepLength + ((k % 2 == 1) ? shape.plan.groove * stepLength : 0.0f)) * shape.timeMs[0] + shape.plan.feelMs;
    const auto top = lane (0).getY(), bottom = lane (1).getBottom();
    return { xFor (t) - 6.0f, top, 12.0f, bottom - top };
}

void StudioEcho::paint (juce::Graphics& g)
{
    const auto& sp = Theme::studio();
    const auto& ex = Theme::studioExtras();
    g.setColour (sp.inset);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);

    const auto font = drawing::tracked (fonts->label (studio::smallSize), 0.02f);
    g.setFont (font);
    for (int l = 0; l < 2; ++l)
    {
        const auto a = lane (l);
        g.setColour (sp.grid);
        for (float db = -12.0f; db > -48.0f; db -= 12.0f)
            g.drawHorizontalLine (juce::roundToInt (a.getBottom() - a.getHeight() * (db + 48.0f) / 48.0f), a.getX(), a.getRight());
        g.drawHorizontalLine (juce::roundToInt (a.getBottom()), a.getX(), a.getRight());
        g.setColour (sp.gridText);
        g.drawText (l == 0 ? "L" : "R", juce::Rectangle<float> (16.0f, 14.0f).withPosition (2.0f, a.getY() + 2.0f), juce::Justification::centred, false);
    }

    // Time axis: beats when synced, else round milliseconds.
    const auto top = lane (0).getY(), bottom = lane (1).getBottom();
    auto tick = [&] (float ms, const juce::String& text)
    {
        const auto x = xFor (ms);
        g.setColour (sp.grid);
        g.drawVerticalLine (juce::roundToInt (x), top, bottom);
        if (text.isNotEmpty())
        {
            g.setColour (sp.gridText);
            g.drawText (text, juce::Rectangle<float> (60.0f, 14.0f).withCentre ({ x, bottom + 8.0f }).constrainedWithin (getLocalBounds().toFloat()),
                        juce::Justification::centred, false);
        }
    };
    if (shape.synced && shape.bpm > 0.0)
    {
        const auto beat = (float) (60000.0 / shape.bpm);
        const auto beats = (int) std::round (span / beat);
        for (int b = 0; b <= beats; ++b)
            tick ((float) b * beat, (beats <= 8 || b % 4 == 0) ? juce::String (b) : juce::String());
    }
    else
    {
        const auto step = span > 6000.0f ? 1000.0f : span > 2500.0f ? 500.0f : span > 1000.0f ? 250.0f : 100.0f;
        for (float t = 0.0f; t <= span + 0.5f; t += step)
            tick (t, params::formatMs (t));
    }

    // Clean's Reverse: each reversed share swells from the forward echo to its level one window later.
    for (int l = 0; l < 2; ++l)
    {
        const auto a = lane (l);
        juce::Graphics::ScopedSaveState clip (g);
        juce::Path plot;
        plot.addRectangle (a.withTrimmedTop (-2.0f));
        g.reduceClipRegion (plot);

        for (const auto& e : events)
        {
            const auto level = l == 0 ? e.reversedLeft : e.reversedRight;
            if (level < 0.004f)
                continue;
            const auto db = juce::Decibels::gainToDecibels (level, -120.0f);
            const auto h = a.getHeight() * std::clamp ((db + 48.0f) / 48.0f, 0.0f, 1.0f);
            // Unclamped: a window past the span runs off the graph's edge at its own slope.
            const auto x1 = a.getX() + a.getWidth() * (e.timeMs + e.windowMs) / span;
            drawReversedSwell (g, xFor (e.timeMs), x1, a.getBottom(), h, l == 0 ? ex.lineLeft : ex.lineRight);
        }
    }

    for (const auto& e : events)
        for (int l = 0; l < 2; ++l)
        {
            const auto level = l == 0 ? e.left : e.right;
            if (level < 0.004f)
                continue;
            const auto a = lane (l);
            const auto db = juce::Decibels::gainToDecibels (level, -120.0f);
            const auto h = a.getHeight() * std::clamp ((db + 48.0f) / 48.0f, 0.0f, 1.0f);
            g.setColour (l == 0 ? ex.lineLeft : ex.lineRight);
            g.fillRect (juce::Rectangle<float> (2.0f, h).withPosition (xFor (e.timeMs) - 1.0f, a.getBottom() - h));
        }

    if (shape.plan.mode == Mode::pattern)
        for (int k = 0; k < std::clamp (shape.plan.steps, 1, dsp::maxPatternSteps); ++k)
        {
            const auto area = stepArea (k);
            const auto level = std::clamp (shape.plan.stepLevels[(size_t) k], 0.0f, 1.0f);
            g.setColour (ex.step);
            g.fillRoundedRectangle (area.withTop (area.getBottom() - area.getHeight() * level).reduced (2.0f, 0.0f), 2.0f);
        }

    if (shape.bypassed || shape.hold)
    {
        const auto text = shape.bypassed ? juce::String::fromUTF8 ("BYPASSED \xc2\xb7 DRY ONLY") : juce::String ("HOLD");
        const auto colour = shape.bypassed ? sp.caution : sp.accent;
        const auto f = drawing::tracked (fonts->legend (studio::titleSize), studio::titleTracking);
        const auto w = juce::GlyphArrangement::getStringWidth (f, text) + 20.0f;
        const auto box = juce::Rectangle<float> (w, 22.0f).withCentre (getLocalBounds().toFloat().getCentre());
        g.setColour (sp.inset.withAlpha (0.9f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (colour);
        g.drawRoundedRectangle (box, 4.0f, 1.2f);
        g.setFont (f);
        g.drawText (text, box, juce::Justification::centred, false);
    }
}

void StudioEcho::endDrag()
{
    if (dragging >= 0 && onStepGestureEnd != nullptr)
        onStepGestureEnd (dragging);
    dragging = -1;
    press.release();
}

void StudioEcho::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    endDrag();

    // A right-click is the manual's entry (TipManual): it edits no step.
    if (e.mods.isRightButtonDown())
        return;

    for (int k = 0; k < dsp::maxPatternSteps; ++k)
        if (stepArea (k).expanded (3.0f, 0.0f).contains (e.position))
        {
            dragging = k;
            press.take (e);
            if (onStepGestureStart != nullptr)
                onStepGestureStart (k);
            mouseDrag (e);
            return;
        }
}

void StudioEcho::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0 || ! press.owns (e) || onStepLevel == nullptr)
        return;
    const auto a = stepArea (dragging);
    onStepLevel (dragging, std::clamp ((a.getBottom() - e.position.y) / a.getHeight(), 0.0f, 1.0f));
}

void StudioEcho::mouseUp (const juce::MouseEvent& e)
{
    if (press.owns (e))
        endDrag();
}

//==============================================================================
StudioPanel::StudioPanel (PanelController& c)
    : controller (c),
      processor (c.getProcessor()),
      meters ({ { "IN",  [&m = processor.getMeters()] { return m.inputRms.load (std::memory_order_relaxed); },
                         [&m = processor.getMeters()] { return m.inputPeak.exchange (0.0f, std::memory_order_relaxed); } },
                { "WET", [&m = processor.getMeters()] { return m.wetRms.load (std::memory_order_relaxed); },
                         [&m = processor.getMeters()] { return m.wetPeak.exchange (0.0f, std::memory_order_relaxed); } },
                { "OUT", [&m = processor.getMeters()] { return m.outputRms.load (std::memory_order_relaxed); },
                         [&m = processor.getMeters()] { return m.outputPeak.exchange (0.0f, std::memory_order_relaxed); } } },
              StudioMeters::Reduction { "DUCK", [&m = processor.getMeters()] { return m.duckGain.load (std::memory_order_relaxed); } },
              tips::meters())
{
    setOpaque (true);
    setSize (metrics::baseWidth, metrics::baseHeight);
    setWantsKeyboardFocus (false);

    buildControls();
    graph.setBounds (studio::graph().toNearestInt());
    addAndMakeVisible (graph);
    meters.setBounds (studio::meters().toNearestInt());
    addAndMakeVisible (meters);

    const auto labelFont = drawing::tracked (fonts->legend (studio::labelSize), studio::labelTracking);
    const auto row = studio::outputRow (0);
    const auto glyph = juce::Point<int> (juce::roundToInt (row.getX() + juce::GlyphArrangement::getStringWidth (labelFont, "MIX") + 10.0f), juce::roundToInt (row.getY() + 8.5f));
    // Its hit area is the empty stretch of Mix's name line and the gap above the row.
    auto* mix = findSlider (params::mix);
    const auto gap = mix->getNameLineGap();
    mixLock = MixLockPlacement { glyph, { gap.getX(), gap.getBottom() - LockBadge::hitSize, LockBadge::hitSize, LockBadge::hitSize }, mix };

    updateMeanings();
    graph.setShape (controller.currentShape());
}

StudioPanel::~StudioPanel()
{
    graph.endDrag();
}

StudioSlider& StudioPanel::addSlider (const char* id, const juce::String& label, juce::Rectangle<float> bounds, const Tip& tip)
{
    auto slider = std::make_unique<StudioSlider> (controller.parameter (id), &controller.getUndoManager(), label);
    slider->setBounds (bounds.toNearestInt());
    setTip (*slider, tip);
    addAndMakeVisible (*slider);
    sliders.push_back (std::move (slider));
    return *sliders.back();
}

void StudioPanel::addToggle (StudioToggle& toggle, const char* id, juce::Rectangle<float> bounds, const Tip& tip)
{
    toggle.setBounds (bounds.toNearestInt());
    toggle.setClickingTogglesState (true);
    setTip (toggle, tip);
    addAndMakeVisible (toggle);
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (controller.parameter (id), toggle, &controller.getUndoManager()));
}

void StudioPanel::buildControls()
{
    using namespace studio;
    auto* um = &controller.getUndoManager();

    // The controller sets the machine, since a row also sets A and B to the machine's defaults.
    for (int slot = 0; slot < numMachines; ++slot)
    {
        const auto m = machineOrder[(size_t) slot];
        const auto i = (int) m;
        auto row = std::make_unique<SelectorRow> (slot, info (m).name, info (m).tagline);
        row->setBounds (machineRow (slot).toNearestInt());
        setTip (*row, PanelController::machineTip (m));
        row->setRadioGroupId (machineRadioGroup, juce::dontSendNotification);
        row->setClickingTogglesState (false);
        row->onClick = [this, m] { controller.setMachine (m); };
        row->onStep = [this, slot] (int delta)
        {
            const auto next = machineOrder[(size_t) juce::jlimit (0, numMachines - 1, slot + delta)];
            controller.setMachine (next);
            machineRows[(size_t) next]->grabKeyboardFocus();
        };
        addAndMakeVisible (*row);
        machineRows[(size_t) i] = std::move (row);
    }
    machineAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::machine), [this] (float v)
    {
        for (int i = 0; i < numMachines; ++i)
            machineRows[(size_t) i]->setToggleState (i == juce::roundToInt (v), juce::dontSendNotification);
    }, nullptr);
    machineAttachment->sendInitialUpdate();

    const std::array<std::pair<const char*, const char*>, numModes> modes { { { "Single", "Each side itself" }, { "Dual", "Two times" },
                                                                             { "Ping-Pong", "Left, right, left" }, { "Pattern", "Up to 16 steps" } } };
    for (int i = 0; i < numModes; ++i)
    {
        auto row = std::make_unique<SelectorRow> (i, modes[(size_t) i].first, modes[(size_t) i].second);
        row->setBounds (modeRow (i).toNearestInt());
        setTip (*row, PanelController::modeTip (static_cast<Mode> (i)));
        row->setRadioGroupId (modeRadioGroup, juce::dontSendNotification);
        row->setClickingTogglesState (false);
        row->onClick = [this, i] { modeAttachment->setValueAsCompleteGesture ((float) i); };
        row->onStep = [this, i] (int delta)
        {
            const auto next = juce::jlimit (0, numModes - 1, i + delta);
            modeAttachment->setValueAsCompleteGesture ((float) next);
            modeRows[(size_t) next]->grabKeyboardFocus();
        };
        addAndMakeVisible (*row);
        modeRows[(size_t) i] = std::move (row);
    }
    modeAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::mode), [this] (float v)
    {
        for (int i = 0; i < numModes; ++i)
            modeRows[(size_t) i]->setToggleState (i == juce::roundToInt (v), juce::dontSendNotification);
    }, um);
    modeAttachment->sendInitialUpdate();

    // Time and Param A / B describe what they do in the shown mode and machine (updateMeanings).
    timeSlider = &addSlider (params::time, "TIME", timeHero(), {});
    timeSlider->setLook (StudioSlider::Look::hero);
    rightSlider = &addSlider (params::timeRight, "RIGHT", rightTimeHero(), PanelController::modeAmountTip (Mode::dual));
    rightSlider->setLook (StudioSlider::Look::hero);

    // Sync: the controller sets it, since turning it off also keeps the echo time.
    syncKey.setBounds (syncChip().toNearestInt());
    syncKey.setClickingTogglesState (true);
    setTip (syncKey, tips::sync());
    addAndMakeVisible (syncKey);
    syncAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::sync), [this] (float v)
    {
        syncKey.setToggleState (v >= 0.5f, juce::dontSendNotification);
    }, nullptr);
    syncAttachment->sendInitialUpdate();
    syncKey.onClick = [this]
    {
        controller.setSynced (syncKey.getToggleState());
        syncKey.setToggleState (controller.flag (params::sync), juce::dontSendNotification);
    };
    tapKey.setBounds (tapChip().toNearestInt());
    tapKey.setClickingTogglesState (false);
    setTip (tapKey, tips::tap());
    tapKey.onClick = [this] { controller.tap (juce::Time::getMillisecondCounterHiRes() * 0.001); };
    addAndMakeVisible (tapKey);

    // Clear: lit while it is on; a keyboard click is a press and release.
    clearKey.setBounds (clearChip().toNearestInt());
    clearKey.setClickingTogglesState (false);
    clearKey.setMomentary (true);
    clearKey.setTitle ("Clear");
    setTip (clearKey, tips::clear());
    addAndMakeVisible (clearKey);
    clearAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::clear), [this] (float v)
    {
        clearKey.setToggleState (v >= 0.5f, juce::dontSendNotification);
    }, nullptr);
    clearAttachment->sendInitialUpdate();
    clearKey.onClick = [this]
    {
        if (! clearKey.takeMomentaryClick())
            controller.clearEchoes();
    };
    clearKey.onPress = [this] (bool down) { controller.pressClear (down); };

    holdKey.setBounds (holdBlock().toNearestInt());
    holdKey.setClickingTogglesState (false);
    holdKey.setTitle ("Hold");
    addAndMakeVisible (holdKey);
    holdAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::hold), [this] (float v)
    {
        holdKey.setToggleState (v >= 0.5f, juce::dontSendNotification);
    }, nullptr);
    holdAttachment->sendInitialUpdate();
    holdKey.onClick = [this]
    {
        if (holdKey.takeMomentaryClick())
            return;
        holdAttachment->setValueAsCompleteGesture (holdKey.getToggleState() ? 0.0f : 1.0f);
    };
    holdKey.onPress = [this] (bool down)
    {
        if (down) { holdAttachment->beginGesture(); holdAttachment->setValueAsPartOfGesture (1.0f); }
        else      { holdAttachment->setValueAsPartOfGesture (0.0f); holdAttachment->endGesture(); }
    };

    addSlider (params::feedback, "FEEDBACK", paramRow (0, 0), tips::feedback());
    addSlider (params::drive, "DRIVE", paramRow (0, 1), tips::driveStudio());
    addSlider (params::wobble, "WOBBLE", paramRow (0, 2), tips::wobble());
    addSlider (params::wobbleRate, "RATE", paramRow (0, 3), tips::wobbleRate()).setBipolar (true);
    addSlider (params::wobbleShape, "SHAPE", paramRow (0, 4), tips::wobbleShape()).setBipolar (true);

    paramASlider = &addSlider (params::paramA, "A", paramRow (1, 0), {});
    paramBSlider = &addSlider (params::paramB, "B", paramRow (1, 1), {});
    // Double-click and Delete return A and B to the machine's starting point, where its row sets them.
    paramASlider->setResetValue ([this] { return controller.startingValueNow (false); });
    paramBSlider->setResetValue ([this] { return controller.startingValueNow (true); });
    addSlider (params::diffuse, "DIFFUSE", paramRow (1, 2), tips::diffuse());
    addSlider (params::lowCut, "LOW CUT", paramRow (1, 3), tips::lowCut());
    addSlider (params::highCut, "HIGH CUT", paramRow (1, 4), tips::highCut()).setFillFromRight (true);

    addSlider (params::width, "WIDTH", paramRow (2, 0), PanelController::modeAmountTip (Mode::single));
    addSlider (params::crossFeed, "CROSS-FEED", paramRow (2, 1), tips::crossFeed());
    addSlider (params::panRule, "PAN", paramRow (2, 2), tips::stepPan()).setSteps (numPanRules);
    addSlider (params::steps, "STEPS", paramRow (2, 3), PanelController::modeAmountTip (Mode::pattern)).setSteps (params::maxSteps);

    addSlider (params::groove, "GROOVE", paramRow (3, 0), tips::groove());
    addSlider (params::feel, "FEEL", paramRow (3, 1), tips::feel()).setBipolar (true);
    addSlider (params::noise, "NOISE", paramRow (3, 2), tips::noise());
    // Its value and tip name the circuit in use, so they follow the machine (updateMeanings).
    circuitSlider = &addSlider (params::driveCircuit, "CIRCUIT", paramRow (3, 3), {});
    circuitSlider->setSteps (dsp::drive::numCircuits + 1);
    circuitSlider->setValueToText ([this] (float v01)
    {
        return PanelController::circuitText (shown.machine, juce::roundToInt (v01 * (float) dsp::drive::numCircuits));
    });
    circuitSlider->setAccessibleValueText ([this] (float v01)
    {
        const auto text = circuitSlider->getValueText();
        return juce::roundToInt (v01 * (float) dsp::drive::numCircuits) == 0 ? text + " (by machine)" : text;
    });
    circuitSlider->setTextToValue ([this] (const juce::String& t)
    {
        // The field opens on the printed circuit: committing that unchanged keeps By machine.
        if (controller.circuitByMachine() && t.trim().equalsIgnoreCase (circuitSlider->getValueText()))
            return 0.0f;
        const auto choice = params::driveCircuitFromText (t);
        return choice < 0 ? -1.0f : (float) choice / (float) dsp::drive::numCircuits;
    });
    addSlider (params::bpm, "TEMPO", paramRow (3, 4), tips::bpm());

    addSlider (params::duckAmount, "AMOUNT", paramRow (4, 0), tips::duckAmount());
    addSlider (params::duckThreshold, "THRESH", paramRow (4, 1), tips::duckThreshold());
    addSlider (params::duckRelease, "RELEASE", paramRow (4, 2), tips::duckRelease())
        .setTextToValue (millisecondsFromText (controller.parameter (params::duckRelease)));
    addToggle (duckKey, params::duck, titleChip (paramCard (4), 44.0f), tips::duck());

    addSlider (params::mix, "MIX", outputRow (0), tips::mix());
    addSlider (params::output, "OUTPUT", outputRow (1), tips::output()).setBipolar (true);
    addToggle (wetKey, params::wetOnly, wetButton(), tips::wet());

    addToggle (trailsKey, params::trails, trailsSwitch(), tips::trails());
    for (auto* k : { &latchKey, &momentaryKey })
    {
        addAndMakeVisible (*k);
        k->setClickingTogglesState (false);
    }
    latchKey.setBounds (holdModeLatch().toNearestInt());
    momentaryKey.setBounds (holdModeMomentary().toNearestInt());
    setTip (latchKey, tips::latch());
    setTip (momentaryKey, tips::momentary());
    holdModeAttachment = std::make_unique<juce::ParameterAttachment> (controller.parameter (params::holdMode), [this] (float v)
    {
        latchKey.setToggleState (v < 0.5f, juce::dontSendNotification);
        momentaryKey.setToggleState (v >= 0.5f, juce::dontSendNotification);
    }, um);
    holdModeAttachment->sendInitialUpdate();
    latchKey.onClick = [this] { holdModeAttachment->setValueAsCompleteGesture (0.0f); };
    momentaryKey.onClick = [this] { holdModeAttachment->setValueAsCompleteGesture (1.0f); };

    for (int k = 0; k < params::maxSteps; ++k)
        stepAttachments[(size_t) k] = std::make_unique<juce::ParameterAttachment> (
            controller.parameter (params::stepId (k).toRawUTF8()), [] (float) {}, um);
    graph.onStepGestureStart = [this] (int k) { stepAttachments[(size_t) k]->beginGesture(); };
    graph.onStepLevel = [this] (int k, float level) { stepAttachments[(size_t) k]->setValueAsPartOfGesture (level * 100.0f); };
    graph.onStepGestureEnd = [this] (int k) { stepAttachments[(size_t) k]->endGesture(); };
}

StudioSlider* StudioPanel::findSlider (const juce::String& parameterId) const
{
    for (const auto& s : sliders)
        if (s->getParameter().getParameterID() == parameterId)
            return s.get();
    return nullptr;
}

void StudioPanel::updateMeanings()
{
    const auto m = controller.readMeanings();
    if (meaningsShown && m == shown)
        return;
    const auto first = ! meaningsShown;
    const auto previous = shown;
    shown = m;
    meaningsShown = true;

    if (first || m.synced != previous.synced)
    {
        timeSlider->rebind (controller.parameter (PanelController::timeParameterId (m)));
        rightSlider->rebind (controller.parameter (m.synced ? params::noteRight : params::timeRight));
        for (auto* s : { timeSlider, rightSlider })
        {
            if (m.synced)
            {
                s->setSteps (notes::count);
                s->setValueToText ([] (float v01) { return PanelController::noteName (noteIndex (v01)); });
                s->setTextToValue (noteFromText);
                s->setCaption ([this, s] { return "= " + controller.noteLengthText (noteIndex (s->getNormalisedValue())); });
            }
            else
            {
                s->setSteps (0);
                s->setValueToText (nullptr);
                s->setTextToValue (millisecondsFromText (s->getParameter()));
                s->setCaption (nullptr);
            }
        }
    }

    rightSlider->setDimmed (m.mode != Mode::dual);
    if (first || m.mode != previous.mode)
        setTip (*timeSlider, tips::studioTyping (PanelController::timeTip (m.mode)));

    if (first || m.machine != previous.machine)
    {
        paramASlider->setLabel (PanelController::characterLegend (m.machine, false));
        paramBSlider->setLabel (PanelController::characterLegend (m.machine, true));
        setTip (*paramASlider, PanelController::characterTip (m.machine, false));
        setTip (*paramBSlider, PanelController::characterTip (m.machine, true));
        paramASlider->setBadge ("A");
        paramBSlider->setBadge ("B");
        paramASlider->setSteps (PanelController::characterSteps (m.machine, false));
        paramBSlider->setSteps (PanelController::characterSteps (m.machine, true));
        paramASlider->setValueToText ([this] (float v01) { return controller.characterText (shown, false, v01); });
        paramBSlider->setValueToText ([this] (float v01) { return controller.characterText (shown, true, v01); });
        paramASlider->setTextToValue ([this] (const juce::String& t)
        {
            const auto pct = params::characterPercentFromText (shown.machine, false, t);
            return pct < 0.0f ? -1.0f : pct / 100.0f;
        });
        paramBSlider->setTextToValue ([this] (const juce::String& t)
        {
            const auto pct = params::characterPercentFromText (shown.machine, true, t);
            return pct < 0.0f ? -1.0f : pct / 100.0f;
        });
        repaint (studio::paramCard (1).toNearestInt());
        setTip (*circuitSlider, PanelController::circuitTip (m.machine));
        circuitSlider->repaint();
    }

    if (first || m.holdMode != previous.holdMode)
    {
        const auto momentary = m.holdMode == HoldMode::momentary;
        holdKey.setMomentary (momentary);
        setTip (holdKey, momentary ? tips::holdMomentary() : tips::hold());
    }
}

void StudioPanel::animateFrame (float dt)
{
    updateMeanings();
    circuitSlider->setDimmed (controller.circuitIdle());
    circuitSlider->setValueDimmed (controller.circuitByMachine());
    graph.setShape (controller.currentShape());
    meters.tick (dt);

    if (++frame % 6 == 0)
    {
        const auto hostTempo = controller.hostHasTempo();
        if (auto* bpm = findSlider (params::bpm))
        {
            bpm->setDimmed (hostTempo);
            bpm->setEnabled (! hostTempo);
        }
        meters.setReductionEnabled (controller.flag (params::duck));
        meters.setChannelMuted (1, controller.flag (params::bypass));
        for (auto* id : { params::duckAmount, params::duckThreshold, params::duckRelease })
            if (auto* s = findSlider (id))
                s->setDimmed (! controller.flag (params::duck));
        if (auto* s = findSlider (params::crossFeed))
            s->setDimmed (shown.mode != Mode::dual);
        for (auto* id : { params::panRule, params::steps })
            if (auto* s = findSlider (id))
                s->setDimmed (shown.mode != Mode::pattern);
    }
}

void StudioPanel::paint (juce::Graphics& g)
{
    using namespace studio;
    const auto& sp = Theme::studio();
    g.fillAll (sp.background);

    drawCard (g, machineCard(), "MACHINE", *fonts);
    drawCard (g, modeCard(), "MODE", *fonts);
    drawCard (g, echoCard(), {}, *fonts);
    drawCard (g, outputCard(), "OUTPUT", *fonts);
    const std::array<const char*, numParamCards> titles { "LOOP", "MACHINE", "STEREO", "TIME", "DUCK" };
    for (int i = 0; i < numParamCards; ++i)
        drawCard (g, paramCard (i), titles[(size_t) i], *fonts);

    const auto labelFont = drawing::tracked (fonts->legend (labelSize), labelTracking);
    g.setFont (labelFont);
    g.setColour (sp.textDim);
    g.drawText ("TRAILS", behaviourLabel (0), juce::Justification::centredLeft, false);
    g.drawText ("HOLD", behaviourLabel (1), juce::Justification::centredLeft, false);

    // The machine's name, right-aligned in its card's title.
    g.setColour (sp.accent);
    g.setFont (drawing::tracked (fonts->legend (titleSize), titleTracking));
    g.drawText (juce::String (info (shown.machine).name).toUpperCase(),
                paramCard (1).withHeight (cardTitleHeight).reduced (8.0f, 0.0f), juce::Justification::centredRight, false);
}

} // namespace mulberry::ui
