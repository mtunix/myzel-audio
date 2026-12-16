#include "ui/HaliteEditor.h"

#include "plugin/PluginProcessor.h"

namespace halite
{

using namespace ui;

namespace
{
    juce::String latencyMs (double sampleRate)
    {
        const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        return juce::String (1000.0 * dsp::HaliteChain::latencySamples (LatencyMode::normal, rate) / rate, 1) + " ms";
    }
}

HaliteEditor::HaliteEditor (HaliteProcessor& p)
    : EditorShell (p, { minWidth, minHeight, maxWidth, maxHeight, defaultWidth, defaultHeight, windowSizes }),
      processor (p),
      controller (std::make_unique<HaliteController> (p)),
      model (*controller),
      header (*controller, params::bypass),
      toolbar (*controller),
      mainView (*controller, model),
      spectrum (*controller, model),
      meters (model),
      sidebar (*controller, model),
      advanced (*controller),
      controlBar (*controller),
      statusLine (*controller),
      presetMenus (*this, header, *controller, dialog,
                   { "Name your preset. It is stored as a file in your user preset folder; the latency stays with the session.", true }),
      vblank (this, [this] (double t) { animateFrame (t); })
{
    header.setLatencyText ([this] { return controller->latencyText(); });
    setTitle ("Halite");

    for (auto* c : std::initializer_list<juce::Component*> { &header, &toolbar, &mainView, &spectrum, &meters, &sidebar, &advanced,
                                                             &controlBar, &statusLine })
        addAndMakeVisible (c);
    addChildComponent (dialog);

    // Keyboard order follows the window top to bottom; the Advanced row sits above the bar it extends.
    header.setExplicitFocusOrder (1);
    toolbar.setExplicitFocusOrder (2);
    spectrum.setExplicitFocusOrder (3);
    sidebar.setExplicitFocusOrder (4);
    advanced.setExplicitFocusOrder (5);
    controlBar.setExplicitFocusOrder (6);

    header.onLatencyMenu = [this] { showMenu (header.getLatency(), latencyMenu(), [this] (int r) { performSettingsItem (r); }); };
    toolbar.onZoomMenu = [this] { showMenu (toolbar.getZoom(), zoomMenu(), [this] (int r) { performZoomItem (r); }); };
    toolbar.onToggleSidebar = [this] { toggleSidebar(); };
    toolbar.onFreeze = [this] { model.setFrozen (! model.isFrozen()); };

    controller->addListener (this);
    followSession (processor.getState().state);

    // Free resizing (PLAN.md, Behaviour): any size from the minimum, no fixed aspect; the last size is the user's.
    restoreWindowSize();

    shownLearn = processor.getLearn().state();
    animateFrame (0.0);
}

HaliteEditor::~HaliteEditor()
{
    closing();
    controller->removeListener (this);
}

//==============================================================================
void HaliteEditor::computeLayout()
{
    const auto w = getWidth(), h = getHeight();
    Layout l;

    l.compact = h < compactHeight;
    controlBar.setCompact (l.compact);
    advanced.setCompact (l.compact);

    auto area = getLocalBounds();
    l.header = area.removeFromTop (l.compact ? 40 : 44);
    l.status = area.removeFromBottom (l.compact ? 26 : 28);
    l.barMode = controlBar.modeFor (w);
    l.controlBar = area.removeFromBottom (controlBar.preferredHeight (w));

    if (controller->isAdvancedOpen())
        l.advanced = area.removeFromBottom (advanced.preferredHeight (w));

    // The sidebar docks only where the display keeps room beside it; the overlay is a passing look.
    if (w >= dockWidth)
        overlayOpen = false;

    l.sidebarDocked = w >= dockWidth && controller->isEventsShown();
    if (l.sidebarDocked)
        l.sidebar = area.removeFromRight (EventsSidebar::width);

    l.display = area;
    l.toolbar = area.removeFromTop (l.compact ? 30 : 32);
    l.meters = area.removeFromRight (MeterStrip::width);

    // The spectrum takes 45 % down to its minimum; the main view keeps the rest, and never less than 72 px
    // (with the Advanced row open in a minimum window, the spectrum gives way to 72 px as well).
    const auto avail = area.getHeight();
    auto spectrumHeight = juce::jlimit (minSpectrum, 320, juce::roundToInt (avail * 0.45));
    if (avail - spectrumHeight < 72)
        spectrumHeight = std::max (72, avail - 72);
    spectrumHeight = std::min (spectrumHeight, avail);

    l.spectrum = area.removeFromBottom (spectrumHeight);
    l.main = area;

    l.sidebarOverlay = ! l.sidebarDocked && overlayOpen;
    if (l.sidebarOverlay)
        l.sidebar = { l.display.getRight() - EventsSidebar::width, l.toolbar.getBottom(), EventsSidebar::width,
                      l.display.getBottom() - l.toolbar.getBottom() };

    layout = l;
}

void HaliteEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    computeLayout();

