#include "SelfTest.h"

#include "OnePointer.h"
#include "Programme.h"
#include "Registry.h"

#include "common/testing/UiTestKit.h"
#include "common/testing/WorkbenchSelfTest.h"
#include "common/ui/workbench/UserSettings.h"
#include "formats/AgateDocument.h"
#include "plugin/Parameters.h"
#include "plugin/Presets.h"
#include "ui/Help.h"
#include "ui/UiState.h"

#include <algorithm>

namespace
{
using namespace agate;
using namespace agate::snapshot;
namespace uistate = agate::ui::uistate;

bool same (float a, float b, float tolerance = 1.0e-4f) { return std::abs (a - b) <= tolerance; }

/** An instrument edit applies once the host has placed its samples: service it, then let the model read it. */
void waitUntilSettledFor (Rig& rig)
{
    auto& host = rig.processor().getInstrumentHost();
    for (int i = 0; i < 2000 && ! host.isSettled(); ++i)
    {
        host.service();
        juce::Thread::sleep (1);
    }
    Rig::pump (10);
    rig.frames (2);
}

juce::String sizeText (int w, int h) { return juce::String (w) + " x " + juce::String (h); }

/** Every component under `root` that takes keyboard focus or reports help, shown or not. */
void collect (juce::Component& root, std::vector<juce::Component*>& out)
{
    for (auto* c : root.getChildren())
    {
        if (c->getWantsKeyboardFocus() || dynamic_cast<wb::Control*> (c) != nullptr || dynamic_cast<wb::HelpedButton*> (c) != nullptr)
            out.push_back (c);
        collect (*c, out);
    }
}

const wb::HelpText* helpOf (const juce::Component* c)
{
    if (auto* control = dynamic_cast<const wb::Control*> (c))
        return &control->getHelp();
    if (auto* button = dynamic_cast<const wb::HelpedButton*> (c))
        return &button->getHelp();
    return nullptr;
}

/** One sentence: ends with a full stop and has no second sentence inside. */
bool oneSentence (const juce::String& text)
{
    const auto t = text.trim();
    if (! t.endsWithChar ('.'))
        return false;
    const auto body = t.dropLastCharacters (1);
    return ! body.contains (". ") && ! body.contains ("! ") && ! body.contains ("? ");
}

//==============================================================================
void checkLayout()
{
    std::printf ("Layout (DESIGN.md, Layout: the mocks' sizes at the default, tiling, the compact breakpoint, eight sizes)\n");

    {
        Rig rig;
        const auto& l = rig.editor().getLayout();
        check (l.header.getHeight() == 44 && l.toolbar.getHeight() == 32 && l.display.getHeight() == 488 && l.controlBar.getHeight() == 128
                   && l.status.getHeight() == 28,
               "at 1200 x 720 the mocks' heights: header 44, toolbar 32, display 488, control bar 128, status 28 (display "
                   + juce::String (l.display.getHeight()) + ")");
        check (l.rightColumn.getWidth() == 280, "the Groups sidebar is 280 wide at the default (" + juce::String (l.rightColumn.getWidth()) + ")");
        check (l.keyboard.getHeight() == ui::KeyboardStrip::height && l.keyboard.getBottom() == l.display.getBottom(),
               "the Map shows the keyboard strip, 44 high, at the display's foot");
        check (l.keyboardGutter.getX() == l.view.getX() && l.keyboard.getX() == l.view.getX() + rig.editor().activeView().keyboardInset()
                   && l.keyboard.getRight() == l.view.getRight() && l.keyboardGutter.getRight() == l.keyboard.getX(),
               "the strip starts at the view's keyboard inset and ends with the view (" + juce::String (l.keyboard.getX()) + ")");

        rig.model().setUiValue (uistate::sidebarMode, "browser");
        rig.frames (2);
        check (rig.editor().getLayout().rightColumn.getWidth() == 360, "the browser takes 360 (" + juce::String (rig.editor().getLayout().rightColumn.getWidth()) + ")");
        rig.model().setUiValue (uistate::sidebarOpen, false);
        rig.frames (2);
        check (rig.editor().getLayout().rightColumn.isEmpty() && rig.editor().getLayout().view.getRight() == rig.editor().getWidth(),
               "the sidebar toggle closes the right column and the view takes the width");
        rig.model().setUiValue (uistate::sidebarOpen, true);
        rig.model().setUiValue (uistate::sidebarMode, "groups");
        rig.model().setUiValue (uistate::advancedOpen, true);
        rig.frames (2);
        const auto& open = rig.editor().getLayout();
        check (open.advanced.getHeight() == ui::AdvancedRow::height && open.advanced.getBottom() == open.controlBar.getY(),
               "More opens the Advanced row over the control bar, from the display");
        rig.model().setUiValue (uistate::advancedOpen, false);
        rig.frames (2);
    }

    const std::pair<int, int> sizes[] { { 960, 600 }, { 1000, 600 }, { 1000, 639 }, { 1200, 720 }, { 1440, 864 }, { 1680, 1008 }, { 1920, 700 }, { 3840, 2400 } };
    for (const auto& [w, h] : sizes)
    {
        for (const auto advanced : { false, true })
        {
            wb::userSettings::setWindowSize ({ w, h });
            Rig rig (w, h);
            rig.model().setUiValue (uistate::advancedOpen, advanced);
            rig.frames (2);
            auto& e = rig.editor();
            const auto& l = e.getLayout();
            const auto bounds = e.getLocalBounds();

            const auto tiles = l.header.getHeight() + l.toolbar.getHeight() + l.display.getHeight() + l.advanced.getHeight()
                               + l.controlBar.getHeight() + l.status.getHeight();
            auto ok = tiles == h && l.compact == (h < AgateEditor::compactHeight) && l.view.getHeight() >= 160 && l.view.getWidth() >= 400;

            // Every shown control inside the window, and the parts' controls inside their part.
            juce::StringArray outside;
            for (auto* part : std::initializer_list<juce::Component*> { &e.getHeader(), &e.getToolbar(), &e.getControlBar(), &e.getAdvanced() })
            {
                if (! part->isVisible())
                    continue;
                if (! bounds.contains (part->getBounds()))
                    outside.add (part->getTitle().isNotEmpty() ? part->getTitle() : juce::String ("a part"));
                for (auto* c : part->getChildren())
                    if (c->isVisible() && ! part->getLocalBounds().contains (c->getBounds()))
                        outside.add (c->getTitle().isNotEmpty() ? c->getTitle() : c->getName());
            }

            // The control bar's controls never overlap.
            auto& bar = e.getControlBar();
            juce::StringArray overlaps;
            const auto children = bar.getChildren();
            for (int i = 0; i < children.size(); ++i)
                for (int j = i + 1; j < children.size(); ++j)
                    if (children[i]->isVisible() && children[j]->isVisible() && children[i]->getBounds().intersects (children[j]->getBounds()))
                        overlaps.add (children[i]->getTitle() + "/" + children[j]->getTitle());

            check (ok && outside.isEmpty() && overlaps.isEmpty(),
                   sizeText (w, h) + (advanced ? " with Advanced" : "") + ": the parts tile the window"
                       + (l.compact ? " (compact)" : "") + ", every control inside its part, none overlapping"
                       + (outside.isEmpty() ? juce::String() : "; outside: " + outside.joinIntoString (", "))
                       + (overlaps.isEmpty() ? juce::String() : "; overlapping: " + overlaps.joinIntoString (", ")));
        }
    }
    wb::userSettings::setWindowSize ({ AgateEditor::defaultWidth, AgateEditor::defaultHeight });
}

//==============================================================================
void checkHelp()
{
    std::printf ("Help (every control names itself and says what it does in one sentence; no ID twice)\n");

    const auto duplicates = ui::duplicateHelpIds();
    check (duplicates.isEmpty(), "no help ID is given by two tables" + (duplicates.isEmpty() ? juce::String() : ": " + duplicates.joinIntoString (", ")));

    juce::StringArray bad;
    for (const auto* table : ui::helpTables())
        for (const auto& entry : table->entries())
            if (juce::String::fromUTF8 (entry.title).isEmpty() || ! oneSentence (juce::String::fromUTF8 (entry.text)))
                bad.add (juce::String (table->owner()) + ":" + entry.id);
    check (bad.isEmpty(), "every entry has a name and one sentence (" + juce::String (ui::helpIds().size()) + " IDs)"
                              + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));

