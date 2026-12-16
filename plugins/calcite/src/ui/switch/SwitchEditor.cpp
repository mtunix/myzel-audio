#include "ui/switch/SwitchEditor.h"

#include "dsp/link/TapEndpoint.h"
#include "switch/SwitchProcessor.h"

#include <cmath>
#include <map>

namespace calcite
{

using namespace ui;

namespace
{
    constexpr int pad = 12, panelGap = 8, trimWidth = 64;
    constexpr int columnHeight = 46;      // the match figure, then Trim

    juce::String emDash()
    {
        return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"));
    }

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
    : EditorShell (p, { minWidth, minHeight, maxWidth, maxHeight, minWidth, minHeight, windowSizes, "switch" }),
      processor (p),
      host (p.getState()),
      controller (host),
      vblank (this, [this] (double t) { animateFrame (t); })
{
    setTitle ("Calcite Switch");
    setWantsKeyboardFocus (true);

    for (auto* c : std::initializer_list<juce::Component*> { &header, &mixPanel, &matchSwitch, &statusLine, &placementButton })
        addAndMakeVisible (c);
    addChildComponent (dialog);

    matchSwitch.setToggleable (true);
    mixPanel.setHelp (controller.help ("mix"));
    matchSwitch.setHelp (controller.help (params::match));
    header.getBypass().setHelp (controller.help (params::bypass));
    header.getSettings().setHelp (controller.help ("settings"));
    placementButton.setHelp (controller.help ("placement"));

    // The panels never take focus (the kit's rule), but a click on one gives the editor the arrow keys.
    mixPanel.onClick = [this] { listenTo (0); takeKeys(); };

    for (int k = 0; k < numReferences; ++k)
    {
        referencePanels[(size_t) k] = std::make_unique<ListenPanel> ("Ref " + juce::String (k + 1), true);
        auto& panel = *referencePanels[(size_t) k];
        addChildComponent (panel);
        panel.setHelp (controller.help ("slot"));
        panel.onClick = [this, k] { listenTo (k + 1); takeKeys(); };

        auto& menu = *panel.getMenuButton();
        menu.setHelp (controller.help ("tap"));
        menu.onClick = [this, k, &menu]
        {
            refreshTaps();

            // The list may change while the menu is open: an item chooses the Tap it showed.
            std::vector<std::uint64_t> ids;
            for (const auto& tap : taps)
                ids.push_back (tap.linkId);
            showMenu (menu, referenceMenu (k), [this, k, ids] (int r)
                      {
                          if (r == emptyItem)
                              chooseTap (k, 0);
                          else if (r >= 1 && r <= (int) ids.size())
                              chooseTap (k, ids[(size_t) r - 1]);
                      });
        };

        trimBindings[(size_t) k] = std::make_unique<wb::ParameterBinding> (controller, params::trims[k]);
        trims[(size_t) k] = std::make_unique<wb::ValueField> (*trimBindings[(size_t) k], juce::String());
        auto& trim = *trims[(size_t) k];
        trim.setWidths (0.0f, (float) trimWidth);
        trim.setTitle ("Trim, Ref " + juce::String (k + 1));
        addChildComponent (trim);
    }
    shown = p.getShownReferences();

    matchSwitch.onClick = [this] { controller.toggle (params::match); };
    header.getBypass().onClick = [this] { controller.toggle (params::bypass); };
    header.getSettings().onClick = [this] { showMenu (header.getSettings(), settingsMenu(), [this] (int r) { performSettingsItem (r); }); };
    placementButton.onClick = [this] { showMenu (placementButton, placementMenu(), [this] (int r) { performPlacementItem (r); }); };

    statusLine.onManual = [this] { openManual (controller.currentHelpSource(), controller.currentHelp(), false); };
    statusLine.onPointerLeft = [this]
    {
        releaseHelp();
        updateStatus();
    };

    restoreWindowSize();
    refreshTaps();
    animateFrame (0.0);
}

SwitchEditor::~SwitchEditor()
{
    closing();
}

//==============================================================================
void SwitchEditor::computeLayout()
{
    Layout l;
    auto area = getLocalBounds();

    l.header = area.removeFromTop (headerHeight);
    l.status = area.removeFromBottom (statusHeight);
    l.controls = area.removeFromBottom (controlsHeight);

    // Mix and the shown slots, of one width, 8 px apart; the spare pixels go to the last.
    auto panels = area.withTrimmedTop (8).reduced (pad, 0);
    const auto width = (panels.getWidth() - shown * panelGap) / (shown + 1);
    l.mix = panels.removeFromLeft (width);
    for (int k = 0; k < shown; ++k)
    {
        panels.removeFromLeft (panelGap);
        l.references[k] = k == shown - 1 ? panels : panels.removeFromLeft (width);
    }

    // Each slot's column sits under its panel, at its text's inset; Match and Trim's titles under Mix's.
    const auto top = l.controls.getY() + (controlsHeight - columnHeight) / 2;
    const auto inset = ListenPanel::textInset;
    l.matchTitle = { l.mix.getX() + inset, top, l.mix.getWidth() - inset, 18 };
    l.trimTitle = { l.mix.getX() + inset, top + 24, l.mix.getWidth() - inset, 22 };
    for (int k = 0; k < shown; ++k)
    {
        const auto x = l.references[k].getX() + inset;
        l.matchValues[k] = { x, top, l.references[k].getRight() - x, 18 };
        l.trims[k] = { x - (int) wb::ValueField::gap, top + 24, trimWidth + (int) wb::ValueField::gap, 22 };
    }

    layout = l;
}

void SwitchEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    computeLayout();

