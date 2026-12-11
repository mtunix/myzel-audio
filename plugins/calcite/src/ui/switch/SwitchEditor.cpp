#include "ui/switch/SwitchEditor.h"

#include "common/ui/workbench/UserSettings.h"
#include "dsp/link/TapEndpoint.h"
#include "switch/SwitchProcessor.h"

#include <cmath>
#include <map>

namespace calcite
{

using namespace ui;

namespace
{
    constexpr int pad = 12, columnGap = 16, matchWidth = 110, trimWidth = 64;
    constexpr int columnHeight = 56;      // a title, then the control or the figure and its note

    juce::String lufsText (float lufs)
    {
        return std::isfinite (lufs) ? wb::withMinus (juce::String (lufs, 1)) : juce::String();
    }

    juce::String dbText (float db)
    {
        const auto rounded = std::round (db * 10.0f) / 10.0f + 0.0f;    // + 0 turns −0 into 0
        return wb::withMinus ((rounded > 0.0f ? "+" : "") + juce::String (rounded, 1) + " dB");
    }

    juce::String nameOf (const link::TapInfo& tap)
    {
        return juce::String::fromUTF8 (tap.name.c_str());
    }

    juce::String quoted (const juce::String& s)
    {
        return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9c")) + s + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9d"));
    }
}

