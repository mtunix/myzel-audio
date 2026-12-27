// The Map's scenes and self-test checks (src/ui/DESIGN.md, Map; Snapshot tool).

#include <cstdlib>

#include "OnePointer.h"
#include "Programme.h"
#include "Registry.h"

#include "dsp/engine/InstrumentModel.h"
#include "support/ProcessorRig.h"
#include "ui/UiState.h"
#include "ui/views/map/MapView.h"

namespace agate::snapshot
{

namespace
{
    using ui::DropOverlay;
    using ui::MapView;
    using T = wb::ThemeChoice;
    namespace uistate = ui::uistate;

    MapView& mapOf (AgateEditor& e) { return dynamic_cast<MapView&> (e.getView (ui::ViewKind::map)); }

    float mid (juce::Range<float> r) { return r.getStart() + r.getLength() * 0.5f; }

    juce::File corpusFile (const char* name) { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name); }

    /** Board 01's layout on the corpus: three velocity groups of zones three keys apart, and a fourth on the top keys. */
    engine::Instrument layeredInstrument()
    {
        auto instrument = testInstrument();
        instrument.meta.name = "Felt layers";
        instrument.groups.resize (1);

        const char* names[] { "Sustain p", "Sustain mf", "Sustain f" };
        const int velocity[][2] { { 1, 42 }, { 43, 90 }, { 91, 127 } };
        for (int gi = 0; gi < 3; ++gi)
        {
            engine::Group g;
            g.id = juce::String::formatted ("g1000000%d", gi + 1);
            g.name = names[gi];
            g.tint = gi;
            for (int k = 0; k < 20; ++k)
            {
                const auto root = 37 + 3 * k;
                auto z = testing::zoneOf (juce::String::formatted ("z10%02d%04d", gi, k), "s00000006", root);
                z.name = juce::String ("felt_") + (gi == 0 ? "p" : gi == 1 ? "mf" : "f") + "_" + juce::MidiMessage::getMidiNoteName (root, true, true, 3) + ".flac";
                z.keyLo = root - 1;
                z.keyHi = root + 1;
                z.velLo = velocity[gi][0];
                z.velHi = velocity[gi][1];
                z.oneShot = true;
                z.fineTune = k == 9 ? 2.6f : 0.0f;
                g.zones.push_back (z);
            }
            instrument.groups.push_back (g);
        }

        engine::Group release;
        release.id = "g10000004";
        release.name = "Release";
        release.tint = 3;
        for (int k = 0; k < 4; ++k)
        {
            auto z = testing::zoneOf (juce::String::formatted ("z1030%04d", k), "s00000004", 84 + 6 * k);
            z.name = "release_" + juce::String (k + 1) + ".flac";
            z.keyLo = 84 + 6 * k;
            z.keyHi = 89 + 6 * k;
            release.zones.push_back (z);
        }
        instrument.groups.push_back (release);
        instrument.groups.erase (instrument.groups.begin());
        engine::assignHandles (instrument);
        return instrument;
    }

    void useLayered (AgateProcessor& p, juce::ValueTree& ui)
    {
        p.setInstrumentData (layeredInstrument(), {});
        if (! testing::waitUntilSettled (p))
            check (false, "the layered instrument loads");
        ui.setProperty (uistate::displayView, "map", nullptr);
        ui.setProperty (uistate::mapKeyLo, 24, nullptr);
        ui.setProperty (uistate::mapKeyHi, 107, nullptr);
    }

    /** The selection is set once the editor has read the instrument (a session's IDs are checked against it). */
    void select (AgateEditor& e, std::vector<juce::String> zones, engine::UiScope scope)
    {
        auto& m = e.getModel();
        m.selectZones (std::move (zones));
        m.setScope (scope);
    }

    juce::StringArray fakeFiles (int n)
    {
        juce::StringArray paths;
        const char* notes[] { "A0", "C1", "D#1", "F#1", "A1", "C2", "D#2", "F#2", "A2", "C3", "F#3", "C7" };
        for (int i = 0; i < n; ++i)
            paths.add ("/home/user/Samples/Felt/felt_mf_" + juce::String (notes[i % 12]) + ".flac");
        return paths;
    }

    void dragOver (AgateEditor& e, const juce::StringArray& files, build::DropTarget target)
    {
        auto& map = mapOf (e);
        const auto at = map.getDropOverlay().cardOf (target).getCentre().toInt();
        map.fileDragEnter (files, at.x - 60, at.y + 90);
        map.fileDragMove (files, at.x, at.y + 30);
    }

