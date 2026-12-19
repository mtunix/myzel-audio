// The M4 reviews' findings, each held by a check (src/ui/DESIGN.md, Snapshot tool, Review checks).

#include "../../Programme.h"
#include "../../Registry.h"

#include "common/testing/UiTestKit.h"
#include "common/ui/workbench/UserSettings.h"
#include "dsp/build/ZoneAnalysis.h"
#include "plugin/InstrumentBuilder.h"
#include "ui/InstrumentBinding.h"
#include "ui/UiState.h"
#include "ui/views/map/MapView.h"
#include "ui/views/mod/ModMenus.h"
#include "ui/views/mod/ModPanel.h"
#include "ui/views/mod/ModView.h"
#include "ui/views/sidebar/BrowserPanel.h"
#include "ui/views/sidebar/SidebarView.h"
#include "ui/views/wave/WavePeaks.h"
#include "ui/views/wave/WaveView.h"

#include <set>

namespace
{
using namespace agate;
using namespace agate::snapshot;
using ui::ViewKind;
namespace uistate = agate::ui::uistate;

juce::File corpusFile (const char* name) { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name); }

template <typename Done>
bool waitFor (Rig& rig, Done done, int ms = 15000)
{
    for (int i = 0; i < ms / 10; ++i)
    {
        if (done())
            return true;
        Rig::pump (10);
        rig.frames (1);
    }
    return done();
}

void settle (Rig& rig)
{
    auto& host = rig.processor().getInstrumentHost();
    for (int i = 0; i < 5000 && ! host.isSettled(); ++i)
    {
        host.service();
        juce::Thread::sleep (1);
    }
    Rig::pump (20);
    rig.frames (3);
}

engine::Zone* zoneIn (engine::Instrument& i, const char* id)
{
    for (auto& g : i.groups)
        for (auto& z : g.zones)
            if (z.id == id)
                return &z;
    return nullptr;
}

bool anyHeld (const std::array<std::uint64_t, 2>& keys) { return (keys[0] | keys[1]) != 0; }

void renderAudio (AgateProcessor& p, int blocks)
{
    juce::AudioBuffer<float> buffer (std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 400);
    juce::MidiBuffer midi;
    for (int i = 0; i < blocks; ++i)
    {
        buffer.clear();
        p.processBlock (buffer, midi);
    }
}