SwitchEditor::SwitchEditor (SwitchProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      host (p.getState()),
      controller (host),
      trimBinding (controller, params::trim),
      trim (trimBinding, {}),
      vblank (this, [this] (double t) { animateFrame (t); })
{
    applyTheme();
    setLookAndFeel (&look);
    setOpaque (true);
    setTitle ("Calcite Switch");
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus (true);

    for (auto* c : std::initializer_list<juce::Component*> { &header, &mixPanel, &referencePanel, &referenceButton, &matchSwitch, &trim,
                                                             &statusLine, &placementButton })
        addAndMakeVisible (c);
    addChildComponent (dialog);

    matchSwitch.setToggleable (true);
    trim.setWidths (0.0f, (float) trimWidth);
    trim.setTitle ("Trim");

    mixPanel.setHelp (controller.help ("mix"));
    referencePanel.setHelp (controller.help ("reference"));
    referenceButton.setHelp (controller.help ("tap"));
    matchSwitch.setHelp (controller.help (params::match));
    header.getBypass().setHelp (controller.help (params::bypass));
    header.getSettings().setHelp (controller.help ("settings"));
    placementButton.setHelp (controller.help ("placement"));

    // Space is Listen's in the whole window (src/ui/DESIGN.md, Controls); these take Return.
    for (auto* b : std::initializer_list<wb::HelpedButton*> { &mixPanel, &referencePanel, &referenceButton, &matchSwitch,
                                                            &placementButton, &header.getBypass(), &header.getSettings() })
        b->setTakesSpace (false);

    // The panels never take focus (the kit's rule), but a click on one gives the editor Space.
    mixPanel.onClick = [this] { setListen (false); takeKeys(); };
    referencePanel.onClick = [this] { setListen (true); takeKeys(); };
    matchSwitch.onClick = [this] { controller.toggle (params::match); };
    header.getBypass().onClick = [this] { controller.toggle (params::bypass); };
    header.getSettings().onClick = [this] { showMenu (header.getSettings(), settingsMenu(), [this] (int r) { performSettingsItem (r); }); };
    placementButton.onClick = [this] { showMenu (placementButton, placementMenu(), [this] (int r) { performPlacementItem (r); }); };
    referenceButton.onClick = [this]
    {
        refreshTaps();

        // The list may change while the menu is open: an item chooses the Tap it showed.
        std::vector<std::uint64_t> ids;
        for (const auto& tap : taps)
            ids.push_back (tap.linkId);
        showMenu (referenceButton, referenceMenu(), [this, ids] (int r)
                  {
                      if (r >= 1 && r <= (int) ids.size())
                          chooseTap (ids[(size_t) r - 1]);
                  });
    };

    themeEvents->addChangeListener (this);
    juce::Desktop::getInstance().addDarkModeSettingListener (this);

    setResizable (true, true);
    setResizeLimits (minWidth, minHeight, maxWidth, maxHeight);
    const auto stored = wb::userSettings::windowSize ("switch");
    const auto valid = stored.getWidth() >= minWidth && stored.getHeight() >= minHeight;
    setSize (valid ? std::min (stored.getWidth(), maxWidth) : minWidth, valid ? std::min (stored.getHeight(), maxHeight) : minHeight);

    refreshTaps();
    animateFrame (0.0);
}

SwitchEditor::~SwitchEditor()
{
    // A focused part going with the editor hands its focus on, and the help it reports would reach a status line already gone.
    if (hasKeyboardFocus (true))
        juce::Component::unfocusAllComponents();

    if (isTimerRunning())
        timerCallback();

    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    themeEvents->removeChangeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
void SwitchEditor::computeLayout()
{
    Layout l;
    auto area = getLocalBounds();

    l.header = area.removeFromTop (headerHeight);
    l.status = area.removeFromBottom (statusHeight);
    l.controls = area.removeFromBottom (controlsHeight);

    auto panels = area.withTrimmedTop (8).reduced (pad, 0);
    const auto half = (panels.getWidth() - 8) / 2;
    l.mix = panels.removeFromLeft (half);
    l.reference = panels.withTrimmedLeft (panels.getWidth() - half);

    // Reference takes what the row has to spare, Match and Trim keep their widths (src/ui/DESIGN.md, Layout).
    const auto top = l.controls.getY() + (controlsHeight - columnHeight) / 2;
    const auto tapWidth = juce::jlimit (150, 260, getWidth() - 2 * pad - 2 * (2 * columnGap + 1) - matchWidth - trimWidth);
    auto x = pad;

    l.tapTitle = { x, top, tapWidth, 13 };
    l.tap = { x, top + 19, tapWidth, 28 };
    x += tapWidth + columnGap;
    l.dividers[0] = { (float) x, (float) top, 1.0f, (float) columnHeight };
    x += 1 + columnGap;

    l.matchTitle = { x, top, matchWidth, 13 };
    l.matchValue = { x, top + 16, matchWidth, 24 };
    l.matchNote = { x, top + 43, matchWidth, 13 };
    x += matchWidth + columnGap;
    l.dividers[1] = { (float) x, (float) top, 1.0f, (float) columnHeight };
    x += 1 + columnGap;

    l.trimTitle = { x, top, trimWidth, 13 };
    l.trim = { x - (int) wb::ValueField::gap, top + 19, trimWidth + (int) wb::ValueField::gap, 28 };

    layout = l;
}

void SwitchEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    computeLayout();

    header.setBounds (layout.header);
    mixPanel.setBounds (layout.mix);
    referencePanel.setBounds (layout.reference);
    referenceButton.setBounds (layout.tap);
    trim.setBounds (layout.trim);
    statusLine.setBounds (layout.status);
    updatePlacement();

    // The switch sits after the MATCH title, its hit area a little larger than its 18 × 10 track.
    auto capsFont = fonts->sansMedium (wb::type::caps);
    capsFont.setExtraKerningFactor (0.1f);
    const auto capsWidth = (int) std::ceil (wb::textWidth (capsFont, "MATCH"));
    matchSwitch.setBounds (layout.matchTitle.getX() + capsWidth + 4, layout.matchTitle.getCentreY() - 9, 26, 18);

    dialog.setBounds (getLocalBounds());
    dialog.toFront (false);

    // The size is the user's: saved once resizing settles.
    startTimer (600);
    repaint();
}

void SwitchEditor::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.background);

    drawCaps (g, *fonts, "REFERENCE", layout.tapTitle.toFloat(), t.secondary);
    drawCaps (g, *fonts, "MATCH", layout.matchTitle.toFloat(), t.secondary);
    drawCaps (g, *fonts, "TRIM", layout.trimTitle.toFloat(), t.secondary);

    g.setColour (t.lineSoft);
    for (const auto& d : layout.dividers)
        g.fillRect (d);

    // The match figure: the difference between the two loudnesses, applied or not.
    g.setFont (fonts->mono (wb::type::total));
    g.setColour (shownMatchOn ? t.text : t.secondary);
    g.drawText (shownMatch, layout.matchValue, juce::Justification::centredLeft, false);

    g.setFont (fonts->sans (wb::type::label));
    g.setColour (t.secondary);
    g.drawText (shownMatchOn ? "on the reference" : "off, not applied", layout.matchNote, juce::Justification::centredLeft, false);
}

//==============================================================================
void SwitchEditor::animateFrame (double timeSeconds)
{
    const auto dt = lastFrameTime < 0.0 ? (1.0 / 60.0) : juce::jlimit (0.0, 0.1, timeSeconds - lastFrameTime);
    lastFrameTime = timeSeconds;

    controller.tick ((float) dt);
    followTheme (dt);

    tapsAge += dt;
    if (tapsAge >= 0.25)
        refreshTaps();

    const auto& r = processor.getReadouts();
    const auto listen = controller.flag (params::listen);
    mixPanel.show (! listen, lufsText (r.mixLufs.load (std::memory_order_relaxed)));
    referencePanel.show (listen, lufsText (r.refLufs.load (std::memory_order_relaxed)));

    const auto name = chosenTapName();
    const auto linked = processor.getStatus() == SwitchProcessor::Status::linked;
    if (name.isNotEmpty())
        referenceButton.show (name, linked, true);
    else
        referenceButton.show (taps.empty() ? "No Tap" : "Choose a Tap", false, false);

    matchSwitch.setToggleState (controller.flag (params::match), juce::dontSendNotification);

    // No figure until both sides were measured once; after that the last one holds.
    const auto matchDb = r.matchDb.load (std::memory_order_relaxed);
    const auto measured = (std::isfinite (r.mixLufs.load (std::memory_order_relaxed)) && std::isfinite (r.refLufs.load (std::memory_order_relaxed)))
                       || std::abs (matchDb) > 1.0e-6f;
    const auto matchText = measured ? dbText (matchDb) : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"));
    const auto matchOn = controller.flag (params::match);
    if (matchText != shownMatch || matchOn != shownMatchOn)
    {
        shownMatch = matchText;
        shownMatchOn = matchOn;
        repaint (layout.matchValue.getUnion (layout.matchNote));
    }

    trim.update();
    header.getBypass().setOn (controller.flag (params::bypass));
    updatePlacement();
    updateStatus();
}