    std::vector<Scene> mapScenes()
    {
        std::vector<Scene> s;
        const auto mf = [] (int k) { return juce::String::formatted ("z1001%04d", k); };

        for (const auto theme : { T::dark, T::light })
        {
            const juce::String suffix = theme == T::dark ? "-dark" : "-light";
            // The README's shot: a named instrument at Instrument scope, the selection's group lit among the layers.
            auto d = scene ("map-01-default" + suffix, theme, useLayered, [mf] (AgateEditor& e)
                            { select (e, { mf (9) }, engine::UiScope::instrument); });
            d.named = "Felt Layers";
            if (theme == T::dark)
                d.scales = { 1.0f, 2.0f };
            s.push_back (d);
        }

        s.push_back (scene ("map-02-test-instrument", T::dark, [] (AgateProcessor&, juce::ValueTree& ui)
                            {
                                ui.setProperty (uistate::scope, "zone", nullptr);
                                ui.setProperty (uistate::selectedGroups, "g00000002", nullptr);
                                ui.setProperty (uistate::selectedZones, "z00000005", nullptr);
                            }));

        s.push_back (scene ("map-03-multi-select", T::dark, useLayered, [mf] (AgateEditor& e)
                            { select (e, { mf (6), mf (5), mf (7), "z10020006" }, engine::UiScope::zone); }));

        s.push_back (scene ("map-04-zoom-light", T::light, [] (AgateProcessor& p, juce::ValueTree& ui)
                            {
                                useLayered (p, ui);
                                ui.setProperty (uistate::mapKeyLo, 36, nullptr);
                                ui.setProperty (uistate::mapKeyHi, 83, nullptr);
                                ui.setProperty (uistate::mapVelocityZoom, 2.0f, nullptr);
                            },
                            [mf] (AgateEditor& e) { select (e, { mf (3) }, engine::UiScope::zone); }));

        auto minimum = scene ("map-05-minimum", T::dark, useLayered, [mf] (AgateEditor& e) { select (e, { mf (12) }, engine::UiScope::zone); });
        minimum.width = AgateEditor::minWidth;
        minimum.height = AgateEditor::minHeight;
        s.push_back (minimum);

        s.push_back (scene ("map-06-drop-many-dark", T::dark, useLayered, [] (AgateEditor& e)
                            { dragOver (e, fakeFiles (12), build::DropTarget::optimized); }));
        s.push_back (scene ("map-06-drop-many-light", T::light, useLayered, [] (AgateEditor& e)
                            { dragOver (e, fakeFiles (12), build::DropTarget::slice); }));
        s.push_back (scene ("map-07-drop-one", T::dark, nullptr, [] (AgateEditor& e)
                            { dragOver (e, { "/home/user/Samples/break_96.wav" }, build::DropTarget::slice); }));

        auto narrow = scene ("map-07-drop-minimum", T::dark, nullptr, [] (AgateEditor& e)
                             { dragOver (e, fakeFiles (3), build::DropTarget::chromatic); });
        narrow.width = AgateEditor::minWidth;
        narrow.height = AgateEditor::minHeight;
        s.push_back (narrow);

        s.push_back (scene ("map-08-drop-instrument", T::dark, nullptr, [] (AgateEditor& e)
                            { dragOver (e, { "/home/user/Instruments/Felt Upright.sfz" }, build::DropTarget::optimized); }));

        s.push_back (scene ("map-09-edge-drag", T::dark, useLayered, [mf] (AgateEditor& e)
                            {
                                select (e, { mf (9) }, engine::UiScope::zone);
                                auto& map = mapOf (e);
                                const auto* z = e.getModel().findZone (mf (9)).second;
                                const auto r = map.geometry().zoneRect (*z);
                                map.pointerDown ({ r.getRight() - 1.0f, r.getCentreY() }, {});
                                map.pointerDrag ({ r.getRight() + 30.0f, r.getCentreY() }, {});
                                map.pointerDrag ({ mid (map.geometry().column (z->keyHi + 3)), r.getCentreY() }, {});
                            }));

        s.push_back (scene ("map-10-hover", T::dark, useLayered, [] (AgateEditor& e)
                            {
                                auto& map = mapOf (e);
                                const auto* z = e.getModel().findZone ("z10020004").second;
                                map.pointerMove (map.geometry().zoneRect (*z).getCentre());
                            }));

        s.push_back (scene ("map-11-focus-light", T::light, useLayered, [mf] (AgateEditor& e)
                            {
                                select (e, { mf (11) }, engine::UiScope::zone);
                                mapOf (e).grabKeyboardFocus();
                            }));

        // A real drop still running: the bar's length depends on the machine, so this scene is not byte-stable.
        s.push_back (scene ("map-12-drop-progress", T::dark, nullptr, [] (AgateEditor& e)
                            {
                                auto& map = mapOf (e);
                                const juce::StringArray files { corpusFile ("nsynth-guitar_acoustic_010-024-025.flac").getFullPathName(),
                                                                corpusFile ("nsynth-guitar_acoustic_010-024-075.flac").getFullPathName(),
                                                                corpusFile ("nsynth-guitar_acoustic_010-024-127.flac").getFullPathName(),
                                                                corpusFile ("vsco-PSBassoon_A#1_v2_1.flac").getFullPathName() };
                                map.dropAt (files, map.getDropOverlay().cardOf (build::DropTarget::optimized).getCentre());
                            }));

        auto menu = scene ("map-13-zoom-menu", T::dark, useLayered);
        menu.menu = [] (AgateEditor& e) -> std::pair<juce::Component*, juce::PopupMenu>
        {
            return { &e.getToolbar().getZoom(), mapOf (e).zoomMenu() };
        };
        s.push_back (menu);
        // The integration's sizes (src/ui/DESIGN.md, Snapshot tool): XL in both themes, the minimum in the other theme.
        for (const auto theme : { T::dark, T::light })
        {
            auto x = scene (juce::String ("map-20-xl-") + (theme == T::dark ? "dark" : "light"), theme, useLayered, [mf] (AgateEditor& e)
                            { select (e, { mf (9) }, engine::UiScope::group); });
            x.width = AgateEditor::windowSizes[3].width;
            x.height = AgateEditor::windowSizes[3].height;
            s.push_back (x);
        }
        auto minimumLight = scene ("map-21-minimum-light", T::light, useLayered, [mf] (AgateEditor& e) { select (e, { mf (12) }, engine::UiScope::zone); });
        minimumLight.width = AgateEditor::minWidth;
        minimumLight.height = AgateEditor::minHeight;
        s.push_back (minimumLight);

        return s;
    }

