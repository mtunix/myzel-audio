#include "ui/BasaltEditor.h"

#include "plugin/PluginProcessor.h"

namespace basalt
{

using namespace ui;

BasaltEditor::BasaltEditor (BasaltProcessor& p)
    : EditorShell (p, { minWidth, minHeight, maxWidth, maxHeight, defaultWidth, defaultHeight, windowSizes }),
      processor (p),
      controller (std::make_unique<BasaltController> (p)),
      model (p.getChain().feed()),
      header (*controller, params::bypass),
      toolbar (*controller),
      levels (*controller, model, p.getLearn()),
      timeline (*controller, model),
      curve (*controller, model),
      keyEq (*controller, p.getChain().feed()),
      meters (model),
      advanced (*controller),
      controlBar (*controller),
      statusLine (*controller),
      presetMenus (*this, header, *controller, dialog,
                   { "Name your preset. It is stored as a file in your user preset folder; the latency stays with the session.", true }),
      vblank (this, [this] (double t) { animateFrame (t); })
{
    setTitle ("Basalt");
    header.setLatencyText ([this] { return controller->latencyText(); });

    auto order = 1;
    for (auto* c : std::initializer_list<juce::Component*> { &header, &toolbar, &levels, &timeline, &curve, &keyEq, &meters, &advanced, &controlBar, &statusLine })
    {
        addChildComponent (c);
        c->setExplicitFocusOrder (order++);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &header, &toolbar, &timeline, &meters, &controlBar, &statusLine })
        c->setVisible (true);
    addChildComponent (dialog);

    header.onLatencyMenu = [this] { showMenu (header.getLatency(), latencyMenu(), [this] (int r) { performSettingsItem (r); }); };
    toolbar.onZoomMenu = [this] { showMenu (toolbar.getZoom(), zoomMenu(), [this] (int r) { performZoomItem (r); }); };
    toolbar.onFreeze = [this] { model.setFrozen (! model.isFrozen()); };

    controller->onEndBursts = [this]
    {
        for (auto* v : controlBar.valueControls())
            v->endBurst();
        for (auto* v : advanced.valueControls())
            v->endBurst();
        for (auto* v : keyEq.fields())
            v->endBurst();
    };
    controller->addListener (this);
    followSession (processor.getState().state);
    restoreWindowSize();

    shownLearn = processor.getLearn().state();
    animateFrame (0.0);
}

BasaltEditor::~BasaltEditor()
{
    closing();
    controller->removeListener (this);
}

//==============================================================================
void BasaltEditor::computeLayout()
{
    const auto w = getWidth(), h = getHeight();
    Layout l;
    l.compact = h < compactHeight;
    controlBar.setCompact (l.compact);
    advanced.setCompact (l.compact);

    auto area = getLocalBounds();
    l.header = area.removeFromTop (l.compact ? 40 : 44);
    l.status = area.removeFromBottom (l.compact ? 26 : 28);
    l.controlBar = area.removeFromBottom (controlBar.preferredHeight());
    if (controller->isAdvancedOpen())
        l.advanced = area.removeFromBottom (advanced.preferredHeight (w));

    // The levels and the meters take in the toolbar's row for their own titles.
    if (controller->isLevelsShown())
        l.levels = area.removeFromLeft (LevelPanel::width);
    l.meters = area.removeFromRight (MeterStrip::width);
    l.toolbar = area.removeFromTop (l.compact ? 32 : 34);

    // Square while there is room; the timeline keeps at least three fifths.
    const auto curveWidth = std::max (minCurve, std::min (area.getHeight(), juce::roundToInt ((float) area.getWidth() * 0.4f)));
    l.curve = area.removeFromRight (curveWidth);
    l.timeline = area.withTrimmedRight (1);
    layout = l;
}

void BasaltEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;
    computeLayout();

    levels.setTitleHeight (layout.toolbar.getHeight());
    meters.setTitleHeight (layout.toolbar.getHeight());
    toolbar.setCurveLeft (layout.curve.getX() - layout.toolbar.getX());

    header.setBounds (layout.header);
    toolbar.setBounds (layout.toolbar);
    toolbar.resized();                      // the curve may move under an unchanged toolbar
    timeline.setBounds (layout.timeline);
    curve.setBounds (layout.curve);
    keyEq.setBounds (layout.curve);
    meters.setBounds (layout.meters);
    controlBar.setBounds (layout.controlBar);
    controlBar.resized();
    statusLine.setBounds (layout.status);
    levels.setBounds (layout.levels);
    advanced.setBounds (layout.advanced);

    curve.setVisible (! controller->isKeyEqShown());
    keyEq.setVisible (controller->isKeyEqShown());
    levels.setVisible (controller->isLevelsShown());
    advanced.setVisible (controller->isAdvancedOpen());

    dialog.setBounds (getLocalBounds());
    dialog.toFront (false);
    repaint();
}

void BasaltEditor::paint (juce::Graphics& g)
{
    // The line between the timeline and the curve.
    g.fillAll (theme::current().line);
}