void SwitchEditor::updateStatus()
{
    LinkStatusLine::Content c;
    c.summary = controller.modeSummary();

    // Help takes the whole line, Placement's room too, except Placement's own, which fits beside it.
    const auto help = controller.currentHelp();
    const auto helpElsewhere = help.title.isNotEmpty() && help.title != placementButton.getHelp().title;
    placementButton.setVisible (! helpElsewhere);
    statusLine.setReservedRight (helpElsewhere ? 0 : placementButton.getWidth() + 8);

    if (help.title.isNotEmpty())
    {
        c.title = help.title;
        c.text = help.text;
        statusLine.show (c);
        return;
    }

    using S = SwitchProcessor::Status;
    const auto name = chosenTapName();
    c.lamp = true;

    switch (processor.getStatus())
    {
        case S::linked:
            c.title = "Linked";
            c.text = "to " + quoted (name);
            c.lit = true;
            break;
        case S::noSignal:
            c.title = "No signal";
            c.text = quoted (name) + " sends nothing";
            break;
        case S::tapLate:
            c.title = "Tap late";
            c.text = processor.isAnyTrack() ? "it runs too far behind Switch" : juce::String (juce::CharPointer_UTF8 ("Switch on a track? Choose Any track \xe2\x86\x92"));
            break;
        case S::noTap:
            c.title = "No Tap";
            c.text = taps.empty() ? "put Calcite Tap last on the reference track" : "choose one under Reference";
            break;
        case S::rateMismatch:
            c.title = "Rate mismatch";
            c.text = quoted (name) + " runs at another sample rate";
            break;
        case S::rendering:
            c.title = "Rendering";
            c.text = "mix passed, whatever Listen says";
            break;
        case S::unavailable:
            c.title = "Unavailable";
            c.text = "the system refused the shared memory";
            break;
    }

    statusLine.show (c);
}

void SwitchEditor::refreshTaps()
{
    taps = processor.getTaps();
    tapsAge = 0.0;
}

juce::String SwitchEditor::chosenTapName() const
{
    const auto chosen = link::parseLinkId (processor.getReferenceId().toStdString());
    if (! chosen)
        return {};

    for (const auto& tap : taps)
        if (tap.linkId == *chosen)
            return nameOf (tap);
    return {};
}

void SwitchEditor::setListen (bool reference)
{
    if (controller.flag (params::listen) != reference)
        controller.setPlain (params::listen, reference ? 1.0f : 0.0f);
}

//==============================================================================
void SwitchEditor::showHelp (const juce::Component* source, const wb::HelpText& help, bool fromFocus)
{
    if (fromFocus)
        controller.setFocusHelp (source, help);
    else
        controller.setHover (source, help);

    updateStatus();
}

void SwitchEditor::hideHelp (const juce::Component* source, bool fromFocus)
{
    if (fromFocus)
        controller.clearFocusHelp (source);
    else
        controller.clearHover (source);

    updateStatus();
}

void SwitchEditor::takeKeys()
{
    if (isShowing() && ! hasKeyboardFocus (true))
        grabKeyboardFocus();
}

bool SwitchEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey && ! dialog.isOpen())
    {
        // Held down, the key repeats: one toggle per press, not a flutter between the two.
        if (! spaceDown)
            setListen (! controller.flag (params::listen));
        spaceDown = true;
        return true;
    }

    if (key == juce::KeyPress::escapeKey && dialog.isOpen())
    {
        dialog.close();
        return true;
    }

    return false;
}

bool SwitchEditor::keyStateChanged (bool isKeyDown)
{
    if (! isKeyDown || ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey))
        spaceDown = false;
    return false;
}

void SwitchEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    applyTheme();
}

void SwitchEditor::darkModeSettingChanged()
{
    if (wb::userSettings::theme() == wb::ThemeChoice::system)
        applyTheme();
}