    const SceneRegistration scenes { "map", mapScenes };

    //==============================================================================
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

    const engine::Zone& zoneIn (Rig& rig, const char* id)
    {
        static const engine::Zone none;
        const auto* z = rig.model().findZone (id).second;
        return z != nullptr ? *z : none;
    }

    juce::String steps (juce::UndoManager& history)
    {
        return history.getUndoDescriptions().joinIntoString (", ");
    }

    /** Undoes once and waits for the zone to read `expected` again. */
    template <typename Read>
    bool undoTo (Rig& rig, Read read, int expected)
    {
        rig.editor().getController().undo();
        return waitFor (rig, [&] { return read() == expected; });
    }

    void checkGeometry (Rig& rig, MapView& map)
    {
        const auto& geo = map.geometry();
        auto& strip = rig.editor().getKeyboard();
        check (strip.getKeys() == juce::Range<int> (geo.lo, geo.hi + 1), "the map shows the strip's keys (" + juce::String (geo.lo) + " to " + juce::String (geo.hi) + ")");

        auto aligned = true, tiled = true, found = true;
        const auto stripX = (float) (strip.getScreenX() - map.getScreenX());
        for (int k = geo.lo; k <= geo.hi; ++k)
        {
            const auto c = geo.column (k);
            const auto key = strip.geometry().keySpan (k) + stripX;
            aligned = aligned && key.contains (c.getStart() + c.getLength() * 0.5f);
            if (k < geo.hi)
                tiled = tiled && std::abs (c.getEnd() - geo.column (k + 1).getStart()) < 0.01f;
            found = found && geo.keyAt (c.getStart() + c.getLength() * 0.5f) == k;
        }
        check (aligned, "each key's column lies over its key on the strip");
        check (tiled, "the columns tile the keys without gap or overlap");
        check (found, "keyAt finds each column's key");
        check (std::abs (geo.column (geo.lo).getStart() - (float) MapView::axisWidth) < 0.01f
                   && std::abs (geo.column (geo.hi).getEnd() - (float) map.getWidth()) < 0.01f,
               "the columns run from the velocity axis to the view's right edge (" + juce::String (geo.column (geo.lo).getStart()) + " to "
                   + juce::String (geo.column (geo.hi).getEnd()) + " of " + juce::String (map.getWidth()) + ")");

        auto velocities = true;
        for (int v = 1; v <= 127; ++v)
            velocities = velocities && geo.velocityAt (geo.rowTop ((float) v) + geo.rowHeight() * 0.5f) == v;
        check (velocities, "velocityAt finds each row's velocity, 127 at the top");

        const auto& boxes = map.zoneBoxes();
        auto rects = boxes.size() == 6;
        for (const auto& b : boxes)
            rects = rects && b.rect == geo.zoneRect (*rig.model().findZone (b.id).second);
        check (rects, "one box per zone, on its keys and velocities (" + juce::String ((int) boxes.size()) + ")");
    }