//==============================================================================
/** C1, C3, B2: an editor closed while it follows an operation, holds a strip key and previews. */
void checkEditorLifetime()
{
    std::printf ("Review: the editor closes during a drop, with a key held (C1, C3, B2)\n");
    wb::userSettings::setWindowSize ({ ui::AgateEditor::defaultWidth, ui::AgateEditor::defaultHeight });
    auto proc = std::make_unique<AgateProcessor>();
    proc->prepareToPlay (48000.0, 400);
    if (! loadTestInstrument (*proc))
        check (false, "the test instrument loads");

    std::shared_ptr<build::Operation> op;
    {
        auto editor = std::make_unique<ui::AgateEditor> (*proc);
        editor->stopVBlankClock();
        editor->addToDesktop (0);
        editor->setVisible (true);
        editor->animateFrame (0.0);

        auto& keys = editor->getKeyboard();
        const auto span = keys.geometry().keySpan (60);
        const auto at = juce::Point<float> ((span.getStart() + span.getEnd()) * 0.5f, (float) keys.getHeight() - 6.0f);
        keys.mouseDown (myzel::testing::makeEvent (keys, at, juce::ModifierKeys::leftButtonModifier));
        renderAudio (*proc, 4);
        check (proc->heldKeys()[0] != 0 || proc->heldKeys()[1] != 0, "a strip key is held before the editor closes");

        build::DropSettings settings;
        settings.target = build::DropTarget::optimized;
        op = editor->getModel().follow (editor->getModel().builder().drop ({ corpusFile ("nsynth-guitar_acoustic_010-024-075.flac") }, settings));
        editor->removeFromDesktop();
    }

    renderAudio (*proc, 4);
    check (! anyHeld (proc->heldKeys()), "closing the editor lets its held key go");
    for (int i = 0; i < 3000 && op != nullptr && ! op->finished(); ++i)
    {
        proc->getInstrumentHost().service();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    check (op != nullptr && op->finished(), "the drop runs to its end with the editor gone, and nothing touches the dead model");
    proc.reset();
}

//==============================================================================
/** B2: focus lost and a full queue never leave a key sounding; B6: lower on a key is louder. */
void checkStripRelease (Rig& rig)
{
    std::printf ("Review: the keyboard strip lets go (B2) and its velocity (B6)\n");
    auto& keys = rig.editor().getKeyboard();
    auto& p = rig.processor();
    const auto span = keys.geometry().keySpan (60);
    const auto x = (span.getStart() + span.getEnd()) * 0.5f;

    float high = 0.0f, low = 0.0f;
    keys.keyUnder ({ x, (float) ui::KeyboardStrip::rangeBar + 4.0f }, high);
    keys.keyUnder ({ x, (float) keys.getHeight() - 2.0f }, low);
    check (low > high + 0.5f, "lower on a key is louder (" + juce::String (high, 2) + " at the top, " + juce::String (low, 2) + " at the bottom)");

    keys.mouseDown (myzel::testing::makeEvent (keys, { x, (float) keys.getHeight() - 6.0f }, juce::ModifierKeys::leftButtonModifier));
    rig.audio (0.02);
    const auto heldBefore = rig.model().editorHolds (60);
    keys.focusLost (juce::Component::focusChangedDirectly);
    rig.audio (0.02);
    rig.frames (1);
    check (heldBefore && ! rig.model().editorHolds (60) && keys.heldKeyForTest() < 0 && ! anyHeld (p.heldKeys()),
           "focus lost mid-press lets the key go");

    // The queue full of note-ons: the offs still arrive.
    int accepted = 0;
    for (int k = 20; k < 100; ++k)
        accepted += p.playEditorNote (k, 0.8f, true) ? 1 : 0;
    const auto refused = accepted < 80;
    auto offs = true;
    for (int k = 20; k < 20 + accepted; ++k)
        offs = p.playEditorNote (k, 0.0f, false) && offs;
    rig.audio (0.05);
    rig.frames (1);
    check (refused && offs && ! anyHeld (p.heldKeys()),
           "with the queue full an on is refused and every off is taken and delivered (" + juce::String (accepted) + " ons queued)");
}

//==============================================================================
/** C2: an operation's commit during a drag keeps the drag's step and its own, in that order. */
void checkCommitDuringGesture (Rig& rig)
{
    std::printf ("Review: an operation commits during a drag (C2)\n");
    auto& m = rig.model();
    auto& history = rig.processor().getUndoManager();
    history.clearUndoHistory();
    const auto* z = m.findZone ("z00000004").second;
    const auto levelBefore = z != nullptr ? z->levelDb : 0.0f;

    check (m.beginGesture ("Set zone level"), "the drag begins");
    m.gestureEdit ([] (engine::Instrument& i)
    {
        if (auto* zone = zoneIn (i, "z00000004"))
            zone->levelDb -= 3.0f;
    });
    rig.frames (2);

    auto op = m.follow (m.builder().analyseZones ({ "z00000005" }, build::ZoneJob::normalise));
    waitFor (rig, [&] { return op != nullptr && op->finished(); });
    settle (rig);

    // The drag goes on moving the pointer: nothing more lands, and its release is harmless.
    m.gestureEdit ([] (engine::Instrument& i)
    {
        if (auto* zone = zoneIn (i, "z00000004"))
            zone->levelDb -= 6.0f;
    });
    const auto stillHeld = m.inGesture();
    m.endGesture();
    settle (rig);

    const auto steps = history.getUndoDescriptions();
    const auto* after = m.findZone ("z00000004").second;
    check (op != nullptr && op->status() == build::Operation::Status::done && stillHeld && ! m.inGesture() && steps.size() >= 2
               && steps[0] == op->name() && steps[1] == "Set zone level" && after != nullptr
               && std::abs (after->levelDb - (levelBefore - 3.0f)) < 0.01f,
           "the drag's step, then the operation's; the drag's later moves are dropped (" + steps.joinIntoString (" | ") + ")");

    rig.editor().getController().undo();
    settle (rig);
    rig.editor().getController().undo();
    settle (rig);
    const auto* back = m.findZone ("z00000004").second;
    check (back != nullptr && std::abs (back->levelDb - levelBefore) < 0.01f, "two undos take both back");

    // edit() works from the processor's newest data, never a frame-old copy.
    const auto revision = m.instrumentRevision();
    m.edit ("Set zone level", [] (engine::Instrument& i) { if (auto* zone = zoneIn (i, "z00000004")) zone->levelDb = -1.0f; });
    m.edit ("Set zone pan", [] (engine::Instrument& i) { if (auto* zone = zoneIn (i, "z00000004")) zone->pan = 0.25f; });
    settle (rig);
    const auto* both = m.findZone ("z00000004").second;
    check (both != nullptr && std::abs (both->levelDb + 1.0f) < 0.01f && std::abs (both->pan - 0.25f) < 0.01f && m.instrumentRevision() != revision,
           "two edits in one frame both stand");
    history.clearUndoHistory();
}

//==============================================================================
/** C4: a zoom or scroll repaints the view, not the whole window. */
void checkRelayout (Rig& rig)
{
    std::printf ("Review: a zoom lays nothing out (C4)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    m.setView (engine::UiView::map);
    rig.frames (2);
    const auto before = e.fullLayoutsForTest();
    for (int i = 0; i < 6; ++i)
    {
        m.setUiValue (uistate::mapVelocityZoom, 1.0f + (float) i * 0.5f);
        rig.frames (1);
    }
    const auto zooms = e.fullLayoutsForTest() - before;
    m.setUiValue (uistate::mapVelocityZoom, 1.0f);
    m.setView (engine::UiView::wave);
    rig.frames (2);
    const auto views = e.fullLayoutsForTest() - before - zooms;
    m.setView (engine::UiView::map);
    rig.frames (2);
    check (zooms == 0 && views >= 1, "six zoom steps lay out nothing (" + juce::String (zooms) + "), a view change does (" + juce::String (views) + ")");
}

//==============================================================================
void collectValues (juce::Component& root, std::vector<wb::ValueControl*>& out)
{
    for (auto* c : root.getChildren())
    {
        if (auto* v = dynamic_cast<wb::ValueControl*> (c); v != nullptr && v->isShowing() && v->isEnabled())
            out.push_back (v);
        collectValues (*c, out);
    }
}

/** B1: an arrow key and a wheel notch move every value control shown, at every scope, as one step at most each. */
void checkStepSweep (Rig& rig)
{
    std::printf ("Review: Up, Shift+Up and the wheel move every value shown (B1)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    auto& history = rig.processor().getUndoManager();
    m.setUiValue (uistate::advancedOpen, true);

    struct Place { engine::UiView view; engine::UiScope scope; const char* name; };
    const Place places[] { { engine::UiView::map, engine::UiScope::instrument, "Map, Instrument" },
                           { engine::UiView::map, engine::UiScope::group, "Map, Group" },
                           { engine::UiView::map, engine::UiScope::zone, "Map, Zone" },
                           { engine::UiView::wave, engine::UiScope::zone, "Wave" },
                           { engine::UiView::mod, engine::UiScope::instrument, "Mod" } };
    for (const auto& place : places)
    {
        history.clearUndoHistory();
        m.selectGroups ({ "g00000002" });
        m.selectZones ({ "z00000004" });
        m.setScope (place.scope);
        m.setView (place.view);
        rig.frames (3);

        std::vector<wb::ValueControl*> controls;
        collectValues (e, controls);
        juce::StringArray stuck, many;
        for (auto* c : controls)
        {
            auto& b = c->getBinding();
            const auto up = b.position() < 0.98f;
            const auto key = juce::KeyPress (up ? juce::KeyPress::upKey : juce::KeyPress::downKey);
            const auto shiftKey = juce::KeyPress (key.getKeyCode(), juce::ModifierKeys::shiftModifier, 0);
            const auto steps = history.getUndoDescriptions().size();

            const auto before = b.text();
            c->keyPressed (key);
            c->endBurst();
            rig.frames (2);
            const auto afterKey = b.text();
            c->keyPressed (shiftKey);
            c->endBurst();
            rig.frames (2);
            const auto afterShift = b.text();
            juce::MouseWheelDetails wheel { 0.0f, up ? -0.25f : 0.25f, false, false, false };
            c->mouseWheelMove (myzel::testing::makeEvent (*c, c->getLocalBounds().getCentre().toFloat(), {}), wheel);
            c->endBurst();
            rig.frames (2);
            const auto afterWheel = b.text();
            const auto name = c->getTitle().isNotEmpty() ? c->getTitle() : c->getName();

            // Shift is a fifth of a notch: a parameter's read-out may not show it (DESIGN.md, Values); instrument values show every step.
            const auto parameter = ! b.parameterIds().isEmpty();
            if (afterKey == before || (afterShift == afterKey && ! parameter) || afterWheel == afterShift)
                stuck.add (name + " (" + before + " > " + afterKey + " > " + afterShift + " > " + afterWheel + ")");
            if (history.getUndoDescriptions().size() > steps + 3)
                many.add (name);
        }
        check (! controls.empty() && stuck.isEmpty(), juce::String (place.name) + ": every one of " + juce::String ((int) controls.size())
                                                           + " values moves on each step" + (stuck.isEmpty() ? juce::String() : ": " + stuck.joinIntoString (", ")));
        check (many.isEmpty(), juce::String (place.name) + ": one undo step per key or wheel burst" + (many.isEmpty() ? juce::String() : ": " + many.joinIntoString (", ")));
    }
    m.setUiValue (uistate::advancedOpen, false);
    m.setScope (engine::UiScope::instrument);
    m.setView (engine::UiView::map);
    rig.frames (2);
    history.clearUndoHistory();
}

//==============================================================================
/** B3, B4: whole read-outs print no float tail; a bare number typed into an ms field stays in ms. */
void checkTextAndUnits (Rig& rig)
{
    std::printf ("Review: read-outs and typed units (B3, B4)\n");
    check (ui::signedText (-6.999999f, 0, "dB") == juce::String::fromUTF8 ("\xe2\x88\x92") + "7 dB" && ui::signedText (3.3333333f, 0, "ct") == "+3 ct",
           "a whole read-out rounds (" + ui::signedText (3.3333333f, 0, "ct") + ")");
    check (ui::withShownUnit ("250", "12 ms") == "250 ms" && ui::withShownUnit ("0.5", "1.20 s") == "0.5 s" && ui::withShownUnit ("2 s", "12 ms") == "2 s"
               && ui::withShownUnit ("3", "+2.0 st") == "3",
           "a bare number takes the shown unit, a typed one stands");

    // The Wave inspector's loop crossfade, a zone value shown in ms.
    auto& m = rig.model();
    m.selectGroups ({ "g00000002" });
    m.selectZones ({ "z00000004" });
    m.setScope (engine::UiScope::zone);
    m.setView (engine::UiView::wave);
    rig.frames (3);
    std::vector<wb::ValueControl*> controls;
    collectValues (rig.editor(), controls);
    wb::ValueControl* fade = nullptr;
    for (auto* c : controls)
        if (c->getHelp().id == "waveCrossfade")
            fade = c;
    if (fade != nullptr)
    {
        fade->openTextEntry();
        fade->commitEntryForTest ("25");
        rig.frames (3);
    }
    check (fade != nullptr && fade->getBinding().text().startsWith ("25"), "typing 25 into Crossfade gives 25 ms ("
                                                                             + (fade != nullptr ? fade->getBinding().text() : juce::String ("no field")) + ")");
    rig.editor().getController().undo();
    settle (rig);
    m.setScope (engine::UiScope::instrument);
    m.setView (engine::UiView::map);
    rig.frames (2);
}

//==============================================================================
/** B8, B5: every keyboard stop shown reports help when it takes the focus, kit control or not. */
void checkFocusHelp (Rig& rig)
{
    std::printf ("Review: every focus stop reports help (B8)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    struct Place { engine::UiView view; const char* sidebar; const char* name; };
    const Place places[] { { engine::UiView::map, "groups", "Map" }, { engine::UiView::wave, "groups", "Wave" },
                           { engine::UiView::mod, "groups", "Mod" }, { engine::UiView::map, "browser", "Browser" } };
    for (const auto& place : places)
    {
        m.selectZones ({ "z00000004" });
        m.setScope (engine::UiScope::zone);
        m.setView (place.view);
        m.setUiValue (uistate::sidebarMode, place.sidebar);
        rig.frames (3);

        std::vector<juce::Component*> stops;
        std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
        {
            for (auto* child : c.getChildren())
            {
                if (child->isShowing() && child->getWantsKeyboardFocus() && child->isEnabled()
                    && dynamic_cast<wb::Control*> (child) == nullptr && dynamic_cast<wb::HelpedButton*> (child) == nullptr)
                    stops.push_back (child);
                visit (*child);
            }
        };
        visit (e);

        juce::StringArray silent;
        for (auto* c : stops)
        {
            if (c == &e.getKeyboard())
                continue;
            e.getHeader().getBypass().grabKeyboardFocus();
            rig.frames (1);
            c->grabKeyboardFocus();
            rig.frames (1);
            e.getStatusLine().update();
            if (c->hasKeyboardFocus (true) && e.getStatusLine().shownHelp().title.isEmpty())
                silent.add (c->getTitle().isNotEmpty() ? c->getTitle() : c->getName().isNotEmpty() ? c->getName() : juce::String (typeid (*c).name()));
        }
        check (silent.isEmpty(), juce::String (place.name) + ": " + juce::String ((int) stops.size()) + " stops beyond the kit's controls report help"
                                     + (silent.isEmpty() ? juce::String() : ": " + silent.joinIntoString (", ")));
    }
    m.setUiValue (uistate::sidebarMode, "groups");
    m.setScope (engine::UiScope::instrument);
    m.setView (engine::UiView::map);
    rig.frames (2);
}

//==============================================================================
/** B7: Add modulation on the Wave's zone values and the Mod panel's envelope and LFO controls. */
void checkAddModulationEverywhere (Rig& rig)
{
    std::printf ("Review: Add modulation on Wave and the Mod panel (B7)\n");
    check (ui::modTargetFor ("waveTune") == engine::ModTarget::pitch && ui::modTargetFor ("waveLevel") == engine::ModTarget::volume
               && ui::modTargetFor ("wavePan") == engine::ModTarget::pan,
           "the Wave's tune, level and pan offer Pitch, Volume and Pan");

    auto& e = rig.editor();
    auto& m = rig.model();
    m.setView (engine::UiView::mod);
    rig.frames (3);
    std::vector<wb::ValueControl*> controls;
    const juce::StringArray ids { "modEnvDelay", "modEnvAttack", "modEnvHold", "modEnvDecay", "modEnvSustain", "modEnvRelease", "modLfoRate" };
    int offered = 0, mapped = 0;
    for (int page = 0; page < 7; ++page)
    {
        dynamic_cast<ui::ModView&> (e.getView (ViewKind::mod)).getPanel().showPage (page);
        rig.frames (2);
        collectValues (e, controls);
    }
    for (auto* c : controls)
    {
        const auto& id = c->getHelp().id;
        if (! ids.contains (id))
            continue;
        ++offered;
        if (ui::modTargetFor (id, *c) != engine::ModTarget::none)
            ++mapped;
    }
    check (offered > 0 && mapped == offered, "the Mod panel's envelope and rate controls each offer their target ("
                                                 + juce::String (mapped) + " of " + juce::String (offered) + ")");
    m.setView (engine::UiView::map);
    rig.frames (2);
}

//==============================================================================
int missingBoxes (const ui::MapView& map)
{
    return (int) std::count_if (map.zoneBoxes().begin(), map.zoneBoxes().end(), [] (const auto& b) { return b.missing; });
}

/** V1, V2, V5: the Map's group chips, missing samples and empty state. */
void checkMapMarks (Rig& rig)
{
    std::printf ("Review: the Map's chips, missing marks and empty state (V1, V2, V5)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    auto& map = dynamic_cast<ui::MapView&> (e.getView (ViewKind::map));
    m.setView (engine::UiView::map);
    rig.frames (3);

    for (const auto theme : { wb::ThemeChoice::dark, wb::ThemeChoice::light })
    {
        wb::userSettings::setTheme (theme);
        rig.frames (1);
        const auto& t = ui::theme::current();
        auto worst = 99.0;
        for (const auto& c : t.categories)
            worst = std::min (worst, wb::theme::contrast (t.onAccent, c.fill));
        check (worst >= 3.0, juce::String (theme == wb::ThemeChoice::dark ? "Dark" : "Light") + ": a chip's number on its group's fill at "
                                 + juce::String (worst, 2) + ":1 (3:1)");
    }
    wb::userSettings::setTheme (wb::ThemeChoice::dark);

    std::set<int> chipped;
    for (const auto& box : map.zoneBoxes())
        if (! box.label.isEmpty())
            chipped.insert (box.group);
    const auto labelled = (int) chipped.size();
    check (labelled == (int) m.instrument().groups.size(), "every group with area on screen has its chip (" + juce::String (labelled) + ")");

    auto missing = m.instrument();
    for (auto& ref : missing.samples)
        if (ref.id == "s00000004")
        {
            ref.path = "gone/none.flac";
            ref.absolutePath = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("agate-review-missing/none.flac").getFullPathName();
            ref.fingerprint = { 654321, 0x4321 };
        }
    rig.processor().setInstrumentData (missing, {});
    settle (rig);
    waitFor (rig, [&] { return m.missingSamples() > 0; }, 3000);
    check (m.missingSamples() > 0 && missingBoxes (map) > 0, "a zone whose sample is missing is marked on the Map ("
                                                                        + juce::String (missingBoxes (map)) + ")");

    engine::Instrument empty = missing;
    for (auto& g : empty.groups)
        g.zones.clear();
    empty.samples.clear();
    rig.processor().setInstrumentData (empty, {});
    settle (rig);
    check (map.zoneBoxes().empty(), "with no zones the Map says how to fill it");

    if (! loadTestInstrument (rig.processor()))
        check (false, "the test instrument loads again");
    settle (rig);
}

//==============================================================================
/** C5: the Wave's memory tier stays within its size, the newest kept. */
void checkPeakMemory (Rig& rig)
{
    std::printf ("Review: the Wave's peak memory is bounded (C5)\n");
    auto& peaks = dynamic_cast<ui::WaveView&> (rig.editor().getView (ViewKind::wave)).peaks();
    peaks.forgetMemoryForTest();
    auto big = std::make_shared<ui::WavePeakData>();
    big->levels.resize (1);
    big->levels[0].lo.resize (1 << 20);
    big->levels[0].hi.resize (1 << 20);
    big->levels[0].ms.resize (1 << 20);       // 12 MB a sample
    for (int i = 0; i < 10; ++i)
        peaks.storeForTest ("review-" + juce::String (i), big);
    check (peaks.memoryBytesForTest() <= ui::WavePeaks::maxMemoryBytes && peaks.memoryEntriesForTest() == 4,
           "ten 12 MB samples keep the newest four (" + juce::String (peaks.memoryBytesForTest() / (1 << 20)) + " MB)");
    peaks.forgetMemoryForTest();
}

//==============================================================================
/** C6: Preload's setting is written off the message thread. */
void checkPreloadWrite (Rig& rig)
{
    std::printf ("Review: Preload's write stays off the message thread (C6)\n");
    auto& p = rig.processor();
    const auto before = p.preloadFrames();
    const auto started = juce::Time::getMillisecondCounterHiRes();
    p.setPreloadFrames (before == 65536 ? 32768 : 65536);
    const auto took = juce::Time::getMillisecondCounterHiRes() - started;
    check (p.preloadFrames() != before && took < 5.0, "the new value applies at once and the call returns in " + juce::String (took, 2) + " ms");
    p.setPreloadFrames (before);
    Rig::pump (100);
}

//==============================================================================
/** B5: the window resized live through the narrow sizes keeps every part inside it. */
void checkLiveResize (Rig& rig)
{
    std::printf ("Review: a live resize across 640 (B5)\n");
    auto& e = rig.editor();
    juce::StringArray bad;
    for (int w = 720; w >= ui::AgateEditor::minWidth; w -= 16)
    {
        e.setSize (w, ui::AgateEditor::defaultHeight);
        rig.frames (1);
        for (auto* c : e.getChildren())
            if (c->isVisible() && ! e.getLocalBounds().contains (c->getBounds()))
                bad.add (juce::String (w) + ": " + c->getTitle());
    }
    e.setSize (ui::AgateEditor::defaultWidth, ui::AgateEditor::defaultHeight);
    rig.frames (2);
    check (bad.isEmpty(), "every part stays inside the window from 720 down to the minimum" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));
}

//==============================================================================
/** B5: the drop targets the Map's own check leaves (it runs Chromatic and Optimized) each add a group as one step. */
void checkDropTargets (Rig& rig)
{
    std::printf ("Review: Velocity stack, Slice and Zone per note dropped on the Map (B5)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    auto& map = dynamic_cast<ui::MapView&> (e.getView (ViewKind::map));
    auto& history = rig.processor().getUndoManager();
    m.setView (engine::UiView::map);
    rig.frames (3);

    const juce::StringArray layers { corpusFile ("nsynth-guitar_acoustic_010-024-025.flac").getFullPathName(),
                                     corpusFile ("nsynth-guitar_acoustic_010-024-075.flac").getFullPathName(),
                                     corpusFile ("nsynth-guitar_acoustic_010-024-127.flac").getFullPathName() };
    const juce::StringArray beat { corpusFile ("egmd-11_rock_100_beat_4-4_56-dea9cc.flac").getFullPathName() };
    const std::pair<build::DropTarget, const juce::StringArray*> drops[] { { build::DropTarget::velocityStack, &layers },
                                                                           { build::DropTarget::slice, &beat },
                                                                           { build::DropTarget::zonePerNote, &beat } };
    const char* names[] { "Velocity stack", "Slice", "Zone per note" };
    for (size_t i = 0; i < 3; ++i)
    {
        history.clearUndoHistory();
        const auto groups = m.instrument().groups.size();
        map.dropAt (*drops[i].second, map.getDropOverlay().cardOf (drops[i].first).getCentre());
        const auto op = map.getDropProgress().operation();
        waitFor (rig, [&] { return op != nullptr && op->finished(); }, 30000);
        settle (rig);
        const auto added = m.instrument().groups.size() == groups + 1 ? m.instrument().groups.back().zones.size() : 0;
        check (op != nullptr && op->status() == build::Operation::Status::done && added > 0 && history.getUndoDescriptions().size() == 1,
               juce::String (names[i]) + " adds one group of " + juce::String ((int) added) + " zones as one step");
        rig.editor().getController().undo();
        settle (rig);
        check (m.instrument().groups.size() == groups, juce::String (names[i]) + ": one undo takes it back");
    }
    history.clearUndoHistory();
}

const CheckRegistration reviewChecks { "review", [] (Rig& rig)
{
    checkStripRelease (rig);
    checkCommitDuringGesture (rig);
    checkRelayout (rig);
    checkTextAndUnits (rig);
    checkAddModulationEverywhere (rig);
    checkFocusHelp (rig);
    checkStepSweep (rig);
    checkPeakMemory (rig);
    checkPreloadWrite (rig);
    checkLiveResize (rig);
    checkDropTargets (rig);
    checkMapMarks (rig);
    checkEditorLifetime();
} };

} // namespace