    header.setBounds (layout.header);
    mixPanel.setBounds (layout.mix);
    for (int k = 0; k < numReferences; ++k)
    {
        referencePanels[(size_t) k]->setVisible (k < shown);
        trims[(size_t) k]->setVisible (k < shown);
        referencePanels[(size_t) k]->setBounds (layout.references[k]);
        trims[(size_t) k]->setBounds (layout.trims[k]);
    }
    statusLine.setBounds (layout.status);
    updatePlacement();

    // The switch sits after the MATCH title, its hit area a little larger than its 18 × 10 track.
    auto capsFont = fonts->sansMedium (wb::type::caps);
    capsFont.setExtraKerningFactor (0.1f);
    const auto capsWidth = (int) std::ceil (wb::textWidth (capsFont, "MATCH"));
    matchSwitch.setBounds (layout.matchTitle.getX() + capsWidth + 4, layout.matchTitle.getCentreY() - 9, 26, 18);

    dialog.setBounds (getLocalBounds());
    dialog.toFront (false);
    repaint();
}

float SwitchEditor::matchFontSize() const
{
    // The widest figure, "−24.0 dB", across a slot's column.
    const auto room = (float) (layout.matchValues[0].getWidth() - 4);
    const auto perPixel = wb::textWidth (fonts->mono (100.0f), wb::withMinus ("-24.0 dB")) / 100.0f;
    return juce::jlimit (12.0f, wb::type::total, std::floor (room / perPixel));
}

void SwitchEditor::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.background);

    drawCaps (g, *fonts, "MATCH", layout.matchTitle.toFloat(), t.secondary);
    drawCaps (g, *fonts, "TRIM", layout.trimTitle.toFloat(), t.secondary);

    // Each slot's match figure: the difference between the two loudnesses, applied or not.
    g.setFont (fonts->mono (matchFontSize()));
    for (int k = 0; k < shown; ++k)
    {
        const auto measured = shownMatch[(size_t) k] != emDash();
        g.setColour (shownMatchOn && measured ? t.text : t.secondary);
        g.drawText (shownMatch[(size_t) k], layout.matchValues[k], juce::Justification::centredLeft, false);
    }
}

