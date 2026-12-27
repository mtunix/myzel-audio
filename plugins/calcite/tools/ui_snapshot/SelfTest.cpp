#include "SelfTest.h"

#include "Bench.h"

#include "common/testing/UiTestKit.h"
#include "common/testing/WorkbenchSelfTest.h"
#include "common/ui/workbench/UserSettings.h"
#include "dsp/link/TapEndpoint.h"
#include "ui/switch/SwitchEditor.h"
#include "ui/tap/TapEditor.h"

#include <cmath>

namespace calcite::tools
{

namespace
{
using myzel::testing::check;
using myzel::testing::failures;
using myzel::testing::makeEvent;
namespace wb = myzel::workbench;

template <typename Editor>
void frames (Editor& editor, int n)
{
    static double t = 0.0;
    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

int menuItemTicked (const juce::PopupMenu& menu, int id)
{
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID == id)
            return it.getItem().isTicked ? 1 : 0;
    return -1;
}

juce::StringArray menuTexts (const juce::PopupMenu& menu)
{
    juce::StringArray texts;
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID != 0)
            texts.add (it.getItem().text);
    return texts;
}

juce::String stateXml (juce::AudioProcessor& p)
{
    juce::MemoryBlock block;
    p.getStateInformation (block);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
        return xml->toString();
    return {};
}

struct GestureCount final : juce::AudioProcessorParameter::Listener
{
    explicit GestureCount (juce::AudioProcessorParameter& p) : param (p) { param.addListener (this); }
    ~GestureCount() override { param.removeListener (this); }

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { (starting ? begins : ends)++; }