    void checkDrags (Rig& rig, MapView& map)
    {
        auto& m = rig.model();
        auto& history = rig.processor().getUndoManager();
        const auto& geo = map.geometry();

        // An edge: the right one of Trumpet soft (keys C2 … C5) to F#5, in several moves.
        history.clearUndoHistory();
        m.selectZones ({ "z00000004" });
        rig.frames (1);
        auto r = geo.zoneRect (zoneIn (rig, "z00000004"));
        map.pointerDown ({ r.getRight() - 1.0f, r.getCentreY() }, {});
        for (const auto key : { 86, 88, 90 })
        {
            map.pointerDrag ({ mid (geo.column (key)), r.getCentreY() + 2.0f }, {});
            rig.frames (1);
        }
        check (m.inGesture() && zoneIn (rig, "z00000004").keyHi == 90, "the drag shows as it goes (" + juce::String (zoneIn (rig, "z00000004").keyHi) + ")");
        map.pointerUp();
        Rig::pump (20);
        rig.frames (2);
        check (zoneIn (rig, "z00000004").keyHi == 90 && history.getUndoDescriptions().size() == 1
                   && history.getUndoDescription() == "Change zone keys",
               "an edge drag is one undo step, named for the history (" + steps (history) + ")");
        check (undoTo (rig, [&] { return zoneIn (rig, "z00000004").keyHi; }, 84) && ! history.canUndo(), "one undo takes the drag back");

        // The top edge with Snap: to the grid of 8 away from other zones' edges.
        history.clearUndoHistory();
        rig.frames (1);
        r = geo.zoneRect (zoneIn (rig, "z00000004"));
        map.pointerDown ({ r.getCentreX(), r.getY() + 1.0f }, {});
        map.pointerDrag ({ r.getCentreX(), geo.rowTop (101.0f) + 1.0f }, {});
        map.pointerUp();
        Rig::pump (20);
        rig.frames (2);
        check (zoneIn (rig, "z00000004").velHi == 104 && history.getUndoDescriptions().size() == 1,
               "the top edge snaps to the grid of 8 (" + juce::String (zoneIn (rig, "z00000004").velHi) + ", " + steps (history) + ")");
        undoTo (rig, [&] { return zoneIn (rig, "z00000004").velHi; }, 90);

        // ... and to the edge of the zone above it within 6 px: Trumpet loud starts at 91.
        rig.frames (1);
        r = geo.zoneRect (zoneIn (rig, "z00000004"));
        map.pointerDown ({ r.getCentreX(), r.getY() + 1.0f }, {});
        map.pointerDrag ({ r.getCentreX(), geo.rowTop (75.0f) }, {});
        map.pointerDrag ({ r.getCentreX(), geo.rowTop (91.0f) + geo.rowHeight() * 0.5f + 3.0f }, {});
        map.pointerUp();
        Rig::pump (20);
        rig.frames (2);
        check (zoneIn (rig, "z00000004").velHi == 90, "the top edge snaps to the next zone's edge (" + juce::String (zoneIn (rig, "z00000004").velHi) + ")");

        // A move: Upright (keys C0 … C6, root C2) two keys up, its root with it.
        history.clearUndoHistory();
        m.selectZones ({ "z00000006" });
        rig.frames (1);
        r = geo.zoneRect (zoneIn (rig, "z00000006"));
        const auto from = juce::Point<float> (mid (geo.column (40)), r.getCentreY());
        map.pointerDown (from, {});
        map.pointerDrag (from.translated (2.0f, 1.0f), {});
        map.pointerDrag ({ mid (geo.column (42)), from.y + 1.0f }, {});
        map.pointerUp();
        Rig::pump (20);
        rig.frames (2);
        const auto& moved = zoneIn (rig, "z00000006");
        check (moved.keyLo == 26 && moved.keyHi == 98 && moved.rootKey == 50 && moved.velLo == 1 && history.getUndoDescriptions().size() == 1,
               "a move is one step, the root moving with the keys (" + juce::String (moved.keyLo) + " to " + juce::String (moved.keyHi)
                   + ", root " + juce::String (moved.rootKey) + ", " + steps (history) + ")");
        check (undoTo (rig, [&] { return zoneIn (rig, "z00000006").keyLo; }, 24), "its undo puts it back");

        // A press without 3 px of movement is no edit.
        history.clearUndoHistory();
        map.pointerDown (from, {});
        map.pointerDrag (from.translated (1.0f, 1.0f), {});
        map.pointerUp();
        Rig::pump (20);
        check (! history.canUndo(), "a click is no edit");

        // Alt-drag copies into the same group; the copy is selected, the original stays.
        history.clearUndoHistory();
        m.selectZones ({ "z00000004" });
        rig.frames (1);
        r = geo.zoneRect (zoneIn (rig, "z00000004"));
        const auto inside = juce::Point<float> (mid (geo.column (60)), r.getCentreY());
        map.pointerDown (inside, juce::ModifierKeys::altModifier);
        map.pointerDrag ({ mid (geo.column (72)), inside.y }, juce::ModifierKeys::altModifier);
        map.pointerUp();
        Rig::pump (20);
        rig.frames (2);
        const auto* trumpet = m.findGroup ("g00000002");
        const auto copied = trumpet != nullptr && trumpet->zones.size() == 3 && ! m.selectedZones().empty()
                            && m.selectedZones().front() != "z00000004";
        const auto* copy = copied ? m.findZone (m.selectedZones().front()).second : nullptr;
        check (copied && copy != nullptr && copy->keyLo == 60 && copy->keyHi == 96 && zoneIn (rig, "z00000004").keyLo == 48
                   && copy->handle != zoneIn (rig, "z00000004").handle && history.getUndoDescription() == "Copy zones",
               "Alt-drag copies the zone an octave up into its group, the copy selected (" + steps (history) + ")");
        check (undoTo (rig, [&] { const auto* g = m.findGroup ("g00000002"); return g != nullptr ? (int) g->zones.size() : -1; }, 2),
               "its undo removes the copy");

    }

    /** On the layered instrument, where the map has empty keys: a band selects what it touches, a click clears. */
    void checkBand (Rig& rig, MapView& map)
    {
        auto& m = rig.model();
        rig.processor().setInstrumentData (layeredInstrument(), {});
        testing::waitUntilSettled (rig.processor());
        waitFor (rig, [&] { return m.findGroup ("g10000001") != nullptr; });
        rig.frames (2);

        const auto& geo = map.geometry();
        m.selectZones ({});
        rig.frames (1);
        const auto from = juce::Point<float> (mid (geo.column (25)), geo.rowTop (124.0f));
        map.pointerDown (from, {});
        map.pointerDrag (from.translated (10.0f, 10.0f), {});
        map.pointerDrag ({ mid (geo.column (40)), geo.rowTop (100.0f) }, {});
        map.pointerUp();
        auto selected = m.selectedZones();
        std::sort (selected.begin(), selected.end());
        check (selected == std::vector<juce::String> { "z10020000", "z10020001" },
               "a band selects the zones it touches (" + juce::StringArray (selected.data(), (int) selected.size()).joinIntoString (", ") + ")");
        check (! rig.processor().getUndoManager().canUndo() || rig.processor().getUndoManager().getUndoDescription() != "Move zones",
               "a band is no edit");

        map.pointerDown (from, {});
        map.pointerUp();
        check (m.selectedZones().empty(), "a click on an empty spot clears the zones' selection");

        map.pointerDown (geo.zoneRect (*m.findZone ("z10010004").second).getCentre(), {});
        map.pointerUp();
        map.pointerDown (geo.zoneRect (*m.findZone ("z10010006").second).getCentre(), juce::ModifierKeys::shiftModifier);
        map.pointerUp();
        check (m.selectedZones() == std::vector<juce::String> { "z10010006", "z10010004" }, "Shift-click adds a zone as the focus");
    }