//==============================================================================
void BasaltEditor::animateFrame (double timeSeconds)
{
    const auto dt = frameStep (timeSeconds);
    controller->tick ((float) dt);
    followLearn();
    model.update (dt, controller->bypassed());

    header.update();
    toolbar.setFrozen (model.isFrozen());
    toolbar.update();
    if (levels.isVisible())
        levels.update (dt);
    timeline.update();
    if (curve.isVisible())
        curve.update (dt);
    if (keyEq.isVisible())
        keyEq.update (dt);
    meters.update (dt, controller->bypassed(), controller->lifts());
    controlBar.update();
    if (advanced.isVisible())
        advanced.update();
    statusLine.update();
}

void BasaltEditor::followLearn()
{
    auto& learner = processor.getLearn();
    const auto state = learner.state();

    // Said once each time the audio stops: the button alone would read Listening for ever.
    if (const auto waits = learner.isWaitingForAudio(); std::exchange (learnWaits, waits) != waits && waits)
        controller->flash ("Learn", "No audio comes in: start playback, or press Learn again to stop");

    if (state == shownLearn)
        return;
    shownLearn = state;

    const auto lifts = controller->lifts();
    const auto target = juce::String (learner.targetDb(), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " dB";
    switch (state)
    {
        case LearnState::learned:
            controller->flash ("Learn", "Threshold set to " + controller->text (params::threshold) + " for " + juce::String (learner.result().reductionDb, 1)
                                            + (lifts ? " dB of lift on the quiet half" : " dB on the loud half"));
            break;
        case LearnState::tooQuiet:
            controller->flash ("Learn", "Too little signal to learn from: Threshold stays");
            break;
        case LearnState::outOfReach:
            controller->flash ("Learn", "No Threshold reaches " + target + " with these settings: Threshold stays");
            break;
        case LearnState::tooMuch:
            controller->flash ("Learn", "Even at the " + juce::String (lifts ? "lowest" : "highest") + " Threshold this gets " + juce::String (learner.result().reductionDb, 1)
                                            + " dB, over " + target + ": Threshold stays");
            break;
        case LearnState::idle:
        case LearnState::listening:
        case LearnState::solving:
            break;
    }
}

//==============================================================================
void BasaltEditor::helpShown (const juce::Component* source, const HelpText& help, bool fromFocus)
{
    if (fromFocus)
        controller->setFocusHelp (source, help);
    else
        controller->setHover (source, help);
    statusLine.update();
}

void BasaltEditor::helpHidden (const juce::Component* source, bool fromFocus)
{
    if (fromFocus)
        controller->clearFocusHelp (source);
    else
        controller->clearHover (source);
    statusLine.update();
}

void BasaltEditor::sessionRestored()
{
    // The host restored a session while the editor is open: its UI state comes with it.
    dialog.close();
    resized();
    animateFrame (lastFrameTime());
}

bool BasaltEditor::dismiss()
{
    if (! dialog.isOpen())
        return false;
    dialog.close();
    return true;
}

//==============================================================================
juce::PopupMenu BasaltEditor::latencyMenu() const
{
    juce::PopupMenu m;
    const auto live = controller->latency() == LatencyMode::live;
    m.addItem (latencyItem, "Normal (" + BasaltController::latencyMs (processor.getSampleRate()) + ")", true, ! live);
    m.addItem (latencyItem + 1, "Live (0 ms, no look-ahead)", true, live);
    return m;
}

void BasaltEditor::addSettingsSections (juce::PopupMenu& m) const
{
    m.addSectionHeader ("Latency");
    const auto latency = latencyMenu();
    for (juce::PopupMenu::MenuItemIterator it (latency); it.next();)
        m.addItem (it.getItem());
}

bool BasaltEditor::performSettingsSection (int id)
{
    if (id < latencyItem || id >= latencyItem + numLatencyModes)
        return false;
    controller->setLatency ((LatencyMode) (id - latencyItem));
    return true;
}

juce::PopupMenu BasaltEditor::zoomMenu() const
{
    juce::PopupMenu m;
    for (int i = 0; i < (int) std::size (BasaltController::zooms); ++i)
        m.addItem (i + 1, DisplayToolbar::zoomText (BasaltController::zooms[i]), true, juce::approximatelyEqual (BasaltController::zooms[i], controller->getZoom()));
    return m;
}

void BasaltEditor::performZoomItem (int id)
{
    if (id >= 1 && id <= (int) std::size (BasaltController::zooms))
        controller->setZoom (BasaltController::zooms[id - 1]);
}

void BasaltEditor::openHelp()
{
    Dialog::Options o;
    o.title = "Using Basalt";
    o.message = "Drag a knob or a field up or down; Shift drags finely and the wheel steps. Double-click a knob to reset it, "
                "or a field to type a value; right-click either for both. Tab moves between controls, the arrow keys change "
                "them and Return types a value. In the display, drag the threshold line, or the curve's points for Threshold, "
                "Ratio and Knee; every part shares one dB scale. Learn sets Threshold from the next 8 seconds. The status line "
                "explains whatever is under the pointer or in focus; F1 opens its part of the manual.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    o.linkLabel = juce::String (juce::CharPointer_UTF8 ("Manual \xe2\x86\x97"));
    o.onLink = [this] { openManualOnline(); };
    dialog.open (o);
}

} // namespace basalt