    Rig rig;
    auto& e = rig.editor();
    for (const auto scope : { engine::UiScope::instrument, engine::UiScope::group, engine::UiScope::zone })
    {
        rig.model().selectZones ({ "z00000004" });
        rig.model().setScope (scope);
        rig.model().setUiValue (uistate::advancedOpen, true);
        rig.frames (2);

        std::vector<juce::Component*> controls;
        collect (e, controls);
        juce::StringArray missing;
        for (auto* c : controls)
        {
            if (! c->isShowing() || c == &e.getHeader().getBypass())
                continue;
            const auto* h = helpOf (c);
            if (h == nullptr)
                continue;
            if (h->title.isEmpty() || h->text.isEmpty() || c->getTitle().isEmpty())
                missing.add (c->getTitle().isNotEmpty() ? c->getTitle() : c->getName().isNotEmpty() ? c->getName() : juce::String ("unnamed"));
        }
        check (missing.isEmpty(), juce::String ("at ") + ui::uistate::toString (scope) + " scope every shown control has a title and help"
                                      + (missing.isEmpty() ? juce::String() : ": " + missing.joinIntoString (", ")));
    }

    rig.model().setScope (engine::UiScope::instrument);
    rig.frames (2);
    e.showHelp (&e.getControlBar().getCutoff(), e.getControlBar().getCutoff().getHelp(), false);
    rig.frames (2);
    check (e.getStatusLine().shownHelp().title == "Cutoff", "the status line shows the help under the pointer (" + e.getStatusLine().shownHelp().title + ")");
    check (e.getStatusLine().shownSummary().contains ("underrun") && e.getStatusLine().shownSummary().contains ("samples found"),
           "its right side: quality, underruns, samples (" + e.getStatusLine().shownSummary() + ")");
    e.hideHelp (&e.getControlBar().getCutoff(), false);