    void checkStackSpread (Rig& rig)
    {
        auto& m = rig.model();
        auto& history = rig.processor().getUndoManager();
        history.clearUndoHistory();

        const std::vector<juce::String> ensemble { "z00000001", "z00000002", "z00000003" };
        m.edit ("Spread zones", [&] (engine::Instrument& i) { ui::mapedit::spread (i, ensemble); });
        rig.frames (1);
        const auto& a = zoneIn (rig, "z00000001");
        const auto& b = zoneIn (rig, "z00000002");
        const auto& c = zoneIn (rig, "z00000003");
        check (a.keyLo == 0 && a.keyHi == 52 && b.keyLo == 53 && b.keyHi == 63 && c.keyLo == 64 && c.keyHi == 127
                   && a.velLo == 1 && c.velHi == 127 && history.getUndoDescriptions().size() == 1,
               "Spread puts distinct roots over the keys to the midpoints (" + juce::String (a.keyHi) + ", " + juce::String (b.keyHi) + ")");

        m.edit ("Stack zones", [&] (engine::Instrument& i) { ui::mapedit::stack (i, ensemble); });
        rig.frames (1);
        const auto& sa = zoneIn (rig, "z00000001");
        const auto& sb = zoneIn (rig, "z00000002");
        const auto& sc = zoneIn (rig, "z00000003");
        check (sb.keyLo == sa.keyLo && sc.keyHi == sa.keyHi && sa.velLo == 1 && sa.velHi == 42 && sb.velLo == 43 && sb.velHi == 84
                   && sc.velLo == 85 && sc.velHi == 127 && history.getUndoDescriptions().size() == 2,
               "Stack puts them on the focus zone's keys in three equal layers (" + juce::String (sb.velLo) + ", " + juce::String (sc.velLo) + ")");

        auto same = engine::Instrument {};
        same.groups.push_back ({});
        for (int i = 0; i < 3; ++i)
        {
            engine::Zone z;
            z.id = "z" + juce::String (i);
            z.rootKey = 36;
            z.keyLo = 30;
            z.keyHi = 40;
            z.velLo = 1 + 40 * i;
            same.groups[0].zones.push_back (z);
        }
        ui::mapedit::spread (same, { "z0", "z1", "z2" });
        const auto& zs = same.groups[0].zones;
        check (zs[0].keyLo == 30 && zs[1].keyLo == 31 && zs[2].keyLo == 32 && zs[2].keyHi == 32 && zs[1].rootKey == 37,
               "Spread of one root puts the zones a key apart, each root moving with its zone");

        undoTo (rig, [&] { return zoneIn (rig, "z00000002").velLo; }, 1);
        undoTo (rig, [&] { return zoneIn (rig, "z00000001").keyHi; }, 50);
    }

    void checkNudges (Rig& rig, MapView& map)
    {
        auto& m = rig.model();
        auto& history = rig.processor().getUndoManager();
        history.clearUndoHistory();
        m.selectZones ({ "z00000006" });
        rig.frames (1);

        for (int i = 0; i < 3; ++i)
            map.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        map.endNudge();
        rig.frames (2);
        map.keyPressed (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0));
        map.endNudge();
        Rig::pump (20);
        rig.frames (2);
        const auto& z = zoneIn (rig, "z00000006");
        check (z.keyLo == 27 && z.keyHi == 99 && z.rootKey == 51 && z.velHi == 119 && history.getUndoDescriptions().size() == 2,
               "a burst of arrows is one step, Shift moves the upper edge by Snap's 8 (" + juce::String (z.keyLo) + ", vel "
                   + juce::String (z.velHi) + ", " + steps (history) + ")");
        undoTo (rig, [&] { return zoneIn (rig, "z00000006").velHi; }, 127);
        check (undoTo (rig, [&] { return zoneIn (rig, "z00000006").keyLo; }, 24), "two undos take both bursts back");