    juce::AudioProcessorParameter& param;
    int begins = 0, ends = 0;
};

//==============================================================================
/** The pointer from a Trim onto Placement's slot: the help it left goes at once, and the button comes back. */
void checkPlacementFreesHelp (SwitchProcessor& sw)
{
    std::printf ("Placement and the lingering help\n");
    wb::userSettings::setWindowSize ({ 420, 240 }, "switch");
    auto editor = std::make_unique<SwitchEditor> (sw);
    editor->addToDesktop (0);
    editor->setVisible (true);
    double clock = 1.0e7;   // ahead of the vblank clock's times
    const auto run = [&] (int n)
    {
        for (int i = 0; i < n; ++i)
            editor->animateFrame (clock += 1.0 / 60.0);
    };
    const auto moveTo = [&] (juce::Point<int> local)
    {
        juce::Desktop::getInstance().getMainMouseSource().setScreenPosition (editor->localPointToGlobal (local).toFloat());
        pump (80);
    };
    pump (100);
    run (2);

    auto& trim = editor->getTrim (1);
    moveTo (editor->getLocalArea (&trim, trim.getLocalBounds()).getCentre());
    run (2);
    const auto title = trim.getHelp().title;
    const auto helped = editor->getStatusLine().shown().title == title && ! editor->getPlacementButton().isVisible();
    moveTo (editor->getLayout().placement.getCentre());
    run (3);
    check (helped && editor->getStatusLine().shown().title != title && editor->getPlacementButton().isVisible(),
           "the pointer on Placement's slot lets a Trim's lingering help go, and the button is back at once");
    editor.reset();
    pump (50);
}

//==============================================================================
void checkWindows()
{
    Bench bench;
    myzel::testing::workbench::checkShell<SwitchEditor> (*bench.sw, { "Switch: window, theme and keys (the kit's shell)", "switch", 420, 240, 420, 240 });
    myzel::testing::workbench::checkShell<TapEditor> (*bench.tap, { "Tap: window, theme and keys (the kit's shell)", "tap", 320, 140, 320, 140, false });
    myzel::testing::workbench::checkManualCard<SwitchEditor> (*bench.sw, { "Switch: the grown help card (F1)", "switch", params::match, params::trims[0],
                                                                           params::trims[0], params::match, {}, { { 700, 400 }, { 420, 240 } } });
    myzel::testing::workbench::checkStatusLink<SwitchEditor> (*bench.sw, { "Switch: the status line's Manual link, by hand", "switch", { 420, 240 },
                                                                           params::trims[0],
                                                                           [] (SwitchEditor& e) -> juce::Component& { return e.getStatusLine(); },
                                                                           [] (SwitchEditor& e) { return e.getStatusLine().manualLinkArea(); } });
    checkPlacementFreesHelp (*bench.sw);

    std::printf ("Windows\n");
    wb::userSettings::setWindowSize ({}, "tap");
    {
        SwitchEditor editor (*bench.sw);
        editor.performSettingsItem (wb::EditorShell::sizeItem + 2);
        check (wb::userSettings::windowSize ("switch") == juce::Rectangle<int> (700, 400) && wb::userSettings::windowSize ("tap").isEmpty()
                   && wb::userSettings::windowSize().isEmpty(),
               "Switch's size is kept under its own name");
    }
    {
        TapEditor editor (*bench.tap);
        editor.performSettingsItem (wb::EditorShell::sizeItem + 1);
        check (wb::userSettings::windowSize ("tap") == juce::Rectangle<int> (400, 176) && wb::userSettings::windowSize ("switch") == juce::Rectangle<int> (700, 400),
               "Tap's size is kept apart from Switch's");
    }

    wb::userSettings::setWindowSize ({ 420, 240 }, "switch");
    wb::userSettings::setWindowSize ({ 320, 140 }, "tap");
}

//==============================================================================
void checkLayout()
{
    std::printf ("Layout\n");
    Bench bench;
    SwitchEditor editor (*bench.sw);
    TapEditor tapEditor (*bench.tap);
    editor.setVisible (true);
    tapEditor.setVisible (true);

    auto switchFailures = 0, tapFailures = 0, sizes = 0;
    juce::String first;

    for (int w = 420; w <= 1260; w += 70)
        for (int h = 240; h <= 720; h += 40)
        {
            ++sizes;
            editor.setSize (w, h);
            const auto& l = editor.getLayout();
            const auto window = editor.getLocalBounds();
            const auto inner = window.reduced (12, 0);
            const auto where = juce::String (w) + " x " + juce::String (h);

            auto fail = [&] (const char* what)
            {
                if (switchFailures++ == 0)
                    first = where + ": " + what;
            };

            std::vector<juce::Rectangle<int>> parts { l.mix, l.matchTitle, l.trimTitle, l.placement };
            for (int k = 0; k < editor.shownReferences(); ++k)
                for (const auto& r : { l.references[k], l.matchValues[k], l.trims[k].withTrimmedLeft ((int) wb::ValueField::gap) })
                    parts.push_back (r);
            for (const auto& r : parts)
                if (! inner.contains (r))
                    fail ("a part leaves the window's margins");
            if (! l.status.contains (l.placement))
                fail ("Placement leaves the status line");

            const juce::Rectangle<int> panels[] { l.mix, l.references[0], l.references[1], l.references[2] };
            for (int a = 0; a < 4; ++a)
            {
                for (int b = a + 1; b < 4; ++b)
                    if (panels[a].intersects (panels[b]))
                        fail ("panels overlap");
                if (panels[a].getBottom() > l.controls.getY() || panels[a].getHeight() < 96 || std::abs (panels[a].getWidth() - l.mix.getWidth()) > 3)
                    fail ("the panels are unequal, shorter than 96 px or over the controls");
            }
            if (l.controls.getBottom() > l.status.getY())
                fail ("the controls run into the status line");

            // Each slot's figure and Trim stay under its panel; Match's and Trim's titles under Mix.
            for (int k = 0; k < editor.shownReferences(); ++k)
                if (l.matchValues[k].getX() < l.references[k].getX() || l.matchValues[k].getRight() > l.references[k].getRight()
                    || l.trims[k].getRight() > l.references[k].getRight() || ! l.controls.contains (l.trims[k]))
                    fail ("a slot's column leaves its panel's width");
            if (l.matchTitle.getRight() > l.mix.getRight() || l.trimTitle.getRight() > l.mix.getRight())
                fail ("Match's or Trim's title runs under a slot");

            // The widest figures, inside the panel's padding and the slot's column.
            juce::SharedResourcePointer<wb::Fonts> fonts;
            auto& panel = editor.getReferencePanel (2);
            const auto figure = wb::textWidth (fonts->mono (panel.numberSize()), wb::withMinus ("-99.9"));
            if (figure > (float) (panel.getWidth() - 2 * ui::ListenPanel::textInset) - 3.0f)
                fail ("the loudness figure does not fit its panel");

            const auto matchWidth = wb::textWidth (fonts->mono (editor.matchFontSize()), wb::withMinus ("-24.0 dB"));
            if (matchWidth > (float) l.matchValues[0].getWidth())
                fail ("the match figure does not fit");
        }

    check (switchFailures == 0, ("Switch: every part inside the window, no overlaps, the figures fit (" + juce::String (sizes) + " sizes"
                                 + (switchFailures > 0 ? ", first: " + first : juce::String()) + ")").toRawUTF8());

    for (int w = 320; w <= 960; w += 80)
        for (int h = 140; h <= 420; h += 35)
        {
            tapEditor.setSize (w, h);
            const auto& l = tapEditor.getLayout();
            const auto inner = tapEditor.getLocalBounds().reduced (12, 0);
            if (! inner.contains (l.name) || ! inner.contains (l.meter) || l.lamp.getBottom() > l.meter.getY()
                || l.header.getBottom() > l.name.getY())
                ++tapFailures;
        }
    check (tapFailures == 0, "Tap: the name, lamp and meter stay inside the window and apart, at every size");
}

//==============================================================================
void checkInteraction()
{
    std::printf ("Interaction\n");
    {
        SwitchProcessor fresh;
        SwitchEditor editor (fresh);
        frames (editor, 1);
        check (valueOf (fresh.getState(), params::match) < 0.5f && ! editor.getMatchSwitch().getToggleState(),
               "a new Switch opens with Match off");
    }

    Bench bench;
    auto& sw = *bench.sw;
    auto& state = sw.getState();
    TapProcessor second;
    sw.refreshLink();
    SwitchEditor editor (sw);
    editor.setVisible (true);
    frames (editor, 2);

    {
        GestureCount gestures (*state.getParameter (params::listen));
        editor.getReferencePanel (1).triggerClick();
        pump (20);
        check (valueOf (state, params::listen) > 0.5f && sw.getSelectedReference() == 1 && gestures.begins == 1 && gestures.ends == 1,
               "a click on Ref 2 listens to it, one host gesture on Listen");
        frames (editor, 1);
        check (editor.getReferencePanel (1).isActive() && ! editor.getReferencePanel (0).isActive() && ! editor.getMixPanel().isActive(),
               "the Ref 2 panel is lit, alone");

        editor.getReferencePanel (1).triggerClick();
        pump (20);
        check (valueOf (state, params::listen) > 0.5f && gestures.begins == 1, "a click on the lit panel changes nothing");

        editor.getReferencePanel (0).triggerClick();
        pump (20);
        check (valueOf (state, params::listen) > 0.5f && sw.getSelectedReference() == 0 && gestures.begins == 1,
               "from one slot to another, Listen stays on");

        editor.getMixPanel().triggerClick();
        pump (20);
        check (valueOf (state, params::listen) < 0.5f && sw.getSelectedReference() == 0, "a click on Mix goes back, the slot kept");
    }

    const juce::KeyPress left (juce::KeyPress::leftKey), right (juce::KeyPress::rightKey);
    auto release = [&] { editor.keyStateChanged (false); };
    const auto heard = [&] { return valueOf (state, params::listen) > 0.5f ? sw.getSelectedReference() + 1 : 0; };
    check (editor.keyPressed (right) && heard() == 1, "Right steps from Mix to Ref 1");
    check (editor.keyPressed (right) && heard() == 1, "held down, its repeats change nothing");
    release();
    check (editor.keyPressed (right) && heard() == 2, "pressed again, to Ref 2");
    release();
    check (editor.keyPressed (right) && heard() == 2, "Ref 3 holds no Tap: Right stays on Ref 2");
    release();
    check (editor.keyPressed (left) && heard() == 1, "Left steps back to Ref 1");
    release();
    check (editor.keyPressed (left) && heard() == 0, "and to the mix");
    release();
    check (editor.keyPressed (left) && heard() == 0, "and no further");
    release();
    check (! editor.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && heard() == 0,
           "Space is left to the host's transport");
    {
        auto& header = editor.getHeader();
        auto leaveArrows = true;
        for (auto* b : std::initializer_list<wb::HelpedButton*> { &editor.getMixPanel(), &editor.getReferencePanel (0),
                                                                       editor.getReferencePanel (0).getMenuButton(), &editor.getMatchSwitch(),
                                                                       &editor.getPlacementButton(), &header.getBypass(),
                                                                       &header.getSettings() })
            leaveArrows = leaveArrows && ! b->keyPressed (left) && ! b->keyPressed (right);
        pump (20);
        check (leaveArrows && valueOf (state, params::listen) < 0.5f && valueOf (state, params::match) > 0.5f
                   && valueOf (state, params::bypass) < 0.5f,
               "Switch's buttons leave the arrows to Listen (none clicks)");
    }

    editor.getMatchSwitch().triggerClick();
    pump (20);
    frames (editor, 1);
    check (valueOf (state, params::match) < 0.5f && ! editor.getMatchSwitch().getToggleState(), "the switch turns Match off");
    editor.getMatchSwitch().triggerClick();
    pump (20);
    frames (editor, 1);
    check (valueOf (state, params::match) > 0.5f && editor.getMatchSwitch().getToggleState(), "and on");

    tools::setParam (state, params::match, 0.0f);
    frames (editor, 1);
    check (! editor.getMatchSwitch().getToggleState(), "Match set by the host shows on the switch");
    tools::setParam (state, params::match, 1.0f);

    auto& trim = editor.getTrim (1);
    trim.openTextEntry();
    trim.commitEntryForTest (wb::withMinus ("-3"));
    check (std::abs (valueOf (state, params::trims[1]) + 3.0f) < 1.0e-4f && std::abs (valueOf (state, params::trims[0])) < 1.0e-6f,
           "Ref 2's Trim takes a typed -3, Ref 1's untouched");
    trim.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    trim.endBurst();
    check (std::abs (valueOf (state, params::trims[1]) + 2.9f) < 1.0e-4f, "an arrow key steps Trim by 0.1 dB");
    trim.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check (std::abs (valueOf (state, params::trims[1])) < 1.0e-6f, "Delete resets Trim to 0 dB");

    editor.getHeader().getBypass().triggerClick();
    pump (20);
    frames (editor, 1);
    check (valueOf (state, params::bypass) > 0.5f && editor.getHeader().getBypass().isOn(), "Bypass engages, in its caution colour");
    editor.getHeader().getBypass().triggerClick();
    pump (20);

    check (editor.getMixPanel().isToggleable() && editor.getReferencePanel (2).isToggleable() && editor.getMatchSwitch().isToggleable(),
           "the panels and Match's switch report on or off to accessibility");

    // Every help sentence shows whole in the status line of the smallest window: the whole line, which
    // Placement gives up while another control's help shows; Placement's own beside it; the manual's keycap after it.
    juce::SharedResourcePointer<wb::Fonts> fonts;
    juce::StringArray cut;
    for (const auto* id : { params::listen, params::reference, params::match, params::trims[0], params::bypass, "mix", "slot", "tap", "settings", "placement" })
    {
        const auto room = (float) (SwitchEditor::minWidth - 24) - (juce::String (id) == "placement" ? (float) editor.getPlacementButton().getWidth() + 8.0f : 0.0f)
                          - ui::LinkStatusLine::manualLinkWidth (false) - 12.0f;
        const auto h = editor.getController().help (id);
        if (wb::textWidth (fonts->sansSemiBold (wb::type::control), h.title) + 7.0f + wb::textWidth (fonts->sans (wb::type::control), h.text) > room)
            cut.add (id);
    }
    check (cut.isEmpty(), ("every help sentence fits the status line at 420 px, with the manual's keycap" + (cut.isEmpty() ? juce::String() : ": not " + cut.joinIntoString (", "))).toRawUTF8());

    // The manual link (common/DESIGN.md, Workbench, The manual card).
    {
        auto& line = editor.getStatusLine();
        auto& match = editor.getMatchSwitch();
        match.mouseEnter (makeEvent (match, match.getLocalBounds().toFloat().getCentre(), {}));
        frames (editor, 1);
        const auto linked = line.shown().manual && ! line.manualLinkArea().isEmpty();
        if (line.onManual != nullptr)
            line.onManual();
        const auto grown = editor.getManualHelp().isOpen() && editor.getManualHelp().source() == &match;
        editor.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        match.mouseExit (makeEvent (match, match.getLocalBounds().toFloat().getCentre(), {}));
        frames (editor, 60);
        check (linked && grown && ! line.shown().manual, "the status line ends a help with Manual › F1, and its click grows the card");

        juce::StringArray urls;
        editor.getManualCard().openUrl = [&urls] (const juce::String& u) { urls.add (u); };
        editor.performSettingsItem (wb::EditorShell::helpItem);
        auto& link = editor.getDialog().getLink();
        const auto offered = editor.getDialog().isOpen() && link.isVisible();
        link.triggerClick();
        pump (30);
        check (offered && ! editor.getDialog().isOpen() && urls.size() == 1 && urls[0].endsWith ("MANUAL.md"),
               "⚙ › Help offers Manual ↗, the manual's top online");
        editor.getManualCard().openUrl = nullptr;
    }
}

//==============================================================================
void checkReference()
{
    std::printf ("Reference and status\n");

    {
        Bench bench (false, true);
        SwitchEditor editor (*bench.sw);
        frames (editor, 2);
        check (editor.getReferencePanel (0).shown().note == "No Tap" && editor.getStatusLine().shown().title == "No Tap",
               "no Tap running: the panel and the status say so");
        check (menuTexts (editor.referenceMenu (0)) == juce::StringArray ("No Tap is running", "No Tap"), "and the menu offers nothing to choose");
        check (editor.matchText (0) == juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")), "nothing measured: no match figure");
    }

    Bench bench;
    auto& sw = *bench.sw;
    SwitchEditor editor (sw);
    frames (editor, 2);
    check (editor.getStatusLine().shown().title == "No signal" && ! editor.getStatusLine().shown().lit,
           "a Tap that has not run: No signal, the lamp hollow");
    check (editor.getReferencePanel (0).shown().note == "Reference" && editor.getReferencePanel (1).shown().note == "No Tap",
           "the only Tap fills Ref 1, by its name; Ref 2 says No Tap");

    bench.play (4.0);
    frames (editor, 2);
    const auto& shown = editor.getStatusLine().shown();
    check (shown.title == "Linked" && shown.lit && shown.text.contains ("Reference"), "linked once it plays: the lamp lit, the name");

    const auto matchDb = sw.getReadouts().references[0].matchDb.load();
    check (editor.matchShownApplied() && editor.matchText (0).contains (juce::String (std::abs (matchDb), 1)), "the match figure, applied");
    check (editor.getReferencePanel (0).shown().lit, "Ref 1's lamp lit");
    check (editor.getMixPanel().shown().loudness.isNotEmpty() && editor.getReferencePanel (0).shown().loudness.isNotEmpty(),
           "both panels show their loudness");

    tools::setParam (sw.getState(), params::match, 0.0f);
    bench.play (0.2);
    frames (editor, 1);
    check (! editor.matchShownApplied() && editor.matchText (0).contains (juce::String (std::abs (sw.getReadouts().references[0].matchDb.load()), 1))
               && std::abs (sw.getReadouts().references[0].matchDb.load()) > 1.0f,
           "Match off still shows the difference, as not applied");
    tools::setParam (sw.getState(), params::match, 1.0f);

    // A second Tap with the same name: the menu tells them apart; choosing one stores its link ID.
    // A second Tap with the same name fills Ref 2; the menus tell them apart and say where each is.
    TapProcessor second;
    second.prepareToPlay (Bench::rate, Bench::block);
    sw.refreshLink();
    editor.refreshTaps();
    check (sw.getReferenceId (1) == second.getLinkId(), "a second Tap fills the empty Ref 2");
    const auto texts = menuTexts (editor.referenceMenu (0));
    check (texts == juce::StringArray ("Reference", "Reference (2) (in Ref 2)", "No Tap"), ("two Taps of one name: " + texts.joinIntoString (", ")).toRawUTF8());
    check (menuItemTicked (editor.referenceMenu (0), 1) == 1 && menuItemTicked (editor.referenceMenu (0), 2) == 0, "Ref 1's Tap is ticked");

    editor.performReferenceItem (0, 2);
    check (sw.getReferenceId (0) == second.getLinkId(), "choosing the second for Ref 1 stores its link ID");
    check (menuItemTicked (editor.referenceMenu (0), 2) == 1, "and ticks it");
    check (sw.getReferenceId (1).isEmpty(), "it leaves Ref 2, which stays empty");
    bench.play (0.05);
    frames (editor, 1);
    const juce::String dash (juce::CharPointer_UTF8 ("\xe2\x80\x94"));
    check (editor.matchText (0) == dash && editor.matchText (1) == dash, "a new Tap and an emptied slot show a dash for the match, not the old Tap's");

    second.setTapName ("Album master");
    editor.refreshTaps();
    frames (editor, 1);
    check (editor.getReferencePanel (0).shown().note == "Album master", "a renamed Tap shows its new name");

    editor.performReferenceItem (0, 1);
    editor.performReferenceItem (1, 2);
    check (sw.getReferenceId (0) == bench.tap->getLinkId() && sw.getReferenceId (1) == second.getLinkId(), "and back, one Tap a slot");
    editor.performReferenceItem (1, SwitchEditor::emptyItem);
    sw.refreshLink();
    frames (editor, 1);
    check (sw.getReferenceId (1).isEmpty() && editor.getReferencePanel (1).shown().note == "No Tap", "No Tap empties a slot, and it stays empty");
    check (menuItemTicked (editor.referenceMenu (1), SwitchEditor::emptyItem) == 1, "the menu ticks No Tap");

    // Rendering: the mix is passed whatever Listen says.
    tools::setParam (sw.getState(), params::listen, 1.0f);
    sw.setNonRealtime (true);
    bench.play (0.1);
    frames (editor, 1);
    check (editor.getStatusLine().shown().title == "Rendering", "an offline render says so");
    sw.setNonRealtime (false);
    tools::setParam (sw.getState(), params::listen, 0.0f);

    // Placement: the button at the status line's right end names it, its menu changes it; the session keeps it.
    check (editor.getPlacementButton().shownText() == "Master bus" && menuItemTicked (editor.placementMenu(), SwitchEditor::masterBusItem) == 1
               && menuItemTicked (editor.placementMenu(), SwitchEditor::anyTrackItem) == 0 && sw.getLatencySamples() == 0,
           "Placement: the button says Master bus, its menu ticks it, no latency");
    check (! menuTexts (editor.settingsMenu()).joinIntoString ("|").contains ("track"), "and the settings menu keeps to theme, size and help");
    check (menuTexts (editor.placementMenu()).contains ("Any track, +20 ms latency"), "Any track names its delay");
    {
        const auto& l = editor.getLayout();
        const auto b = editor.getPlacementButton().getBounds();
        check (l.status.contains (b) && b.getRight() == l.status.getRight() - 12, "the button sits inside the status line, 12 px from the edge");
    }
    editor.performPlacementItem (SwitchEditor::anyTrackItem);
    bench.play (0.1);
    frames (editor, 1);
    check (sw.isAnyTrack() && sw.getLatencySamples() == 960 && menuItemTicked (editor.placementMenu(), SwitchEditor::anyTrackItem) == 1,
           "choosing Any track reports 20 ms of latency and ticks it");
    check (editor.getPlacementButton().shownText() == "Any track +20 ms", "the button says so");
    check (stateXml (sw).contains ("anyTrack=\"1\""), "and the session keeps it");
    sw.setAnyTrack (false);
    bench.play (0.1);
    frames (editor, 1);
    check (! sw.isAnyTrack() && sw.getLatencySamples() == 0 && editor.getPlacementButton().shownText() == "Master bus",
           "a change from outside the editor (a session) reaches the button");

    // Switch running before its Tap (two plain tracks): Tap late, pointing at Any track.
    bench.playSwitchFirst (0.5);
    frames (editor, 1);
    {
        const auto& late = editor.getStatusLine().shown();
        check (late.title == "Tap late" && late.text.contains ("Any track") && late.lamp && ! late.lit,
               "Switch ahead of its Tap: Tap late, the lamp hollow, Any track named");
        const auto room = (float) (SwitchEditor::minWidth - 24 - editor.getPlacementButton().getWidth() - 8) - 14.0f;
        juce::SharedResourcePointer<wb::Fonts> fonts;
        check (wb::textWidth (fonts->sansSemiBold (wb::type::control), late.title) + 7.0f + wb::textWidth (fonts->sans (wb::type::control), late.text) <= room,
               "and the line fits at 420 px");
    }
    editor.performPlacementItem (SwitchEditor::anyTrackItem);
    bench.playSwitchFirst (0.5);
    juce::Thread::sleep (1100);
    bench.playSwitchFirst (0.2);
    frames (editor, 1);
    check (editor.getStatusLine().shown().title == "Linked", "with Any track, the same order plays: Linked");
    editor.performPlacementItem (SwitchEditor::masterBusItem);
    bench.play (0.1);

    // Help under the pointer takes the status line, and gives it back.
    auto& m = editor.getMatchSwitch();
    m.mouseEnter (makeEvent (m, m.getLocalBounds().toFloat().getCentre(), {}));
    check (editor.getStatusLine().shown().title == "Match" && ! editor.getStatusLine().shown().lamp, "hovering Match explains it");
    check (! editor.getPlacementButton().isVisible(), "and Placement gives it the whole line");
    m.mouseExit (makeEvent (m, {}, {}));
    bench.play (0.1);
    frames (editor, 60);    // the help lingers a moment, so the line's Manual link can be reached
    check (editor.getStatusLine().shown().title == "Linked" && editor.getPlacementButton().isVisible(), "leaving it, the link's state and Placement are back");
    {
        auto& pb = editor.getPlacementButton();
        pb.mouseEnter (makeEvent (pb, pb.getLocalBounds().toFloat().getCentre(), {}));
        check (editor.getStatusLine().shown().title == "Placement" && pb.isVisible(), "hovering Placement explains it, and it stays");
        pb.mouseExit (makeEvent (pb, {}, {}));
    }
}

//==============================================================================
void checkSlots()
{
    std::printf ("Slots\n");
    wb::userSettings::setWindowSize ({ 420, 240 }, "switch");
    Bench bench;
    auto& sw = *bench.sw;
    SwitchEditor editor (sw);
    editor.setVisible (true);
    frames (editor, 2);
    const auto panel = editor.getLayout().mix.getWidth();
    check (editor.shownReferences() == 3 && editor.getWidth() == 420 && ! editor.getReferencePanel (3).isVisible(),
           "room for three slots in the 420 px window, the fourth hidden");

    std::vector<std::unique_ptr<TapProcessor>> more;
    for (int i = 0; i < 3; ++i)
        more.push_back (std::make_unique<TapProcessor>());
    sw.refreshLink();
    frames (editor, 1);
    check (editor.shownReferences() == 4 && sw.getReferenceId (3) == more.back()->getLinkId() && editor.getWidth() == 420 + panel + 8
               && editor.getLayout().mix.getWidth() == panel && editor.getLayout().references[3].getWidth() >= panel
               && editor.getReferencePanel (3).isVisible() && editor.getTrim (3).isVisible(),
           "a fourth Tap widens the window by one panel; the panels keep their width");
    check (editor.getConstrainer() != nullptr && editor.getConstrainer()->getMinimumWidth() == 420 + panel + 8,
           "and the smallest window holds the four");

    editor.performSettingsItem (wb::EditorShell::sizeItem + 1);
    const auto mediumPanel = (560 - 24 - 3 * 8) / 4;
    check (editor.getWidth() == 560 + mediumPanel + 8 && editor.getHeight() == 320
               && wb::userSettings::windowSize ("switch") == juce::Rectangle<int> (560, 320)
               && menuItemTicked (editor.settingsMenu(), wb::EditorShell::sizeItem + 1) == 1,
           "Window size M: 560 for three slots plus the fourth; the stored size and the tick leave it out");

    sw.setReferenceId (3, {});
    frames (editor, 1);
    check (editor.shownReferences() == 3 && editor.getWidth() == 560 && ! editor.getReferencePanel (3).isVisible(),
           "emptied, the fourth slot goes and the window narrows again");

    for (int i = 0; i < 12; ++i)
        more.push_back (std::make_unique<TapProcessor>());
    sw.setReferenceId (3, more[2]->getLinkId());
    sw.refreshLink();
    frames (editor, 1);
    {
        const auto& l = editor.getLayout();
        auto equal = true;
        for (int k = 0; k < SwitchEditor::numReferences; ++k)
            equal = equal && l.references[k].getWidth() >= mediumPanel && l.references[k].getWidth() <= mediumPanel + 15
                 && l.trims[k].getRight() <= l.references[k].getRight() && editor.getReferencePanel (k).isVisible();
        check (editor.shownReferences() == 16 && editor.getWidth() == 560 + 13 * (mediumPanel + 8) && equal,
               "sixteen Taps, sixteen slots of one width, each with its Trim");
    }

    // The arrows reach the sixteenth.
    for (int i = 0; i < 20; ++i)
    {
        editor.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        editor.keyStateChanged (false);
    }
    check (sw.getSelectedReference() == 15 && valueOf (sw.getState(), params::listen) > 0.5f, "Right steps all the way to Ref 16");
    tools::setParam (sw.getState(), params::listen, 0.0f);
    wb::userSettings::setWindowSize ({ 420, 240 }, "switch");
}

//==============================================================================
void checkTap()
{
    std::printf ("Tap\n");
    Bench bench (true, false);
    auto& tap = *bench.tap;
    TapEditor editor (tap);
    editor.setVisible (true);
    frames (editor, 2);

    check (editor.getNameField().getText() == "Reference", "the field shows the Tap's name");

    {
        juce::StringArray urls;
        editor.getManualCard().openUrl = [&urls] (const juce::String& u) { urls.add (u); };
        auto& settings = editor.getHeader().getSettings();
        editor.showHelp (&settings, settings.getHelp(), false);
        const auto f1 = editor.keyPressed (juce::KeyPress (juce::KeyPress::F1Key));
        juce::PopupMenu menu;
        check (! f1 && ! editor.getManualHelp().isOpen() && ! wb::addManualItem (menu, settings, settings.getHelp()),
               "Tap has no grown card: F1 is the host's, no menu offers the card");
        editor.hideHelp (&settings, false);
        const auto offered = myzel::testing::workbench::detail::ticked (editor.settingsMenu(), wb::EditorShell::manualItem) == 0;
        editor.performSettingsItem (wb::EditorShell::manualItem);
        check (offered && urls.size() == 1 && urls[0].endsWith ("#calcite-tap"), (juce::String::fromUTF8 ("⚙ › Manual ↗ opens Tap's section online: ") + urls.joinIntoString (", ")).toRawUTF8());
        editor.getManualCard().openUrl = nullptr;
    }
    check (editor.lampTitle() == "Waiting", "no Switch: Waiting");

    auto& field = editor.getNameField();
    auto type = [&] (const juce::String& text)
    {
        field.setText (text, true);
        pump (20);
    };
    type ("Album master");
    field.onReturnKey();
    check (tap.getTapName() == "Album master", "Return stores a typed name");

    type ("   ");
    field.onReturnKey();
    check (tap.getTapName() == "Reference" && field.getText() == "Reference", "an empty name falls back to Reference");

    type ("Something");
    field.onEscapeKey();
    check (tap.getTapName() == "Reference" && field.getText() == "Reference", "Escape leaves the name as it was");

    editor.addToDesktop (0);
    for (const auto* key : { "Return", "Escape" })
    {
        field.grabKeyboardFocus();
        const auto typing = field.hasKeyboardFocus (false);
        juce::String (key) == "Return" ? field.onReturnKey() : field.onEscapeKey();
        check (typing && editor.hasKeyboardFocus (false), (juce::String (key) + " leaves the field to the editor").toRawUTF8());
    }
    editor.removeFromDesktop();

    tap.setTapName ("From a session");
    frames (editor, 1);
    check (field.getText() == "From a session", "a name restored by the host shows in the field");
    field.onFocusLost();
    check (tap.getTapName() == "From a session", "leaving the field untouched keeps the restored name");

    {
        TapEditor closing (tap);
        auto& f = closing.getNameField();
        f.setText ("Typed, never confirmed", true);
        pump (20);
    }
    check (tap.getTapName() == "Typed, never confirmed", "a name typed and not confirmed is kept when the window closes");
    tap.setTapName ("From a session");
    frames (editor, 1);

    SwitchProcessor sw;
    sw.prepareToPlay (Bench::rate, Bench::block);
    sw.refreshLink();
    juce::AudioBuffer<float> buffer (2, Bench::block);
    juce::MidiBuffer midi;
    for (int b = 0; b < 20; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < Bench::block; ++i)
                buffer.setSample (ch, i, (i % 2 == 0 ? 0.5f : -0.5f));
        tap.processBlock (buffer, midi);
        buffer.clear();
        sw.processBlock (buffer, midi);
    }
    frames (editor, 1);
    check (editor.lampTitle() == "Linked", "a Switch reading it: Linked");
    check (std::abs (editor.shownPeakDb (0) + 6.02f) < 0.2f && std::abs (editor.shownPeakDb (1) + 6.02f) < 0.2f,
           "the meter's peak reads the -6 dBFS sent");
    for (int i = 0; i < 90; ++i)
        frames (editor, 1);
    check (std::abs (editor.shownRmsDb (0) + 6.02f) < 0.3f, "its RMS settles on the -6 dB sent, frames without a block included");
    tap.takeSendLevels();

    for (int i = 0; i < 120; ++i)
        frames (editor, 1);
    check (editor.shownPeakDb (0) <= TapEditor::meterFloorDb + 0.01f, "with nothing sent the peak falls to the floor");
}

//==============================================================================
void checkThemeAndContrast()
{
    std::printf ("Theme and contrast\n");
    Bench bench;
    SwitchEditor editor (*bench.sw);
    TapEditor tapEditor (*bench.tap);

    editor.performSettingsItem (wb::EditorShell::themeItem + (int) wb::ThemeChoice::light);
    check (wb::userSettings::theme() == wb::ThemeChoice::light && wb::theme::currentName() == wb::ThemeName::light,
           "Light from Switch's menu");
    check (menuItemTicked (tapEditor.settingsMenu(), wb::EditorShell::themeItem + (int) wb::ThemeChoice::light) == 1, "and Tap's menu ticks it");
    tapEditor.performSettingsItem (wb::EditorShell::themeItem + (int) wb::ThemeChoice::dark);
    check (wb::theme::currentName() == wb::ThemeName::dark, "Dark from Tap's");

    // The other plugin is another binary: its choice arrives only through the settings file.
    wb::userSettings::setTheme (wb::ThemeChoice::light);
    for (int i = 0; i < 70; ++i)
        frames (tapEditor, 1);
    check (wb::theme::currentName() == wb::ThemeName::light, "a theme the other plugin chose reaches an open window within a second");
    wb::userSettings::setTheme (wb::ThemeChoice::dark);
    for (int i = 0; i < 70; ++i)
        frames (editor, 1);

    const auto& brand = wb::brand();
    check (brand.name == "Calcite", "one brand, Calcite, for both");

    // Every pairing the two editors draw is one of the lane palette's.
    myzel::testing::workbench::checkContrast ([] (const wb::Tokens&) { return std::vector<wb::theme::ContrastPair>(); });
}

//==============================================================================
void checkLifetime()
{
    std::printf ("Lifetime\n");
    Bench bench;
    for (int i = 0; i < 4; ++i)
    {
        auto a = std::unique_ptr<juce::AudioProcessorEditor> (bench.sw->createEditorAndMakeActive());
        auto b = std::unique_ptr<juce::AudioProcessorEditor> (bench.tap->createEditorAndMakeActive());
        a->setVisible (true);
        b->setVisible (true);
        bench.play (0.05);
        bench.sw->editorBeingDeleted (a.get());
        bench.tap->editorBeingDeleted (b.get());
    }
    {
        // A host closes a showing editor with Trim in focus (JUCE's VST3 removed()).
        auto closing = std::unique_ptr<juce::AudioProcessorEditor> (bench.sw->createEditorAndMakeActive());
        closing->addToDesktop (0);
        closing->setVisible (true);
        auto& trim = dynamic_cast<SwitchEditor&> (*closing).getTrim (0);
        trim.grabKeyboardFocus();
        const auto focused = trim.hasKeyboardFocus (false);
        bench.sw->editorBeingDeleted (closing.get());
        closing.reset();
        check (focused && juce::Component::getCurrentlyFocusedComponent() == nullptr,
               "Switch on the desktop closes with Trim in keyboard focus, and the focus goes with it");
    }
    check (dynamic_cast<SwitchEditor*> (std::unique_ptr<juce::AudioProcessorEditor> (bench.sw->createEditor()).get()) != nullptr
               && dynamic_cast<TapEditor*> (std::unique_ptr<juce::AudioProcessorEditor> (bench.tap->createEditor()).get()) != nullptr,
           "both plugins open their workbench editors, again and again, between blocks");
}

} // namespace

int runUiSelfTest (const myzel::testing::ScratchSession&)
{
    failures = 0;

    checkWindows();
    checkLayout();
    checkInteraction();
    checkReference();
    checkSlots();
    checkTap();
    checkThemeAndContrast();
    checkLifetime();

    std::printf ("%s: %d failure%s\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures;
}

} // namespace calcite::tools