//==============================================================================
void SwitchEditor::animateFrame (double timeSeconds)
{
    // Placement's slot holds another control's help only on its Manual link: elsewhere it would keep the button away.
    if (const auto p = getMouseXYRelative(); layout.placement.contains (p) && ! overManualLink (p))
        releaseHelp();
    const auto dt = frameStep (timeSeconds);

    controller.tick ((float) dt);
    // Tap and Switch are two binaries, each with its own copy of the theme: one chosen in the other reaches this one through the file.
    followThemeFile (dt);

    tapsAge += dt;
    if (tapsAge >= 0.25)
        refreshTaps();

    // A Tap in a slot past the third widens the window by a panel; emptied, the slot goes again.
    if (const auto wanted = processor.getShownReferences(); wanted != shown)
    {
        shown = wanted;
        extraWidthChanged();
        resized();
    }

    const auto& r = processor.getReadouts();
    const auto heard = listening();
    const auto mixLufs = r.mixLufs.load (std::memory_order_relaxed);
    mixPanel.show ({ heard == 0, lufsText (mixLufs), "your master" });

    const auto matchOn = controller.flag (params::match);
    auto matchChanged = matchOn != shownMatchOn;

    for (int k = 0; k < shown; ++k)
    {
        const auto& ref = r.references[(size_t) k];
        const auto refLufs = ref.lufs.load (std::memory_order_relaxed);
        const auto name = tapName (k);
        const auto status = processor.getStatus (k);
        const auto chosen = processor.getReferenceId (k).isNotEmpty();
        const auto note = name.isNotEmpty() ? name : (chosen ? juce::String ("Tap gone") : juce::String ("No Tap"));
        referencePanels[(size_t) k]->show ({ heard == k + 1, lufsText (refLufs), note, true, status == SwitchProcessor::Status::linked });

        // No figure until both sides were measured once; after that the last one holds.
        const auto matchDb = ref.matchDb.load (std::memory_order_relaxed);
        const auto measured = (std::isfinite (mixLufs) && std::isfinite (refLufs)) || std::abs (matchDb) > 1.0e-6f;
        const auto text = measured ? dbText (matchDb) : emDash();
        if (text != shownMatch[(size_t) k])
        {
            shownMatch[(size_t) k] = text;
            matchChanged = true;
        }
        trims[(size_t) k]->update();
    }

    matchSwitch.setToggleState (matchOn, juce::dontSendNotification);
    if (matchChanged)
    {
        shownMatchOn = matchOn;
        auto area = layout.matchValues[0];
        for (int k = 1; k < shown; ++k)
            area = area.getUnion (layout.matchValues[k]);
        repaint (area);
    }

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
        c.manual = controller.currentHelpSource() != nullptr && hasManual (help);
        statusLine.show (c);
        return;
    }

    using S = SwitchProcessor::Status;
    const auto selected = processor.getSelectedReference();
    const auto name = tapName (selected);
    const auto slot = "Ref " + juce::String (selected + 1);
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
            c.text = taps.empty() ? "put Calcite Tap last on the reference track" : "choose one in " + slot + "'s menu";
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

juce::String SwitchEditor::tapName (int k) const
{
    const auto chosen = link::parseLinkId (processor.getReferenceId (k).toStdString());
    if (! chosen)
        return {};

    for (const auto& tap : taps)
        if (tap.linkId == *chosen)
            return nameOf (tap);
    return {};
}

int SwitchEditor::listening() const
{
    return controller.flag (params::listen) ? processor.getSelectedReference() + 1 : 0;
}

void SwitchEditor::listenTo (int choice)
{
    if (choice > 0 && processor.getSelectedReference() != choice - 1)
        controller.setPlain (params::reference, (float) (choice - 1));
    if (controller.flag (params::listen) != (choice > 0))
        controller.setPlain (params::listen, choice > 0 ? 1.0f : 0.0f);
}

void SwitchEditor::takeKeys()
{
    if (isShowing() && ! hasKeyboardFocus (true))
        grabKeyboardFocus();
}

bool SwitchEditor::keyPressed (const juce::KeyPress& key)
{
    // Left and Right step through Mix and the slots that hold a Tap; Space stays the host's transport
    // (src/ui/DESIGN.md, Controls). A held arrow steps once.
    const auto code = key.getKeyCode();
    const auto left = key == juce::KeyPress::leftKey, right = key == juce::KeyPress::rightKey;
    if ((left || right) && ! dialog.isOpen())
    {
        if (heldArrow == code)
            return true;
        heldArrow = code;

        for (auto choice = listening() + (right ? 1 : -1); choice >= 0 && choice <= shown; choice += right ? 1 : -1)
            if (choice == 0 || processor.getReferenceId (choice - 1).isNotEmpty())
            {
                listenTo (choice);
                break;
            }
        return true;
    }

    return EditorShell::keyPressed (key);
}