    header.setBounds (layout.header);
    toolbar.setBounds (layout.toolbar);
    mainView.setBounds (layout.main);
    spectrum.setBounds (layout.spectrum);
    meters.setBounds (layout.meters);
    controlBar.setBounds (layout.controlBar);
    statusLine.setBounds (layout.status);

    advanced.setVisible (! layout.advanced.isEmpty());
    advanced.setBounds (layout.advanced);

    sidebar.setVisible (isSidebarShowing());
    sidebar.setOverlay (layout.sidebarOverlay);
    sidebar.setBounds (layout.sidebar);
    if (layout.sidebarOverlay)
        sidebar.toFront (false);

    toolbar.setSidebarShowing (isSidebarShowing());
    dialog.setBounds (getLocalBounds());
    dialog.toFront (false);
    repaint();
}

void HaliteEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::current().background);
}

void HaliteEditor::paintOverChildren (juce::Graphics& g)
{
    if (! layout.sidebarOverlay)
        return;

    // The overlay lies over the display: a soft shade along its left edge.
    const auto x = (float) layout.sidebar.getX();
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, x - 12.0f, 0.0f, juce::Colours::black.withAlpha (0.28f), x, 0.0f, false));
    g.fillRect (juce::Rectangle<float> (x - 12.0f, (float) layout.sidebar.getY(), 12.0f, (float) layout.sidebar.getHeight()));
}

//==============================================================================
void HaliteEditor::animateFrame (double timeSeconds)
{
    const auto dt = frameStep (timeSeconds);

    controller->tick ((float) dt);
    followLearn();
    model.update (dt);

    header.update();
    toolbar.setFrozen (model.isFrozen());
    toolbar.update();
    mainView.update();
    spectrum.update();
    meters.update (dt);
    if (sidebar.isVisible())
        sidebar.update (dt);
    controlBar.update();
    if (advanced.isVisible())
        advanced.update();
    statusLine.update();
}

void HaliteEditor::followLearn()
{
    auto& learner = processor.getLearn();
    const auto state = learner.state();

    if (state == shownLearn)
        return;

    const auto previous = std::exchange (shownLearn, state);
    if (previous != LearnState::listening || (state != LearnState::learned && state != LearnState::tooFew))
        return;

    const auto& r = learner.result();
    const auto unit = controller->detection() == Detection::voice ? juce::String (" dB") : juce::String (" dBFS");
    auto db = [&] (float v) { return withMinus ((v > 0.0f ? "+" : "") + juce::String (v, 1)) + unit; };

    const auto capture = juce::String (juce::roundToInt (dsp::LearnTuning {}.captureSeconds)) + " s";
    const auto heard = r.esses == 0 ? juce::String ("No esses") : "Only " + juce::String (r.esses) + (r.esses == 1 ? " ess" : " esses");
    auto message = state == LearnState::learned
                       ? "Threshold set to " + db (r.essDb) + " from " + juce::String (r.esses) + " esses"
                       : heard + " in " + capture + ": Threshold stays";

    if (r.harshSet)
        message << "; Harsh threshold " << db (r.harshDb);

    controller->flash ("Learn", message);
}