    check (e.getController().help ("latency").title == "Voices and memory" && e.getHeader().getLatency().isVisible()
               && ! e.getHeader().getBypass().isVisible(),
           "the header shows voices and memory where the kit has latency, and no Bypass");
    const auto readout = e.getController().voicesText (23, 64, (std::int64_t) 412 * 1024 * 1024);
    check (readout == juce::String::fromUTF8 ("23 / 64 \xc2\xb7 412 MB"), "the read-out reads " + readout);
}

//==============================================================================
void checkUndo()
{
    std::printf ("Undo (one history: parameter gestures and instrument edits in the order made, DESIGN.md, Undo)\n");
    Rig rig;
    auto& e = rig.editor();
    auto& c = e.getController();
    auto& m = rig.model();
    auto& history = rig.processor().getUndoManager();
    history.clearUndoHistory();

    const auto volume0 = c.normalised (params::volume);
    c.setNormalised (params::volume, 0.3f);
    m.selectZones ({ "z00000004" });
    m.setScope (engine::UiScope::zone);
    const auto zoneEdited = m.edit ("Set zone level", [] (engine::Instrument& i)
    {
        for (auto& g : i.groups)
            for (auto& z : g.zones)
                if (z.id == "z00000004")
                    z.levelDb = -7.0f;
    });
    const auto tune0 = c.normalised (params::tune);
    c.setNormalised (params::tune, 0.75f);
    Rig::pump (20);
    rig.frames (2);

    const auto zoneLevel = [&] { return m.findZone ("z00000004").second->levelDb; };
    check (zoneEdited && same (zoneLevel(), -7.0f) && history.canUndo(), "a parameter, a zone edit, a parameter: three steps");

    c.undo();
    rig.frames (1);
    const auto afterOne = same (c.normalised (params::tune), tune0) && same (zoneLevel(), -7.0f);
    c.undo();
    waitUntilSettledFor (rig);
    const auto afterTwo = same (zoneLevel(), 0.0f) && ! same (c.normalised (params::volume), volume0);
    c.undo();
    rig.frames (1);
    const auto afterThree = same (c.normalised (params::volume), volume0);
    check (afterOne && afterTwo && afterThree, "undo takes them back newest first, whichever kind");

    c.redo();
    c.redo();
    waitUntilSettledFor (rig);
    c.redo();
    rig.frames (1);
    check (same (c.normalised (params::volume), 0.3f) && same (zoneLevel(), -7.0f) && same (c.normalised (params::tune), 0.75f),
           "redo does them again in order");

    // The scope is the zone: its pan reads back what the field shows, and a side in front.
    auto& panField = rig.editor().getAdvanced().getPan();
    const auto typedPan = [&] (const char* text)
    {
        panField.getBinding().setFromText (text);
        rig.frames (1);
        return m.findZone ("z00000004").second->pan;
    };
    check (same (typedPan ("25"), 0.25f) && same (typedPan ("25 L"), -0.25f) && same (typedPan (panField.getBinding().text().toRawUTF8()), -0.25f)
               && same (typedPan ("R 40"), 0.4f) && same (typedPan ("loud"), 0.4f) && same (typedPan ("C"), 0.0f),
           "a typed pan at the zone's scope is a side and a percentage");

    // A drag on instrument data: one step however many moves, and it shows as it goes.
    history.clearUndoHistory();
    auto& fine = e.getControlBar().getPitch();
    check (fine.getLabel() == "Fine", "at Zone scope Pitch edits the zone's Fine");
    fine.getBinding().begin();
    for (int i = 1; i <= 5; ++i)
    {
        fine.getBinding().setPosition (0.5f + 0.05f * (float) i);
        rig.frames (1);
    }
    fine.getBinding().end();
    Rig::pump (20);
    const auto fineNow = m.findZone ("z00000004").second->fineTune;
    check (fineNow > 20.0f && history.canUndo() && ! history.canRedo(), "a drag on Fine is one step (" + juce::String (fineNow, 1) + " ct)");
    c.undo();
    waitUntilSettledFor (rig);
    check (same (m.findZone ("z00000004").second->fineTune, 0.0f) && ! c.canUndo(), "one undo takes the whole drag back");

    // UI state is never a step.
    history.clearUndoHistory();
    m.setView (engine::UiView::wave);
    m.setScope (engine::UiScope::group);
    m.selectGroups ({ "g00000003" });
    rig.frames (2);
    check (! history.canUndo(), "tabs, scope and selection are not undo steps");
    m.setView (engine::UiView::map);

    // A document load clears the history, the globals' gestures it sets included (Settled 34).
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("agate-undo-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()) + ".agate");
    check (rig.processor().saveInstrumentFile (file).wasOk(), "the instrument saves");
    m.edit ("Rename group", [] (engine::Instrument& i) { i.groups[0].name = "Changed"; });
    c.setNormalised (params::volume, 0.6f);
    check (history.canUndo(), "an edit and a parameter after the save are steps");
    rig.processor().openInstrument (file);
    auto& manager = rig.processor().getPresets().manager();
    for (int i = 0; i < 5000 && manager.isLoading(); ++i)
    {
        manager.deliverPendingLoads();
        juce::Thread::sleep (1);
    }
    waitUntilSettledFor (rig);
    check (! history.canUndo() && ! history.canRedo() && m.instrument().groups[0].name == "Ensemble",
           "opening an instrument leaves no step before it (" + history.getUndoDescription() + ")");
    file.deleteFile();
}

//==============================================================================
void checkScopes()
{
    std::printf ("Control bar (Edit at: the parameters at Instrument, the selection's offsets at Group and Zone)\n");
    Rig rig;
    auto& e = rig.editor();
    auto& m = rig.model();
    auto& bar = e.getControlBar();

    m.setScope (engine::UiScope::instrument);
    rig.frames (2);
    check (bar.getCutoff().getBinding().parameterIds().contains (params::filter1Cutoff) && ! bar.getCutoff().isDimmed()
               && bar.getPitch().getLabel() == "Tune" && ! bar.getGlide().isDimmed(),
           "Instrument: Cutoff is Filter 1 Cutoff, Pitch is Tune, Glide live");
    bar.getFilterSelect().setIndex (1);
    rig.frames (1);
    check (bar.getCutoff().getBinding().parameterIds().contains (params::filter2Cutoff), "Filter 2 rebinds Cutoff to its parameter");
    bar.getFilterSelect().setIndex (0);

    m.selectGroups ({ "g00000002" });
    m.setScope (engine::UiScope::group);
    rig.frames (2);
    check (bar.getPitch().isDimmed() && bar.getGlide().isDimmed() && ! bar.getCutoff().isDimmed() && bar.getCutoff().getBinding().parameterIds().isEmpty(),
           "Group: Pitch dimmed (groups have no pitch), Cutoff an instrument edit");
    check (bar.getCutoff().getBinding().text() == juce::String::fromUTF8 ("\xe2\x88\x92") + "12.0 st",
           "Group: Cutoff shows the Trumpet group's offset (" + bar.getCutoff().getBinding().text() + ")");
    check (bar.getChip().getName() == "Trumpet", "the chip names the group (" + bar.getChip().getName() + ")");

    m.setScope (engine::UiScope::zone);
    m.selectZones ({});
    rig.frames (2);
    check (bar.getCutoff().isDimmed() && bar.getChip().getNote() == "Select a zone in the view.", "Zone with none selected: dimmed, the chip says why");
    m.selectZones ({ "z00000005" });
    rig.frames (2);
    check (! bar.getCutoff().isDimmed() && bar.getPitch().getBinding().text() == "+6 ct" && m.selectedGroups().front() == "g00000002",
           "Zone: Fine reads the zone's (" + bar.getPitch().getBinding().text() + "), its group in focus");

    const auto crumbs = e.getToolbar().crumbTexts();
    check (crumbs[1] == "Trumpet" && crumbs[2] == "Trumpet C3 loud", "the breadcrumb names the focus: " + crumbs.joinIntoString (" > "));
    e.getToolbar().getCrumb (0).triggerClick();
    Rig::pump (20);
    check (m.scope() == engine::UiScope::instrument, "a click on Instrument in the breadcrumb sets Edit at");

    // The filter type, an instrument edit at every scope.
    bar.performFilterTypeItem (1 + (int) engine::FilterMode::highpass);
    rig.frames (1);
    check (m.instrument().voice.filters[0].mode == engine::FilterMode::highpass && bar.getFilterType().getText().startsWith ("High-pass"),
           "the filter type menu sets Filter 1's type (" + bar.getFilterType().getText() + ")");
}

//==============================================================================
void checkKeyboard()
{
    std::printf ("Keyboard strip (a click plays, held keys light, the strip follows the view)\n");
    Rig rig;
    auto& e = rig.editor();
    auto& keys = e.getKeyboard();
    check (keys.isVisible() && keys.getKeys().getStart() <= 60 && keys.getKeys().getEnd() > 72, "the Map shows the strip over its keys");

    const auto span = keys.geometry().keySpan (60);
    const auto at = juce::Point<float> ((span.getStart() + span.getEnd()) * 0.5f, (float) keys.getHeight() - 6.0f);
    keys.mouseDown (myzel::testing::makeEvent (keys, at, juce::ModifierKeys::leftButtonModifier));
    rig.audio (0.02);
    rig.frames (1);
    const auto held = rig.model().telemetry().keyHeld (60) && rig.model().telemetry().activeVoices > 0;
    keys.mouseUp (myzel::testing::makeEvent (keys, at, {}));
    rig.audio (0.02);
    rig.frames (1);
    check (held && ! rig.model().telemetry().keyHeld (60), "a click on C3 plays it, through the processor, and lets it go");

    const auto blackSpan = keys.geometry().keySpan (61);
    const auto middle = (blackSpan.getStart() + blackSpan.getEnd()) * 0.5f;
    check (keys.geometry().keyAt (middle, true) == 61 && keys.geometry().keyAt (middle, false) != 61,
           "black keys take the upper part, the white keys the lower");

    // One pointer at a time: every note that starts ends, whichever pointer began it and wherever its release went.
    {
        using myzel::testing::pointerAt;
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource(), finger = myzel::testing::secondPointer();
        const auto keyAt = [&] (int key)
        {
            const auto s = keys.geometry().keySpan (key);
            return juce::Point<float> ((s.getStart() + s.getEnd()) * 0.5f, (float) keys.getHeight() - 6.0f);
        };
        const auto sounding = [&] (int key)
        {
            rig.audio (0.02);
            rig.frames (1);
            return rig.model().telemetry().keyHeld (key);
        };
        const auto first = keyAt (60), other = keyAt (67), next = keyAt (62);

        keys.mouseDown (pointerAt (mouse, keys, first, first, false));
        keys.mouseDown (pointerAt (finger, keys, other, other, false));
        const auto undisturbed = sounding (60) && ! sounding (67);
        keys.mouseDrag (pointerAt (finger, keys, other, keyAt (69), true));
        keys.mouseUp (pointerAt (finger, keys, other, keyAt (69), true));
        check (undisturbed && sounding (60) && ! sounding (69), "a second finger neither plays nor ends the first one's note");
        keys.mouseDrag (pointerAt (mouse, keys, first, next, true));
        check (sounding (62) && ! sounding (60), "and the first slides on to the next key");
        keys.mouseUp (pointerAt (mouse, keys, first, next, true));
        check (! sounding (62), "its release ends the note");

        myzel::testing::pressAndLoseRelease ([&] { keys.mouseDown (pointerAt (mouse, keys, first, first, false)); });
        rig.frames (1);
        check (! sounding (60) && keys.heldKeyForTest() == -1, "a note whose release got lost ends by itself");
        myzel::testing::pointerDrag (finger, keys, other, other);
        check (! sounding (60) && ! sounding (67), "and the next press plays and ends its own");
    }

    const auto renders = keys.keyRendersForTest();
    rig.frames (30);
    check (keys.keyRendersForTest() == renders, "frames with nothing new leave the keys' image alone");

    rig.model().setView (engine::UiView::quick);
    rig.frames (2);
    check (! keys.isVisible(), "an instrument that is not Quick gives no strip under Quick");
    rig.model().setView (engine::UiView::map);
}

//==============================================================================
void checkUiState()
{
    std::printf ("UI state (session keys; the instrument's ui at Save and at open, DESIGN.md, UI state keys)\n");
    const juce::File scratch = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                   .getChildFile ("agate-ui-state-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    scratch.createDirectory();

    {
        Rig rig;
        auto& m = rig.model();
        m.setView (engine::UiView::wave);
        m.selectZones ({ "z00000006" });
        m.setScope (engine::UiScope::zone);
        rig.frames (2);

        const auto file = scratch.getChildFile ("ui.agate");
        const auto saved = rig.processor().saveInstrumentFile (file);
        const auto document = formats::readDocumentFile (file);
        const auto& docUi = document.instrument.ui;
        check (saved.wasOk() && document.result.wasOk() && docUi.view == engine::UiView::wave && docUi.scope == engine::UiScope::zone
                   && docUi.scopeId == "z00000006",
               "Save writes the view, the scope and the selection into the file's ui");

        juce::MemoryBlock session;
        rig.processor().getStateInformation (session);
        Rig other;
        other.processor().setStateInformation (session.getData(), (int) session.getSize());
        other.editor().getModel().sessionRestored();
        other.frames (2);
        check (other.model().view() == engine::UiView::wave && other.model().scope() == engine::UiScope::zone
                   && ! other.model().selectedZones().empty() && other.model().selectedZones().front() == "z00000006",
               "a session brings its view, scope and selection back");
    }
    scratch.deleteRecursively();
}

//==============================================================================
void checkFocus()
{
    std::printf ("Focus (Tab walks the window top to bottom; every stop named)\n");
    Rig rig;
    auto& e = rig.editor();
    std::unique_ptr<juce::ComponentTraverser> traverser (e.createKeyboardFocusTraverser());
    auto* first = traverser->getDefaultComponent (&e);
    juce::StringArray order;
    auto* c = first;
    for (int i = 0; i < 80 && c != nullptr; ++i)
    {
        order.add (c->getTitle());
        c = traverser->getNextComponent (c);
        if (c == first)
            break;
    }
    check (order.size() > 15 && order[0].isNotEmpty() && ! order.contains (""), juce::String (order.size()) + " stops, all named: " + order.joinIntoString (", ").substring (0, 220) + "...");
    const auto indexOf = [&order] (const juce::String& start)
    {
        for (int i = 0; i < order.size(); ++i)
            if (order[i].startsWith (start))
                return i;
        return -1;
    };
    const auto header = indexOf ("Settings"), bar = indexOf ("Edit at"), keyboard = indexOf ("Keyboard");
    check (header >= 0 && keyboard > header && bar > keyboard, "the header, then the display, then the control bar");
}

} // namespace

int runUiSelfTest (const myzel::testing::ScratchSession&)
{
    wb::userSettings::setTheme (wb::ThemeChoice::dark);
    wb::userSettings::setWindowSize ({ AgateEditor::defaultWidth, AgateEditor::defaultHeight });

    // AGATE_CHECKS_ONLY=<owner> runs that owner's checks alone (the edit loop; the full self-test is the gate).
    const auto only = juce::SystemStats::getEnvironmentVariable ("AGATE_CHECKS_ONLY", {});
    if (only.isNotEmpty())
    {
        for (const auto& [owner, run] : checkFunctions())
            if (owner == only)
            {
                std::printf ("View checks: %s\n", owner.toRawUTF8());
                Rig rig;
                run (rig);
            }
        std::printf ("\nAgate UI self-test, %s only: %s (%d failure%s)\n", only.toRawUTF8(), myzel::testing::failures == 0 ? "PASS" : "FAIL",
                     myzel::testing::failures, myzel::testing::failures == 1 ? "" : "s");
        return myzel::testing::failures;
    }

    myzel::testing::workbench::checkContrast ([] (const wb::Tokens& t)
    {
        return std::vector<wb::theme::ContrastPair> {
            { "a held white key against the white keys", ui::theme::heldKey (t, false), ui::theme::whiteKey (t), 3.0 },
            { "a held black key against the black keys", ui::theme::heldKey (t, true), ui::theme::blackKey (t), 3.0 },
            { "a key switch against the white keys", t.secondFill, ui::theme::whiteKey (t), 3.0 },
            { "the latched switch's outline on a white key", t.secondText, ui::theme::whiteKey (t), 3.0 },
            // Black keys are told by their shape and place; their tone only follows the mocks (DESIGN.md, Keyboard strip).
            { "a black key against the white keys", ui::theme::blackKey (t), ui::theme::whiteKey (t), 1.3 },
            { "the octave names on a white key", t.secondary, ui::theme::whiteKey (t), 3.0 },
            { "a section title on the control bar", t.secondary, t.surface, 4.5 },
        };
    });

    {
        auto p = std::make_unique<AgateProcessor>();
        myzel::testing::workbench::checkShell<AgateEditor> (*p, { "Shell", {}, AgateEditor::defaultWidth, AgateEditor::defaultHeight,
                                                       AgateEditor::minWidth, AgateEditor::minHeight, true, params::volume });
    }

    checkLayout();
    checkHelp();
    checkUndo();
    checkScopes();
    checkKeyboard();
    checkUiState();
    checkFocus();

    // The views' own checks first: the integration's and the review's would warm the process-wide caches their first reads measure.
    auto checks = checkFunctions();
    std::stable_partition (checks.begin(), checks.end(), [] (const auto& c) { return c.first != "integration" && c.first != "review"; });
    for (const auto& [owner, run] : checks)
    {
        std::printf ("View checks: %s\n", owner.toRawUTF8());
        Rig rig;
        run (rig);
    }

    std::printf ("\nAgate UI self-test: %s (%d failure%s)\n", myzel::testing::failures == 0 ? "PASS" : "FAIL", myzel::testing::failures,
                 myzel::testing::failures == 1 ? "" : "s");
    return myzel::testing::failures;
}