bool SwitchEditor::keyStateChanged (bool isKeyDown)
{
    if (heldArrow != 0 && ! juce::KeyPress::isKeyCurrentlyDown (heldArrow))
        heldArrow = 0;
    return EditorShell::keyStateChanged (isKeyDown);
}

//==============================================================================
void SwitchEditor::helpShown (const juce::Component* source, const wb::HelpText& help, bool fromFocus)
{
    if (fromFocus)
        controller.setFocusHelp (source, help);
    else
        controller.setHover (source, help);

    updateStatus();
}

bool SwitchEditor::keepsHelp() const
{
    const auto p = getMouseXYRelative();
    return statusLine.holdsPointer() && (! layout.placement.contains (p) || overManualLink (p));
}

bool SwitchEditor::overManualLink (juce::Point<int> p) const
{
    return statusLine.manualLinkArea().translated ((float) statusLine.getX(), (float) statusLine.getY()).contains (p.toFloat());
}

void SwitchEditor::helpHidden (const juce::Component* source, bool fromFocus)
{
    if (fromFocus)
        controller.clearFocusHelp (source);
    else
        controller.clearHover (source);

    updateStatus();
}

bool SwitchEditor::dismiss()
{
    if (! dialog.isOpen())
        return false;

    dialog.close();
    return true;
}

//==============================================================================
juce::PopupMenu SwitchEditor::referenceMenu (int k) const
{
    juce::PopupMenu m;
    m.addSectionHeader ("Ref " + juce::String (k + 1) + " plays");

    const auto chosen = link::parseLinkId (processor.getReferenceId (k).toStdString());
    std::map<juce::String, int> seen;

    if (taps.empty())
        m.addItem (-1, "No Tap is running", false);

    for (int i = 0; i < (int) taps.size(); ++i)
    {
        const auto& tap = taps[(size_t) i];
        auto label = nameOf (tap);

        // Two Taps of one name (a duplicated track) are told apart by their order.
        if (const auto n = ++seen[label]; n > 1)
            label << " (" << n << ")";
        if (! tap.sameProcess)
            label << " - another process";
        for (int other = 0; other < numReferences; ++other)
            if (other != k && link::parseLinkId (processor.getReferenceId (other).toStdString()) == tap.linkId)
                label << " (in Ref " << (other + 1) << ")";

        m.addItem (i + 1, label, true, chosen && *chosen == tap.linkId);
    }

    m.addSeparator();
    m.addItem (emptyItem, "No Tap", chosen.has_value(), ! chosen.has_value());
    return m;
}

void SwitchEditor::performReferenceItem (int k, int id)
{
    if (id == emptyItem)
        chooseTap (k, 0);
    else if (id >= 1 && id <= (int) taps.size())
        chooseTap (k, taps[(size_t) id - 1].linkId);
}

void SwitchEditor::chooseTap (int k, std::uint64_t linkId)
{
    processor.setReferenceId (k, linkId != 0 ? link::formatLinkId (linkId) : juce::String());
    processor.refreshLink();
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

int SwitchEditor::extraWidth (int baseWidth) const
{
    // The base window holds Mix and three slots; each slot more adds one panel of that width and its gap.
    const auto slots = SwitchProcessor::defaultShownReferences;
    const auto panel = (baseWidth - 2 * pad - slots * panelGap) / (slots + 1);
    return std::max (0, shown - slots) * (panel + panelGap);
}

void SwitchEditor::openHelp()
{
    wb::Dialog::Options o;
    o.title = "Using Calcite Switch";
    o.message = "Click Mix or a reference, or press Left or Right, to switch. Each reference comes from a Calcite Tap, last on "
                "its track, and plays without your chain; a slot's caret chooses its Tap. Match brings each to your mix's loudness, "
                "Trim under it raises or lowers it. Switch belongs last on the master bus; on any other track, choose Any track at "
                "the bottom right.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    o.linkLabel = juce::String (juce::CharPointer_UTF8 ("Manual \xe2\x86\x97"));
    o.onLink = [this] { openManualOnline(); };
    dialog.open (o);
}

} // namespace calcite