//==============================================================================
void HaliteEditor::helpShown (const juce::Component* source, const HelpText& help, bool fromFocus)
{
    if (fromFocus)
        controller->setFocusHelp (source, help);
    else
        controller->setHover (source, help);

    statusLine.update();
}

void HaliteEditor::helpHidden (const juce::Component* source, bool fromFocus)
{
    if (fromFocus)
        controller->clearFocusHelp (source);
    else
        controller->clearHover (source);

    statusLine.update();
}

void HaliteEditor::uiChanged()
{
    resized();
}

void HaliteEditor::sessionRestored()
{
    // The host restored a session while the editor is open: its UI state (view, band, sidebar, rows) comes with it.
    dialog.close();
    overlayOpen = false;
    resized();
    animateFrame (lastFrameTime());
}

void HaliteEditor::toggleSidebar()
{
    if (getWidth() >= dockWidth)
    {
        controller->setEventsShown (! controller->isEventsShown());
        return;
    }

    overlayOpen = ! overlayOpen;
    resized();
}

bool HaliteEditor::dismiss()
{
    if (dialog.isOpen())
        dialog.close();
    else if (overlayOpen)
        toggleSidebar();
    else
        return false;
    return true;
}

//==============================================================================
juce::PopupMenu HaliteEditor::latencyMenu() const
{
    juce::PopupMenu m;
    const auto live = controller->latency() == LatencyMode::live;
    m.addItem (latencyItem, "Normal (" + latencyMs (processor.getSampleRate()) + ")", true, ! live);
    m.addItem (latencyItem + 1, "Live (0 ms, no Spectral, no look-ahead)", true, live);
    return m;
}

void HaliteEditor::addSettingsSections (juce::PopupMenu& m) const
{
    m.addSectionHeader ("Latency");
    const auto latency = latencyMenu();
    for (juce::PopupMenu::MenuItemIterator it (latency); it.next();)
        m.addItem (it.getItem());
}

bool HaliteEditor::performSettingsSection (int id)
{
    if (id < latencyItem || id >= latencyItem + numLatencyModes)
        return false;

    controller->setLatency ((LatencyMode) (id - latencyItem));
    return true;
}

juce::PopupMenu HaliteEditor::zoomMenu() const
{
    const auto view = controller->getDisplayView();
    const auto current = controller->getZoom (view);
    const auto* zooms = view == DisplayView::cloud ? HaliteController::cloudZooms : HaliteController::timelineZooms;

    juce::PopupMenu m;
    for (int i = 0; i < 5; ++i)
        m.addItem (i + 1, juce::String (juce::roundToInt (zooms[i])) + " s", true, juce::approximatelyEqual (zooms[i], current));
    return m;
}

void HaliteEditor::performZoomItem (int id)
{
    const auto view = controller->getDisplayView();
    const auto* zooms = view == DisplayView::cloud ? HaliteController::cloudZooms : HaliteController::timelineZooms;

    if (id >= 1 && id <= 5)
        controller->setZoom (view, zooms[id - 1]);
}

void HaliteEditor::openHelp()
{
    Dialog::Options o;
    o.title = "Using Halite";
    o.message = "Drag a knob or a field up or down; Shift drags finely and the wheel steps. Double-click a knob to reset it, "
                "or a field to type a value; right-click either for both. Tab moves between controls, the arrow keys change "
                "them and Return types a value. In the display, drag the threshold line or the spectrum's handles; click an ess "
                "in the events list to find it, and Learn to set Threshold from the next 8 seconds. The status line explains "
                "whatever is under the pointer or in focus; F1 opens its part of the manual.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    o.linkLabel = juce::String (juce::CharPointer_UTF8 ("Manual \xe2\x86\x97"));
    o.onLink = [this] { openManualOnline(); };
    dialog.open (o);
}

} // namespace halite