        map.keyPressed (juce::KeyPress (juce::KeyPress::pageDownKey));
        check (m.selectedZones().size() == 1 && m.selectedZones().front() != "z00000006", "Page Down moves the focus to the next zone");
        check (map.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) && m.selectedZones().empty(), "Escape clears the zones' selection");
    }

    void checkLighting (Rig& rig, MapView& map)
    {
        auto& m = rig.model();
        m.selectZones ({});
        rig.frames (3);
        const auto renders = map.baseRenders();
        const auto full = map.fullRepaints();

        // Idle: nothing asked for, nothing drawn again.
        auto idle = true;
        for (int i = 0; i < 120; ++i)
        {
            rig.frames (1);
            idle = idle && map.frameRepaints().empty();
        }
        check (idle && map.baseRenders() == renders && map.fullRepaints() == full, "idle frames repaint nothing and render no map image");

        const auto agrees = [&]
        {
            const auto& tele = m.telemetry();
            const auto litNow = map.litZones();
            for (const auto& box : map.zoneBoxes())
            {
                const auto lit = std::find (litNow.begin(), litNow.end(), box.id) != litNow.end();
                if (lit != (tele.voicesOn (box.handle) > 0))
                    return false;
            }
            return true;
        };

        // A key on the strip's channel lights the Ensemble's Viola (keys B2 … D4; G2 plays it).
        m.playKey (55, 0.8f, true);
        std::vector<juce::Rectangle<int>> asked;
        auto follows = true;
        for (int i = 0; i < 30 && map.litZones().empty(); ++i)
        {
            rig.audio (1.0 / 60.0);
            rig.frames (1);
            follows = follows && agrees();
            asked = map.frameRepaints();
        }
        const auto lit = map.litZones();
        const auto viola = map.geometry().zoneRect (zoneIn (rig, "z00000002"));
        check (lit == std::vector<juce::String> { "z00000002" }, "the zone a note plays lights (" + juce::String (lit.empty() ? "none" : lit.front()) + ")");
        check (follows && agrees(), "every frame, the lit zones are the zones the telemetry has voices on");
        const auto bounds = asked.size() == 1 ? asked.front() : juce::Rectangle<int>();
        check (asked.size() == 1 && bounds.contains (viola.getSmallestIntegerContainer().getIntersection (map.getLocalBounds()))
                   && bounds.getWidth() * bounds.getHeight() < map.getWidth() * map.getHeight() / 2,
               "lighting repaints only the zone's rectangle (" + bounds.toString() + ")");
        check (map.baseRenders() == renders && map.fullRepaints() == full, "lighting renders no map image again and repaints nothing whole");

        rig.audio (0.5);
        rig.frames (1);
        m.playKey (55, 0.0f, false);
        asked.clear();
        for (int i = 0; i < 240 && ! map.litZones().empty(); ++i)
        {
            rig.audio (1.0 / 60.0);
            rig.frames (1);
            follows = follows && agrees();
            asked = map.frameRepaints();
        }
        check (map.litZones().empty() && follows, "the zone goes dark when its voice ends, following the telemetry");
        check (asked.size() == 1 && asked.front().contains (viola.getSmallestIntegerContainer().getIntersection (map.getLocalBounds()))
                   && map.baseRenders() == renders,
               "going dark repaints the same rectangle alone");
    }

    void checkDropTargets (MapView& map)
    {
        auto& overlay = map.getDropOverlay();
        const auto files = fakeFiles (12);
        const auto centre = [&] (build::DropTarget t) { return overlay.cardOf (t).getCentre(); };

        map.fileDragEnter (files, 100, 100);
        check (overlay.isActive() && overlay.isVisible(), "a file drag shows the drop targets");
        auto many = true;
        for (const auto t : DropOverlay::targets)
        {
            const auto expected = t == build::DropTarget::slice || t == build::DropTarget::zonePerNote ? std::optional<build::DropTarget>()
                                                                                                        : std::optional<build::DropTarget> (t);
            many = many && overlay.targetAt (centre (t)) == expected;
        }
        check (many, "for many files each card is its target, Slice and Zone per note dimmed and no target");
        check (! overlay.targetAt ({ 4.0f, (float) map.getHeight() - 4.0f }).has_value(), "outside the cards is no target");

        map.fileDragMove (files, (int) centre (build::DropTarget::velocityStack).x, (int) centre (build::DropTarget::velocityStack).y);
        check (overlay.hotTarget() == build::DropTarget::velocityStack, "the card under the pointer is hot");
        map.fileDragExit (files);
        check (! overlay.isActive() && ! overlay.isVisible(), "leaving the map takes the targets away");

        const juce::StringArray one { "/home/user/break.wav" };
        map.fileDragEnter (one, 10, 10);
        auto all = true;
        for (const auto t : DropOverlay::targets)
            all = all && overlay.targetAt (centre (t)) == t;
        check (all, "one audio file can go to every target");
        map.fileDragExit (one);

        const juce::StringArray folder { "/home/user/Samples/Felt" };
        map.fileDragEnter (folder, 10, 10);
        check (! overlay.targetAt (centre (build::DropTarget::slice)).has_value(), "a folder may hold many files: Slice dimmed");
        map.fileDragExit (folder);

        const auto loadOf = [&] (const juce::StringArray& dragged)
        {
            map.fileDragEnter (dragged, 10, 10);
            const auto load = overlay.getLoad();
            map.fileDragExit (dragged);
            return load;
        };
        const auto realFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getFullPathName();
        check (loadOf (files) == "12 files" && loadOf (one) == "1 file" && loadOf ({ realFolder }) == "1 folder"
                   && loadOf ({ realFolder, one[0] }) == "2 items",
               "the drag says files, folders or both");

        const juce::StringArray instrument { "/home/user/Felt Upright.sfz" };
        map.fileDragEnter (instrument, 10, 10);
        check (overlay.opensInstrument() && ! overlay.targetAt (centre (build::DropTarget::optimized)).has_value(),
               "an instrument file alone opens instead of mapping");
        map.fileDragExit (instrument);

        auto inside = true, apart = true;
        for (size_t i = 0; i < DropOverlay::targets.size(); ++i)
        {
            const auto a = overlay.cardOf (DropOverlay::targets[i]);
            inside = inside && overlay.getLocalBounds().toFloat().contains (a);
            if (i + 1 < DropOverlay::targets.size())
                apart = apart && ! a.intersects (overlay.cardOf (DropOverlay::targets[i + 1]));
        }
        check (inside && apart, "the cards lie inside the map and apart (" + overlay.getLocalBounds().toString() + ")");

        juce::Array<juce::var> list { juce::var ("/a/one.wav"), juce::var ("relative.wav"), juce::var ("/b/two.flac") };
        check (MapView::filesIn (juce::var (list)) == juce::StringArray { "/a/one.wav", "/b/two.flac" }
                   && MapView::filesIn ("/a/one.wav\n/b/two.flac") == juce::StringArray { "/a/one.wav", "/b/two.flac" },
               "an internal drag's description gives its absolute paths");
        check (DropOverlay::pattern (files) == "felt_mf_*.flac", "the files' pattern (" + DropOverlay::pattern (files) + ")");
    }

    void checkRealDrops (Rig& rig, MapView& map)
    {
        auto& m = rig.model();
        auto& history = rig.processor().getUndoManager();
        history.clearUndoHistory();
        const auto groups = m.instrument().groups.size();
        const juce::StringArray files { corpusFile ("nsynth-guitar_acoustic_010-024-025.flac").getFullPathName(),
                                        corpusFile ("nsynth-guitar_acoustic_010-024-075.flac").getFullPathName(),
                                        corpusFile ("nsynth-guitar_acoustic_010-024-127.flac").getFullPathName() };

        map.dropAt (files, map.getDropOverlay().cardOf (build::DropTarget::chromatic).getCentre());
        const auto op = map.getDropProgress().operation();
        check (op != nullptr, "a release over Chromatic starts the drop");
        const auto finished = waitFor (rig, [&] { return op != nullptr && op->finished() && m.instrument().groups.size() == groups + 1; });
        rig.frames (3);
        const auto* g = finished ? &m.instrument().groups.back() : nullptr;
        check (g != nullptr && g->zones.size() == 3 && g->zones[0].keyLo == 36 && g->zones[2].keyLo == 38
                   && history.getUndoDescriptions().size() == 1,
               "Chromatic maps three files from C1 as one undo step (" + steps (history) + ")");
        check (g != nullptr && ! m.selectedGroups().empty() && m.selectedGroups().front() == g->id, "the dropped group is selected");
        check (! map.getDropProgress().isVisible(), "the progress strip goes once the drop ends");
        check (undoTo (rig, [&] { return (int) m.instrument().groups.size(); }, (int) groups), "one undo takes the drop back");

        // Cancel while Optimized analyses: nothing added, no step.
        history.clearUndoHistory();
        map.dropAt (files, map.getDropOverlay().cardOf (build::DropTarget::optimized).getCentre());
        const auto running = map.getDropProgress().operation();
        rig.frames (1);
        const auto shown = map.getDropProgress().isVisible();
        if (map.getDropProgress().cancelButton().onClick != nullptr)
            map.getDropProgress().cancelButton().onClick();
        waitFor (rig, [&] { return running != nullptr && running->finished(); });
        rig.frames (2);
        check (shown && running != nullptr && running->status() == build::Operation::Status::cancelled
                   && m.instrument().groups.size() == groups && ! history.canUndo() && ! map.getDropProgress().isVisible(),
               "Cancel stops a running drop: nothing added, no step");

        map.dropAt (files, { 4.0f, (float) map.getHeight() - 4.0f });
        check (map.getDropProgress().operation() == running, "a release outside the cards drops nothing");
    }

    void checkHelpAndContrast (Rig& rig, MapView& map)
    {
        auto& m = rig.model();
        const auto* z = m.findZone ("z00000005").second;
        map.pointerMove (map.geometry().zoneRect (*z).getCentre());
        rig.frames (1);
        const auto help = rig.editor().getStatusLine().shownHelp();
        check (help.title == "Trumpet C3 loud" && help.text.contains ("group 2") && help.text.contains ("91"),
               "the zone under the pointer shows in the status line (" + help.title + ": " + help.text + ")");

        for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
        {
            const auto& t = wb::theme::tokens (name);
            const auto light = name == wb::ThemeName::light;
            auto worstNumber = 21.0, worstLitNumber = 21.0, worstEdge = 21.0, worstOutline = 21.0, worstVeil = 21.0;
            for (int i = 0; i < wb::Tokens::categoryCount; ++i)
            {
                const auto& c = t.category (i);
                const auto wash = t.canvas.overlaidWith (c.fill.withAlpha (MapView::washAlpha (light)));
                worstNumber = std::min (worstNumber, wb::theme::contrast (t.text, wash));
                worstLitNumber = std::min (worstLitNumber, wb::theme::contrast (t.onAccent, c.fill));
                worstEdge = std::min (worstEdge, wb::theme::contrast (c.text, t.canvas));
                worstOutline = std::min (worstOutline, wb::theme::contrast (t.accentText, wash));
                worstVeil = std::min (worstVeil, wb::theme::contrast (t.secondary, c.fill.overlaidWith (t.canvas.withAlpha (0.88f))));
            }
            const auto theme = juce::String (light ? "Light" : "Dark") + ": ";
            check (worstNumber >= 4.5, theme + "a group's number on its zone's wash, 4.5:1 (" + juce::String (worstNumber, 2) + ")");
            check (worstLitNumber >= 4.5, theme + "the number on a lit zone, 4.5:1 (" + juce::String (worstLitNumber, 2) + ")");
            check (worstEdge >= 3.0, theme + "a zone's edge on the canvas, 3:1 (" + juce::String (worstEdge, 2) + ")");
            check (worstOutline >= 3.0, theme + "the selection's outline on a zone's wash, 3:1 (" + juce::String (worstOutline, 2) + ")");
            check (wb::theme::contrast (t.accentText, t.canvas) >= 3.0, theme + "the handles and the outline on the canvas, 3:1");
            check (worstVeil >= 4.5, theme + "the drop's words on the veil over a lit zone, 4.5:1 (" + juce::String (worstVeil, 2) + ")");
            check (wb::theme::contrast (t.accentText, t.selectedTint) >= 4.5, theme + "the hot card's words on its tint, 4.5:1");
        }
    }


    /** On the layered instrument: the frame with notes playing, the lit zones' repaints, a full repaint of the view. */
    void checkCost (Rig& rig, MapView& map)
    {
        const auto paintAt = [&] (float scale, juce::Rectangle<int> clip)
        {
            juce::Image image (juce::Image::ARGB, juce::roundToInt ((float) map.getWidth() * scale), juce::roundToInt ((float) map.getHeight() * scale), true);
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (scale));
            g.reduceClipRegion (clip);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            map.paintEntireComponent (g, false);
            return juce::Time::getMillisecondCounterHiRes() - start;
        };

        const auto all = map.getLocalBounds();
        const auto cold1 = paintAt (1.0f, all);
        auto warm1 = 0.0, warm2 = 0.0;
        for (int i = 0; i < 10; ++i)
            warm1 += paintAt (1.0f, all) / 10.0;
        const auto cold2 = paintAt (2.0f, all);
        for (int i = 0; i < 10; ++i)
            warm2 += paintAt (2.0f, all) / 10.0;
        const auto renders = map.baseRenders();

        auto frameMs = 0.0, paintMs = 0.0;
        auto repaints = 0;
        for (int i = 0; i < 600; ++i)
        {
            if (i % 30 == 0)
                rig.model().playKey (37 + 3 * ((i / 30) % 20), 0.6f, true);
            if (i % 30 == 20)
                rig.model().playKey (37 + 3 * ((i / 30) % 20), 0.0f, false);
            rig.audio (1.0 / 60.0);
            rig.model().tick (1.0 / 60.0);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            map.frame (1.0 / 60.0);
            frameMs += juce::Time::getMillisecondCounterHiRes() - start;
            for (const auto& r : map.frameRepaints())
            {
                paintMs += paintAt (2.0f, r);
                ++repaints;
            }
        }
        double loads[3] {};
   #if defined (__unix__) || defined (__APPLE__)
        getloadavg (loads, 3);
   #endif
        std::printf ("  Map: frame %.4f ms, lit repaints %.4f ms per frame at 2x (%d in 600 frames); full repaint cold %.2f ms, warm %.2f ms "
                     "at 1x; cold %.2f ms, warm %.2f ms at 2x; load average %.2f%s\n",
                     frameMs / 600.0, paintMs / 600.0, repaints, cold1, warm1, cold2, warm2, loads[0], loads[0] > 2.0 ? " (void: above 2)" : "");
        check (repaints > 0 && map.baseRenders() == renders, "playing notes repaints lit zones and renders no map image");
        check ((frameMs + paintMs) / 600.0 < 0.5, "the view's frame and its repaints cost under half a millisecond a frame");
    }

    void checkPointers()
    {
        Rig rig;
        rig.model().setView (engine::UiView::map);
        rig.frames (2);
        auto& map = mapOf (rig.editor());
        const auto* soft = "z00000004";
        rig.model().selectZones ({ soft });
        rig.frames (2);
        const auto r = map.geometry().zoneRect (zoneIn (rig, soft));
        const auto column = map.geometry().column (zoneIn (rig, soft).keyHi);
        checkOnePointer (rig, { map, { mid (column), r.getCentreY() }, { column.getLength() * 2.0f, 0.0f },
                                [&] { return (double) zoneIn (rig, soft).keyHi; }, nullptr }, "The map's zone edge");

        // A second finger's tap on another zone, while the first holds this one's edge.
        using myzel::testing::pointerAt;
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource(), finger = myzel::testing::secondPointer();
        const auto from = juce::Point<float> (mid (column), r.getCentreY()), other = map.geometry().zoneRect (zoneIn (rig, "z00000006")).getCentre();
        rig.model().selectZones ({ soft });
        map.mouseDown (pointerAt (mouse, map, from, from, false));
        map.mouseDown (pointerAt (finger, map, other, other, false));
        map.mouseUp (pointerAt (finger, map, other, other, false));
        check (rig.model().selectedZones() == std::vector<juce::String> { soft }, "a second finger's tap on another zone selects nothing");
        map.mouseUp (pointerAt (mouse, map, from, from, false));
        rig.processor().getUndoManager().clearUndoHistory();
    }

    const CheckRegistration checks { "map", [] (Rig& rig)
    {
        rig.model().setView (engine::UiView::map);
        rig.frames (2);
        auto& map = mapOf (rig.editor());
        check (map.isShowing() && map.getWidth() > 400, "the Map is the shown view");

        checkGeometry (rig, map);
        checkDrags (rig, map);
        checkStackSpread (rig);
        checkNudges (rig, map);
        checkLighting (rig, map);
        checkDropTargets (map);
        checkHelpAndContrast (rig, map);
        checkRealDrops (rig, map);
        checkBand (rig, map);
        checkCost (rig, map);
        checkPointers();
    } };
}

} // namespace agate::snapshot