void SwitchEditor::timerCallback()
{
    stopTimer();
    wb::userSettings::setWindowSize ({ getWidth(), getHeight() }, "switch");
}

void SwitchEditor::followTheme (double dt)
{
    // Tap and Switch are two binaries, each with its own copy of the theme: one chosen in the other
    // plugin reaches this one through the settings file.
    themeAge += dt;
    if (themeAge < 1.0)
        return;

    themeAge = 0.0;
    if (wb::theme::resolve (wb::userSettings::theme()) != wb::theme::currentName())
        applyTheme();
}

void SwitchEditor::applyTheme()
{
    wb::theme::apply (wb::theme::resolve (wb::userSettings::theme()));
    look.refresh();
    repaint();
}

void SwitchEditor::setWindowSize (int width, int height)
{
    setSize (juce::jlimit (minWidth, maxWidth, width), juce::jlimit (minHeight, maxHeight, height));
    timerCallback();
}

//==============================================================================
void SwitchEditor::showMenu (juce::Component& target, juce::PopupMenu menu, std::function<void (int)> chosen)
{
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target),
                        [safe = juce::Component::SafePointer<SwitchEditor> (this), chosen] (int result)
                        {
                            if (safe != nullptr && result > 0)
                                chosen (result);
                        });
}

juce::PopupMenu SwitchEditor::referenceMenu() const
{
    juce::PopupMenu m;

    if (taps.empty())
    {
        m.addItem (-1, "No Tap is running", false);
        return m;
    }

    const auto chosen = link::parseLinkId (processor.getReferenceId().toStdString());
    std::map<juce::String, int> seen;

    for (int i = 0; i < (int) taps.size(); ++i)
    {
        const auto& tap = taps[(size_t) i];
        auto label = nameOf (tap);

        // Two Taps of one name (a duplicated track) are told apart by their order.
        if (const auto n = ++seen[label]; n > 1)
            label << " (" << n << ")";
        if (! tap.sameProcess)
            label << " - another process";

        m.addItem (i + 1, label, true, chosen && *chosen == tap.linkId);
    }
    return m;
}

void SwitchEditor::performReferenceItem (int id)
{
    if (id >= 1 && id <= (int) taps.size())
        chooseTap (taps[(size_t) id - 1].linkId);
}

void SwitchEditor::chooseTap (std::uint64_t linkId)
{
    processor.setReferenceId (link::formatLinkId (linkId));
    processor.refreshLink();
}

juce::PopupMenu SwitchEditor::settingsMenu() const
{
    return ui::settingsMenu (windowSizes, getLocalBounds(), true);
}

juce::PopupMenu SwitchEditor::placementMenu() const
{
    const auto anyTrack = processor.isAnyTrack();
    juce::PopupMenu m;
    m.addSectionHeader ("Where Switch sits");
    m.addItem (masterBusItem, "Master bus, no latency", true, ! anyTrack);
    m.addItem (anyTrackItem, "Any track, +" + juce::String (juce::roundToInt (processor.anyTrackDelayMs())) + " ms latency", true, anyTrack);
    return m;
}

void SwitchEditor::performPlacementItem (int id)
{
    if (id == masterBusItem || id == anyTrackItem)
        processor.setAnyTrack (id == anyTrackItem);
    updatePlacement();
}

void SwitchEditor::updatePlacement()
{
    const auto anyTrack = processor.isAnyTrack();
    placementButton.show (anyTrack ? "Any track +" + juce::String (juce::roundToInt (processor.anyTrackDelayMs())) + " ms" : "Master bus", anyTrack);

    // Its width follows the text; updateStatus leaves it the room on the status line.
    if (! layout.status.isEmpty())
    {
        const auto w = placementButton.idealWidth();
        layout.placement = { layout.status.getRight() - pad - w, layout.status.getY() + (statusHeight - 20) / 2 + 1, w, 20 };
        placementButton.setBounds (layout.placement);
    }
}

void SwitchEditor::performSettingsItem (int id)
{
    if (id >= themeItem && id <= themeItem + (int) wb::ThemeChoice::system)
        setThemeChoice ((wb::ThemeChoice) (id - themeItem));
    else if (id >= sizeItem && id < sizeItem + (int) std::size (windowSizes))
        setWindowSize (windowSizes[id - sizeItem].width, windowSizes[id - sizeItem].height);
    else if (id == helpItem)
        openHelp();
}

void SwitchEditor::openHelp()
{
    wb::Dialog::Options o;
    o.title = "Using Calcite Switch";
    o.message = "Click Mix or Reference, or press Space, to switch. The reference comes from Calcite Tap, last on its "
                "track, and plays without your chain. Match brings it to your mix's loudness. Switch belongs last on the master "
                "bus; on any other track, choose Any track at the bottom right.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    dialog.open (o);
}

} // namespace calcite
