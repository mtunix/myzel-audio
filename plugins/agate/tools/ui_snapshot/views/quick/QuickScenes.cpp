// Quick's scenes and self-test checks (src/ui/DESIGN.md, Quick; Snapshot tool).

#include <cstdlib>

#include "OnePointer.h"
#include "Programme.h"
#include "Registry.h"

#include "common/testing/UiTestKit.h"
#include "common/ui/workbench/UserSettings.h"
#include "dsp/build/Quick.h"
#include "dsp/build/Samples.h"
#include "dsp/engine/InstrumentModel.h"
#include "plugin/InstrumentBuilder.h"
#include "support/ProcessorRig.h"
#include "ui/UiState.h"
#include "ui/views/quick/QuickView.h"

namespace agate::snapshot
{

namespace
{
    using ui::QuickView;
    using ui::quick::QuickWave;
    using T = wb::ThemeChoice;
    namespace uistate = ui::uistate;

    QuickView& quickOf (AgateEditor& e) { return dynamic_cast<QuickView&> (e.getView (ui::ViewKind::quick)); }

    juce::File breakFile()
    {
        return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile ("egmd-117_rock_95_beat_4-4_8-36a6e8.flac");
    }

    /** A host at 120 BPM, stopped: Follow tempo has a tempo to follow. */
    struct TempoHead final : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setBpm (120.0);
            p.setTimeSignature (TimeSignature { 4, 4 });
            p.setIsPlaying (false);
            return p;
        }
    };

    TempoHead& tempoHead()
    {
        static TempoHead head;
        return head;
    }

    /** The excerpt's drum hits from the corpus's onset list, hits closer than 200 ms merged: a low-sensitivity transient pass. */
    std::vector<std::int64_t> onsetMarkers (double rate, std::int64_t frames, int most)
    {
        juce::StringArray lines;
        breakFile().withFileExtension ("onsets.tsv").readLines (lines);
        std::vector<std::int64_t> markers;
        for (int i = 1; i < lines.size() && (int) markers.size() < most; ++i)
        {
            const auto t = lines[i].upToFirstOccurrenceOf ("\t", false, false).getDoubleValue();
            const auto f = (std::int64_t) std::llround (t * rate);
            if (lines[i].isEmpty() || f >= frames)
                continue;
            if (markers.empty() || f - markers.back() > (std::int64_t) (0.2 * rate))
                markers.push_back (f);
        }
        return markers;
    }

    enum class Shape { empty, classic, loop, oneShot, slice, record };

    /** One group on the drum break, as Quick shows it: the kind of sound each scene and check starts from. */
    engine::Instrument quickInstrument (Shape shape)
    {
        auto instrument = testInstrument();
        instrument.meta.name = "Break";
        instrument.groups.clear();
        instrument.quick = engine::QuickSettings {};
        juce::Random random (0x51756963);

        engine::Group g;
        g.id = "g20000001";
        // Empty, it is what a new instrument's factory makes (InstrumentModel: "Group 1"); the break names it once loaded.
        g.name = shape == Shape::empty || shape == Shape::record ? "Group 1" : "Break";
        instrument.groups.push_back (g);

        if (shape == Shape::empty || shape == Shape::record)
        {
            instrument.quick->mode = shape == Shape::record ? engine::QuickMode::record : engine::QuickMode::classic;
            build::dropUnusedSamples (instrument);
            engine::assignHandles (instrument);
            return instrument;
        }

        const auto probed = build::probeFile (breakFile());
        const auto sampleId = build::addSample (instrument, probed, {}, random);
        const auto rate = probed.info.rate;
        const auto frames = probed.info.frames;

        auto z = testing::zoneOf ("z20000001", sampleId, 60);
        z.name = breakFile().getFileName();
        engine::FlexSettings flex;
        flex.enabled = true;
        flex.mode = engine::FlexMode::followTempo;
        flex.tempo = 95.0;
        flex.tempoSource = engine::TempoSource::manual;
        z.flex = flex;
        if (shape == Shape::loop)
        {
            z.loop.mode = engine::LoopMode::forward;
            z.loop.start = frames / 2;
            z.loop.end = frames - frames / 8;
            z.loop.crossfade = (std::int64_t) (0.08 * rate);
        }
        if (shape == Shape::oneShot)
        {
            z.oneShot = true;
            z.fadeIn = (std::int64_t) (0.25 * rate);
            z.fadeOut = (std::int64_t) (0.6 * rate);
            z.end = frames - frames / 6;
            instrument.quick->mode = engine::QuickMode::oneShot;
        }
        instrument.groups.front().zones.push_back (z);
        build::dropUnusedSamples (instrument);

        if (shape == Shape::slice)
        {
            auto settings = instrument.quick->slice;
            settings.sensitivity = 0.62f;
            instrument = build::applySlices (std::move (instrument), onsetMarkers (rate, frames, 16), frames, rate, settings, flex, random);
        }
        engine::validate (instrument, [] (const engine::ValidationIssue&) {}, random);
        engine::assignHandles (instrument);
        return instrument;
    }

    void use (AgateProcessor& p, juce::ValueTree& ui, Shape shape, bool sidebar)
    {
        p.setPlayHead (&tempoHead());
        p.setInstrumentData (quickInstrument (shape), {});
        if (! testing::waitUntilSettled (p))
            check (false, "the Quick instrument loads");
        ui.setProperty (uistate::displayView, "quick", nullptr);
        ui.setProperty (uistate::sidebarOpen, sidebar, nullptr);
    }

    std::function<void (AgateProcessor&, juce::ValueTree&)> using_ (Shape shape, bool sidebar = false)
    {
        return [shape, sidebar] (AgateProcessor& p, juce::ValueTree& ui) { use (p, ui, shape, sidebar); };
    }

    /** The view once the sound's picture is read (its own thread), a slice selected where asked. */
    void settle (AgateEditor& e, int slice = -1)
    {
        auto& q = quickOf (e);
        for (int i = 0; i < 400 && q.getPeaks().summary() == nullptr && q.quick().has_value() && q.quick()->sampleId.isNotEmpty(); ++i)
        {
            juce::Thread::sleep (5);
            q.frame (1.0 / 60.0);
        }
        q.frame (1.0 / 60.0);
        if (slice >= 0 && q.quick().has_value() && slice < (int) q.quick()->slices.size())
            q.getWave().onSelect (slice);
        e.resized();
    }

    std::vector<Scene> quickScenes()
    {
        std::vector<Scene> s;
        for (const auto theme : { T::dark, T::light })
        {
            const juce::String suffix = theme == T::dark ? "-dark" : "-light";
            auto main = scene ("quick-01-slice" + suffix, theme, using_ (Shape::slice), [] (AgateEditor& e) { settle (e, 5); });
            main.scales = { 1.0f, 2.0f };
            main.named = "Break";
            s.push_back (main);
            s.push_back (scene ("quick-03-classic-loop" + suffix, theme, using_ (Shape::loop), [] (AgateEditor& e) { settle (e); }));
            s.push_back (scene ("quick-05-record" + suffix, theme, using_ (Shape::record), [] (AgateEditor& e) { settle (e); }));
        }

        s.push_back (scene ("quick-02-sidebar-dark", T::dark, using_ (Shape::slice, true), [] (AgateEditor& e) { settle (e, 2); }));
        s.push_back (scene ("quick-04-oneshot-dark", T::dark, using_ (Shape::oneShot), [] (AgateEditor& e) { settle (e); }));
        s.push_back (scene ("quick-06-empty-dark", T::dark, using_ (Shape::empty), [] (AgateEditor& e) { settle (e); }));

        s.push_back (scene ("quick-07-not-quick-dark", T::dark, [] (AgateProcessor&, juce::ValueTree& ui)
                            { ui.setProperty (uistate::displayView, "quick", nullptr); }));

        auto small = scene ("quick-08-minimum-dark", T::dark, using_ (Shape::slice, true), [] (AgateEditor& e) { settle (e, 9); });
        small.width = AgateEditor::minWidth;
        small.height = AgateEditor::minHeight;
        s.push_back (small);

        auto large = scene ("quick-09-large-light", T::light, using_ (Shape::slice, true), [] (AgateEditor& e) { settle (e, 3); });
        large.width = 1680;
        large.height = 980;
        s.push_back (large);

        s.push_back (scene ("quick-10-zoom-dark", T::dark, [] (AgateProcessor& p, juce::ValueTree& ui)
                            {
                                use (p, ui, Shape::slice, false);
                                ui.setProperty (uistate::quickZoom, "4", nullptr);
                            },
                            [] (AgateEditor& e) { settle (e, 6); }));

        s.push_back (scene ("quick-11-help-dark", T::dark, using_ (Shape::slice), [] (AgateEditor& e)
                            {
                                settle (e, 5);
                                hover (e, quickOf (e).getSensitivity());
                            }));

        s.push_back (scene ("quick-12-focus-dark", T::dark, using_ (Shape::slice), [] (AgateEditor& e)
                            {
                                settle (e, 5);
                                quickOf (e).getWave().grabKeyboardFocus();
                            }));

        auto menu = scene ("quick-13-slice-by-menu-dark", T::dark, using_ (Shape::slice), [] (AgateEditor& e) { settle (e, 5); });
        menu.menu = [] (AgateEditor& e) -> std::pair<juce::Component*, juce::PopupMenu>
        {
            juce::PopupMenu m;
            m.addItem (1, "Transients", true, true);
            m.addItem (2, "Beats");
            m.addItem (3, "Equal divisions");
            m.addItem (4, "Manual");
            return { &quickOf (e).getSliceBy(), m };
        };
        s.push_back (menu);
        // The integration's sizes (src/ui/DESIGN.md, Snapshot tool): XL in both themes, the minimum in the other theme.
        for (const auto theme : { T::dark, T::light })
        {
            auto x = scene (juce::String ("quick-20-xl-") + (theme == T::dark ? "dark" : "light"), theme, using_ (Shape::slice, true),
                            [] (AgateEditor& e) { settle (e, 5); });
            x.width = AgateEditor::windowSizes[3].width;
            x.height = AgateEditor::windowSizes[3].height;
            s.push_back (x);
        }
        auto smallLight = scene ("quick-21-minimum-light", T::light, using_ (Shape::slice, true), [] (AgateEditor& e) { settle (e, 9); });
        smallLight.width = AgateEditor::minWidth;
        smallLight.height = AgateEditor::minHeight;
        s.push_back (smallLight);

        return s;
    }

    const SceneRegistration scenes { "quick", quickScenes };

    //==============================================================================
    template <typename Done>
    bool waitFor (Rig& rig, Done done, int ms = 20000)
    {
        auto& host = rig.processor().getInstrumentHost();
        for (int i = 0; i < ms / 5; ++i)
        {
            if (done())
                return true;
            host.service();
            Rig::pump (5);
            rig.frames (1);
        }
        return done();
    }

    bool idle (Rig& rig)
    {
        return rig.model().builder().running().empty() && rig.processor().getInstrumentHost().isSettled();
    }

    /** The sound as the instrument holds it, run-time handles aside. */
    std::vector<engine::Zone> zonesOf (const engine::Instrument& i)
    {
        auto zones = i.groups.empty() ? std::vector<engine::Zone> {} : i.groups.front().zones;
        for (auto& z : zones)
            z.handle = engine::noHandle;
        return zones;
    }

    engine::QuickMode modeOf (Rig& rig)
    {
        const auto v = build::quickView (rig.model().instrument());
        return v.has_value() ? v->mode : engine::QuickMode::classic;
    }

    juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> pos, juce::Point<float> down, int clicks = 1, juce::ModifierKeys mods = {})
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, clicks,
                 pos != down };
    }

    void load (Rig& rig, Shape shape)
    {
        rig.processor().setPlayHead (&tempoHead());
        rig.processor().setInstrumentData (quickInstrument (shape), {});
        testing::waitUntilSettled (rig.processor());
        waitFor (rig, [&] { return rig.model().findGroup ("g20000001") != nullptr; });
        rig.model().setView (engine::UiView::quick);
        rig.play (0.05);
        rig.frames (2);
    }

    bool sentence (const juce::String& text)
    {
        return text.endsWithChar ('.') && ! text.contains (". ") && ! text.contains ("! ") && ! text.contains ("? ");
    }

    void checkModes (Rig& rig)
    {
        auto& c = rig.editor().getController();
        auto& history = rig.processor().getUndoManager();
        auto& q = quickOf (rig.editor());

        const auto round = [&] (engine::QuickMode from, engine::QuickMode via, const char* what)
        {
            waitFor (rig, [&] { return idle (rig) && modeOf (rig) == from; });
            const auto before = zonesOf (rig.model().instrument());
            history.clearUndoHistory();
            q.getModes().setIndex ((int) via);
            const auto switched = waitFor (rig, [&] { return idle (rig) && modeOf (rig) == via; });
            const auto steps = history.canUndo();
            q.getModes().setIndex ((int) from);
            const auto back = waitFor (rig, [&] { return idle (rig) && modeOf (rig) == from; });
            const auto same = zonesOf (rig.model().instrument()) == before;
            check (switched && back && same && steps, juce::String (what) + ": there and back, the sound as it was");

            // Each switch is one step: one undo goes back across it.
            c.undo();
            const auto undone = waitFor (rig, [&] { return idle (rig) && modeOf (rig) == via; });
            c.undo();
            const auto undoneTwice = waitFor (rig, [&] { return idle (rig) && modeOf (rig) == from; }) && zonesOf (rig.model().instrument()) == before;
            check (undone && undoneTwice && ! history.canUndo(), juce::String (what) + ": each switch one undo step");
        };

        load (rig, Shape::slice);
        round (engine::QuickMode::slice, engine::QuickMode::classic, "Slice to Classic");
        round (engine::QuickMode::slice, engine::QuickMode::oneShot, "Slice to One Shot");
        load (rig, Shape::loop);
        round (engine::QuickMode::classic, engine::QuickMode::oneShot, "Classic to One Shot");
        round (engine::QuickMode::classic, engine::QuickMode::record, "Classic to Record");
        round (engine::QuickMode::classic, engine::QuickMode::slice, "Classic to Slice");
    }

    void checkSliceEdits (Rig& rig)
    {
        load (rig, Shape::slice);
        auto& c = rig.editor().getController();
        auto& history = rig.processor().getUndoManager();
        auto& q = quickOf (rig.editor());
        auto& wave = q.getWave();
        const auto markers = [&] { return build::sliceMarkers (rig.model().instrument()); };
        const auto before = markers();
        const auto count = (int) before.size();
        check (count == 17 && wave.content().markers.size() == before.size(), "the break reads as 16 slices (" + juce::String (count - 1) + ")");

        const auto undoOnce = [&] (const char* what)
        {
            const auto oneStep = history.canUndo();
            c.undo();
            const auto back = waitFor (rig, [&] { return markers() == before; });
            check (oneStep && back && ! history.canUndo(), juce::String (what) + ": one undo step takes it back");
            history.clearUndoHistory();
        };

        history.clearUndoHistory();
        const auto mid = (before[3] + before[4]) / 2;
        check (q.addMarker (mid) && (int) markers().size() == count + 1, "a marker added splits slice 4");
        check (rig.model().instrument().quick->slice.method == engine::SliceMethod::manual, "a hand edit makes the method Manual");
        undoOnce ("adding a marker");

        q.markerEdit (QuickWave::Marker::slice, 6, before[6], QuickWave::Phase::begin);
        for (int i = 1; i <= 6; ++i)
        {
            q.markerEdit (QuickWave::Marker::slice, 6, before[6] + i * 400, QuickWave::Phase::move);
            rig.frames (1);
        }
        q.markerEdit (QuickWave::Marker::slice, 6, before[6] + 2400, QuickWave::Phase::end);
        Rig::pump (10);
        check (markers()[6] == before[6] + 2400 && markers().size() == before.size(), "a marker dragged moves as one gesture");
        undoOnce ("moving a marker");

        check (q.deleteMarker (8) && (int) markers().size() == count - 1, "a marker deleted joins slices 8 and 9");
        undoOnce ("deleting a marker");

        // The same through the wave, as the hand does them.
        wave.setSize (wave.getWidth(), wave.getHeight());
        const auto canvas = wave.canvasArea();
        const auto y = canvas.getCentreY();
        const auto between = juce::Point<float> ((wave.xOf (before[10]) + wave.xOf (before[11])) * 0.5f, y);
        wave.mouseDoubleClick (mouseAt (wave, between, between, 2));
        check ((int) markers().size() == count + 1, "a double-click on the wave adds a marker");
        undoOnce ("a double-click");

        const auto grab = juce::Point<float> (wave.xOf (before[5]), canvas.getY() + 3.0f);
        wave.mouseDown (mouseAt (wave, grab, grab));
        for (int i = 1; i <= 4; ++i)
        {
            wave.mouseDrag (mouseAt (wave, grab.translated (3.0f * (float) i, 0.0f), grab));
            rig.frames (1);
        }
        wave.mouseUp (mouseAt (wave, grab.translated (12.0f, 0.0f), grab));
        Rig::pump (10);
        check (markers()[5] > before[5] && markers().size() == before.size(), "a marker dragged on the wave moves right");
        undoOnce ("a drag on the wave");

        const auto alt = juce::Point<float> (wave.xOf (before[7]), y);
        wave.mouseDown (mouseAt (wave, alt, alt, 1, juce::ModifierKeys::altModifier));
        wave.mouseUp (mouseAt (wave, alt, alt, 1, juce::ModifierKeys::altModifier));
        check ((int) markers().size() == count - 1, "Alt-click on a marker deletes it");
        undoOnce ("an Alt-click");

        // Settings that keep the markers: one step each, the markers untouched.
        q.getKeyMode().setIndex (1);
        Rig::pump (10);
        const auto& zones = rig.model().instrument().groups.front().zones;
        const auto white = std::all_of (zones.begin(), zones.end(), [] (const engine::Zone& z) { return ! juce::MidiMessage::isMidiNoteBlack (z.rootKey); });
        check (white && markers() == before, "White keys moves the slices onto white keys and keeps the markers");
        undoOnce ("the Keys choice");

        // A start key that would push slices past 127 is refused.
        auto& start = q.getStartKey();
        start.getBinding().setFromText ("C9");
        Rig::pump (10);
        check (! history.canUndo() && rig.model().instrument().quick->slice.startKey == 36, "a start key past the top is refused");
    }

    void checkDragMidi (Rig& rig)
    {
        load (rig, Shape::slice);
        auto& q = quickOf (rig.editor());
        const auto slices = q.quick().has_value() ? (int) q.quick()->slices.size() : 0;
        const auto file = q.dragMidiFile();

        juce::MidiFile midi;
        juce::FileInputStream in (file);
        const auto read = in.openedOk() && midi.readFrom (in);
        auto notes = 0;
        if (read && midi.getNumTracks() > 0)
            for (const auto* e : *midi.getTrack (0))
                notes += e->message.isNoteOn() ? 1 : 0;
        check (read && notes == slices && slices > 0,
               "Drag MIDI writes the pattern: " + juce::String (notes) + " notes for " + juce::String (slices) + " slices (" + file.getFileName() + ")");
        check (q.getDragMidi().isEnabled() && q.getDragMidi().getTitle().isNotEmpty(), "Drag MIDI is there in Slice");
        file.deleteFile();
    }

    void checkViewParts (Rig& rig)
    {
        auto& e = rig.editor();
        auto& q = quickOf (e);
        load (rig, Shape::slice);
        settle (e);

        const auto keys = q.keyboardKeys();
        const auto& zones = rig.model().instrument().groups.front().zones;
        auto covers = ! keys.isEmpty();
        for (const auto& z : zones)
            covers = covers && keys.contains (z.keyLo) && keys.contains (z.keyHi);
        check (covers && e.getKeyboard().getKeys().contains (keys.getStart()), "the strip shows the slices' keys (" + juce::String (keys.getStart()) + " … " + juce::String (keys.getEnd() - 1) + ")");
        check (q.getPeaks().summary() != nullptr && q.getPeaks().summary()->error.isEmpty(), "the wave's picture is read off the message thread");

        auto helped = true;
        juce::String missing;
        for (auto* c : q.controls())
        {
            auto* control = dynamic_cast<wb::Control*> (c);
            auto* button = dynamic_cast<wb::HelpedButton*> (c);
            const auto help = control != nullptr ? control->getHelp() : button != nullptr ? button->getHelp() : wb::HelpText {};
            if (c->getTitle().isEmpty() || help.title.isEmpty() || ! sentence (help.text))
            {
                helped = false;
                missing << c->getTitle() << " ";
            }
            if (c->isVisible() && ! q.getLocalBounds().contains (c->getBounds()))
            {
                helped = false;
                missing << "(" << c->getTitle() << " outside) ";
            }
        }
        check (helped, "every Quick control has a title and a one-sentence help, inside the view " + missing);

        // Tab through the view: the modes first, then the wave, every stop named.
        std::unique_ptr<juce::ComponentTraverser> traverser (e.createKeyboardFocusTraverser());
        auto* first = traverser->getDefaultComponent (&e);
        juce::StringArray stops, unnamed;
        auto* stop = first;
        for (int i = 0; i < 120 && stop != nullptr; ++i)
        {
            if (q.isParentOf (stop))
                stops.add (stop->getTitle());
            if (q.isParentOf (stop) && stop->getTitle().isEmpty())
                unnamed.add (typeid (*stop).name());
            stop = traverser->getNextComponent (stop);
            if (stop == first)
                break;
        }
        check (stops.size() > 8 && stops[0].startsWith ("Mode") && stops.indexOf ("Waveform") > 0 && ! stops.contains ("") && unnamed.isEmpty(),
               juce::String (stops.size()) + " Quick stops, named, the modes first: " + stops.joinIntoString (", ").substring (0, 160)
                   + (unnamed.isEmpty() ? juce::String() : " (unnamed: " + unnamed.joinIntoString (", ") + ")"));

        for (const auto theme : { T::light, T::dark })
        {
            wb::userSettings::setTheme (theme);
            e.resized();
            const auto image = e.createComponentSnapshot (e.getLocalBounds());
            check (image.isValid() && q.getWave().imageRenders() > 0, juce::String ("Quick draws in ") + (theme == T::light ? "Light" : "Dark"));
        }

        // Open as instrument: the Map on the same sound, nothing converted.
        rig.processor().getUndoManager().clearUndoHistory();
        const auto before = zonesOf (rig.model().instrument());
        q.openAsInstrument();
        rig.frames (2);
        check (rig.model().view() == engine::UiView::map && zonesOf (rig.model().instrument()) == before && ! rig.processor().getUndoManager().canUndo(),
               "Open as instrument shows the Map on the same sound, no step");
        rig.model().setView (engine::UiView::quick);

        // An instrument that is not one sound: Quick says so and asks for no strip.
        rig.processor().setInstrumentData (testInstrument(), {});
        testing::waitUntilSettled (rig.processor());
        waitFor (rig, [&] { return rig.model().findGroup ("g00000002") != nullptr; });
        check (! q.quick().has_value() && q.keyboardKeys().isEmpty() && q.getWave().content().message.isNotEmpty(),
               "an instrument of three groups is not Quick: a message, no strip");
    }

    void checkRecord (Rig& rig)
    {
        load (rig, Shape::record);
        auto& q = quickOf (rig.editor());
        check (q.getRecordButton().isVisible() && ! q.getDragMidi().isVisible(), "Record shows Record, not the slice controls");
        rig.frames (4);
        check (q.modeSummary().isEmpty(), "nothing recording: the default summary");
    }

    void checkClassic (Rig& rig)
    {
        load (rig, Shape::loop);
        auto& c = rig.editor().getController();
        auto& history = rig.processor().getUndoManager();
        auto& q = quickOf (rig.editor());
        const auto zone = [&] { return rig.model().instrument().groups.front().zones.front(); };
        const auto before = zone();
        history.clearUndoHistory();

        q.markerEdit (QuickWave::Marker::loopStart, 0, before.loop.start, QuickWave::Phase::begin);
        for (int i = 1; i <= 5; ++i)
            q.markerEdit (QuickWave::Marker::loopStart, 0, before.loop.start - i * 2000, QuickWave::Phase::move);
        q.markerEdit (QuickWave::Marker::loopStart, 0, before.loop.start - 10000, QuickWave::Phase::end);
        Rig::pump (10);
        const auto moved = zone().loop.start == before.loop.start - 10000;
        c.undo();
        waitFor (rig, [&] { return zone().loop.start == before.loop.start; });
        check (moved && zone().loop.start == before.loop.start && ! history.canUndo(), "a loop-start drag is one step");

        q.getFlexSwitch().triggerClick();
        Rig::pump (10);
        const auto off = ! zone().flex->enabled;
        c.undo();
        waitFor (rig, [&] { return zone().flex->enabled; });
        check (off && zone().flex->enabled && ! history.canUndo(), "Flex off is one step");

        q.getSpeed().setIndex (2);
        Rig::pump (10);
        check (juce::approximatelyEqual (zone().flex->speed, 2.0f) && history.canUndo(), "Speed 2x sets the sound's Flex speed");
        c.undo();
        waitFor (rig, [&] { return idle (rig); });
    }

    void checkCost (Rig& rig)
    {
        load (rig, Shape::slice);
        auto& e = rig.editor();
        auto& q = quickOf (e);
        settle (e, 5);

        const auto paintAt = [&] (float scale)
        {
            juce::Image image (juce::Image::ARGB, juce::roundToInt ((float) q.getWidth() * scale), juce::roundToInt ((float) q.getHeight() * scale), true);
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (scale));
            const auto start = juce::Time::getMillisecondCounterHiRes();
            q.paintEntireComponent (g, false);
            return juce::Time::getMillisecondCounterHiRes() - start;
        };

        const auto cold1 = paintAt (1.0f);
        auto warm1 = 0.0;
        for (int i = 0; i < 10; ++i)
            warm1 += paintAt (1.0f) / 10.0;
        const auto cold2 = paintAt (2.0f);
        auto warm2 = 0.0;
        for (int i = 0; i < 10; ++i)
            warm2 += paintAt (2.0f) / 10.0;
        const auto rendersWarm = q.getWave().imageRenders();
        paintAt (2.0f);
        check (q.getWave().imageRenders() == rendersWarm, "a warm repaint draws the wave's picture from its cache");

        // The view's frame work with the slices playing: telemetry, playheads, the meter.
        auto frameMs = 0.0;
        for (int i = 0; i < 600; ++i)
        {
            if (i % 30 == 0)
                rig.model().playKey (36 + (i / 30) % 16, 0.8f, true);
            rig.audio (1.0 / 60.0);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            q.frame (1.0 / 60.0);
            frameMs += juce::Time::getMillisecondCounterHiRes() - start;
            if (i % 30 == 20)
                rig.model().playKey (36 + (i / 30) % 16, 0.8f, false);
        }
        frameMs /= 600.0;
        double loads[3] {};
   #if defined (__unix__) || defined (__APPLE__)
        getloadavg (loads, 3);
   #endif
        std::printf ("  Quick: frame %.4f ms; full repaint cold %.2f ms, warm %.2f ms at 1x; cold %.2f ms, warm %.2f ms at 2x; load average %.2f%s\n",
                     frameMs, cold1, warm1, cold2, warm2, loads[0], loads[0] > 2.0 ? " (void: above 2)" : "");
        check (frameMs < 0.5, "a frame of the Quick view costs under half a millisecond");
    }

    /** A drop that fails over a sound gives the old sound back (the clearing step is undone). */
    void checkFailedDrop (Rig& rig)
    {
        load (rig, Shape::slice);
        auto& history = rig.processor().getUndoManager();
        history.clearUndoHistory();
        const auto before = zonesOf (rig.model().instrument());
        const auto broken = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("agate-quick-broken-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()) + ".wav");
        broken.replaceWithText ("not audio");
        const auto dropped = quickOf (rig.editor()).dropFiles ({ broken.getFullPathName() });
        waitFor (rig, [&] { return idle (rig); });
        rig.frames (3);
        waitFor (rig, [&] { return idle (rig) && zonesOf (rig.model().instrument()) == before; }, 3000);
        check (dropped && zonesOf (rig.model().instrument()) == before && ! history.canUndo(),
               "a drop that fails gives the old sound back, with no step left (" + history.getUndoDescription() + ")");
        broken.deleteFile();
    }

    /** A binding that only counts its gestures. */
    struct CountingBinding final : wb::ValueBinding
    {
        wb::HelpText help() const override { return ui::helpFor ("quickSensitivity"); }
        float position() const override { return at; }
        float defaultPosition() const override { return 0.5f; }
        void begin() override { ++begins; }
        void setPosition (float p) override { at = p; }
        void end() override { ++ends; }
        juce::String text() const override { return juce::String (at, 2); }
        void setFromText (const juce::String&) override {}
        float step() const override { return 0.05f; }
        juce::StringArray parameterIds() const override { return {}; }

        float at = 0.5f;
        int begins = 0, ends = 0;
    };

    void checkPointers (Rig& rig)
    {
        std::printf ("Quick: one pointer at a time\n");
        using myzel::testing::pointerAt;
        auto& m = rig.model();
        load (rig, Shape::slice);
        m.setUiValue (uistate::snap, false);
        rig.frames (2);
        auto& wave = quickOf (rig.editor()).getWave();
        const auto markers = [&] { return build::sliceMarkers (rig.model().instrument()); };
        const auto before = markers();
        const auto grab = juce::Point<float> (wave.xOf (before[5]), wave.canvasArea().getY() + 3.0f);
        checkOnePointer (rig, { wave, grab, { 4.0f, 0.0f }, [&] { return (double) markers()[5]; }, [&] { waitFor (rig, [&] { return idle (rig) && markers() == before; }); } },
                         "Quick's slice marker");

        // While the first finger holds a marker, a second one's tap on a slice selects and plays nothing, and its double tap adds no marker.
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource(), finger = myzel::testing::secondPointer();
        const auto y = wave.canvasArea().getCentreY();
        const auto between = juce::Point<float> ((wave.xOf (before[10]) + wave.xOf (before[11])) * 0.5f, y);
        const auto sounding = [&]
        {
            rig.play (0.05);
            for (int k = 0; k < 128; ++k)
                if (m.telemetry().keyHeld (k))
                    return true;
            return false;
        };
        const auto selected = m.selectedZones();
        wave.mouseDown (pointerAt (mouse, wave, grab, grab, false));
        wave.mouseDown (pointerAt (finger, wave, between, between, false));
        const auto played = sounding();
        wave.mouseUp (pointerAt (finger, wave, between, between, false));
        wave.mouseDoubleClick (pointerAt (finger, wave, between, between, false, 2));
        check (! played && m.selectedZones() == selected && markers() == before, "a second finger's taps on a held wave select, play and add nothing");
        wave.mouseUp (pointerAt (mouse, wave, grab, grab, false));

        // A slice held to hear it, its release lost.
        auto heard = false;
        myzel::testing::pressAndLoseRelease ([&]
        {
            wave.mouseDown (pointerAt (mouse, wave, between, between, false));
            heard = sounding();
        });
        rig.play (0.05);
        check (heard && ! sounding(), "a slice whose release got lost stops by itself");
        myzel::testing::pointerDrag (finger, wave, between, between);
        m.setUiValue (uistate::snap, true);
        rig.processor().getUndoManager().clearUndoHistory();

        // The slider under a click: one gesture per press, and one that ends with the slider.
        CountingBinding binding;
        const auto counts = [&] { return " (" + juce::String (binding.at, 2) + "; " + juce::String (binding.begins) + " begun, " + juce::String (binding.ends) + " ended)"; };
        auto slider = std::make_unique<ui::quick::QuickSlider> (binding, "Test");
        slider->setSize (200, 32);
        const auto at = [&] (float x) { return juce::Point<float> (x, slider->trackArea().getCentreY()); };
        slider->mouseDown (pointerAt (mouse, *slider, at (60.0f), at (60.0f), false));
        const auto held = binding.at;
        myzel::testing::pointerDrag (finger, *slider, at (150.0f), at (160.0f));
        slider->mouseDoubleClick (pointerAt (finger, *slider, at (150.0f), at (150.0f), false, 2));
        check (juce::exactlyEqual (binding.at, held) && binding.begins == 1 && binding.ends == 0, "Quick's slider: a second finger changes nothing" + counts());
        slider->mouseWheelMove (pointerAt (mouse, *slider, at (60.0f), at (60.0f), false), { 0.0f, 0.5f, false, false, false });
        slider->mouseDrag (pointerAt (mouse, *slider, at (60.0f), at (90.0f), true));
        slider->mouseUp (pointerAt (mouse, *slider, at (60.0f), at (90.0f), true));
        check (binding.at > held && binding.begins == 1 && binding.ends == 1, "and the first goes on, one gesture, the wheel in between too" + counts());
        for (const auto& next : { mouse, finger })
        {
            binding.begins = binding.ends = 0;
            myzel::testing::pressAndLoseRelease ([&] { slider->mouseDown (pointerAt (mouse, *slider, at (60.0f), at (60.0f), false)); });
            myzel::testing::pointerDrag (next, *slider, at (100.0f), at (120.0f));
            check (binding.at > 0.5f && binding.begins == 2 && binding.ends == 2, juce::String ("a press whose release got lost blocks no later one, ")
                                                                                      + (next == mouse ? "the mouse's" : "a finger's") + counts());
        }
        binding.begins = binding.ends = 0;
        slider->mouseDown (pointerAt (mouse, *slider, at (60.0f), at (60.0f), false));
        slider.reset();
        check (binding.begins == 1 && binding.ends == 1, "a slider gone in mid-drag ends its gesture" + counts());
    }

    void checkFlexRate (Rig& rig)
    {
        std::printf ("Quick: Flex on a file whose rate it does not work at\n");
        load (rig, Shape::loop);
        auto& q = quickOf (rig.editor());
        q.dropFiles ({ slowFile().getFullPathName() });
        rig.frames (3);
        waitFor (rig, [&] { return idle (rig) && ! zonesOf (rig.model().instrument()).empty(); });
        const auto on = [&] { return zonesOf (rig.model().instrument()).front().flex.has_value() && zonesOf (rig.model().instrument()).front().flex->enabled; };
        if (on())
            q.getFlexSwitch().triggerClick();
        Rig::pump (20);
        rig.frames (2);
        const auto quiet = ! on() && ! q.modeSummary().contains ("Flex");
        q.getFlexSwitch().triggerClick();
        Rig::pump (20);
        rig.frames (2);
        check (quiet && on() && q.modeSummary().startsWith ("Flex works from") && q.modeSummary().contains ("400 Hz"),
               "the status line says why Flex is not playing: " + q.modeSummary());
        rig.processor().getUndoManager().clearUndoHistory();
    }

    /** A sound held in the waveform while the instrument changes under it: after the release, and for a hidden view before it, nothing sounds. */
    void checkHeldSound (Rig& rig)
    {
        std::printf ("Quick: a sound held while the instrument changes\n");
        using myzel::testing::pointerAt;
        auto& m = rig.model();
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource();
        const auto keys = [&]
        {
            rig.play (0.05);
            juce::StringArray down;
            for (int k = 0; k < 128; ++k)
                if (m.telemetry().keyHeld (k))
                    down.add (juce::String (k));
            return down;
        };
        const auto silent = [&]
        {
            for (int i = 0; i < 60; ++i)
            {
                rig.play (0.05);
                if (m.telemetry().voices.empty())
                    return true;
            }
            return false;
        };
        const auto root = [&] { return rig.model().instrument().groups.front().zones.front().rootKey; };

        const auto held = [&] (Shape shape, const juce::String& what, const std::function<void()>& before, const std::function<void()>& during, bool hides = false)
        {
            load (rig, shape);
            before();
            waitFor (rig, [&] { return idle (rig); });
            settle (rig.editor());
            auto& wave = quickOf (rig.editor()).getWave();
            const auto canvas = wave.canvasArea();
            const auto at = juce::Point<float> (canvas.getX() + 0.27f * canvas.getWidth(), canvas.getCentreY());      // clear of the loop's markers
            wave.mouseDown (pointerAt (mouse, wave, at, at, false));
            const auto pressed = keys();
            during();
            waitFor (rig, [&] { return idle (rig); });
            const auto after = keys();
            wave.mouseUp (pointerAt (mouse, wave, at, at, false));
            const auto left = keys();
            const auto quiet = silent();
            check (pressed.size() == 1 && left.isEmpty() && quiet && (! hides || after.isEmpty()),
                   what + " (held " + pressed.joinIntoString (" ") + ", then " + after.joinIntoString (" ") + ", after the release "
                       + (left.isEmpty() ? juce::String ("none") : left.joinIntoString (" ")) + (quiet ? ")" : ", voices play on)"));
        };
        const auto nothing = [] {};
        const auto setRoot = [&] (int key)
        {
            m.edit ("Set root", [key] (engine::Instrument& i) { i.groups.front().zones.front().rootKey = key; });
        };

        held (Shape::loop, "Ctrl+Z of the root during a press leaves nothing sounding",
              [&] { rig.processor().getUndoManager().clearUndoHistory(); setRoot (67); },
              [&]
              {
                  rig.editor().keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0));
                  if (! waitFor (rig, [&] { return root() == 60; }, 1000))
                      check (false, "Ctrl+Z takes the root back");
              });
        held (Shape::loop, "a root set during a press leaves nothing sounding", nothing, [&] { setRoot (72); });
        held (Shape::slice, "slices moved to other keys during a press leave nothing sounding", nothing,
              [&]
              {
                  m.edit ("Move slices", [] (engine::Instrument& i)
                  {
                      for (auto& z : i.groups.front().zones)
                          z.rootKey = z.keyLo = z.keyHi = z.rootKey + 24;
                  });
              });
        held (Shape::slice, "slices cut anew during a press leave nothing sounding", nothing,
              [&]
              {
                  while (build::sliceMarkers (m.instrument()).size() > 3 && quickOf (rig.editor()).deleteMarker (1))
                      rig.frames (1);
              });
        held (Shape::loop, "a sound removed during a press leaves nothing sounding", nothing,
              [&] { m.edit ("Clear the sound", [] (engine::Instrument& i) { i.groups.front().zones.clear(); build::dropUnusedSamples (i); }); });
        held (Shape::loop, "a file dropped during a press leaves nothing sounding", nothing,
              [&] { quickOf (rig.editor()).dropFiles ({ breakFile().getSiblingFile ("vsco-PSBassoon_A#1_v2_1.flac").getFullPathName() }); });
        held (Shape::loop, "another instrument loaded during a press leaves nothing sounding", nothing,
              [&] { rig.processor().setInstrumentData (quickInstrument (Shape::slice), {}); testing::waitUntilSettled (rig.processor()); });
        held (Shape::loop, "leaving the view during a press stops its sound", nothing, [&] { m.setView (engine::UiView::map); rig.frames (2); }, true);

        m.setView (engine::UiView::quick);
        rig.processor().getUndoManager().clearUndoHistory();
    }

    /** Two edits between two frames: the second starts from the instrument the first left (issue #117). */
    void checkEditsBetweenFrames (Rig& rig)
    {
        std::printf ("Quick: edits with no frame in between\n");
        auto& m = rig.model();
        auto& history = rig.processor().getUndoManager();
        const auto markers = [&] { return build::sliceMarkers (m.instrument()); };
        const auto fresh = [&]() -> QuickView&
        {
            load (rig, Shape::slice);
            settle (rig.editor());
            history.clearUndoHistory();
            return quickOf (rig.editor());
        };
        const auto idOf = [&] (int slice) { return m.instrument().groups.front().zones[quickOf (rig.editor()).quick()->slices[(size_t) slice]].id; };

        {
            auto& q = fresh();
            auto expected = markers();
            const auto first = q.deleteMarker (3), second = q.deleteMarker (3);
            expected.erase (expected.begin() + 3, expected.begin() + 5);
            check (first && second && markers() == expected, "two deletes remove two markers and leave the others where they were");
            check (q.getWave().content().markers == expected && q.getWave().content().selected == 2, "the wave shows what the second delete left");
            const auto* focus = m.focusZone();
            check (focus != nullptr && focus->id == idOf (2), "the slice before the last deleted marker is selected");
        }
        {
            auto& q = fresh();
            const auto before = markers();
            auto& wave = q.getWave();
            wave.onSelect (5);
            rig.frames (1);
            const juce::KeyPress del (juce::KeyPress::deleteKey);
            auto expected = before;
            expected.erase (expected.begin() + 4, expected.begin() + 6);
            check (wave.keyPressed (del) && wave.keyPressed (del) && markers() == expected, "Delete twice removes the selected slice's marker, then the one before it");
        }
        {
            auto& q = fresh();
            const auto before = markers();
            auto deleted = 0;
            while (deleted < 40 && q.deleteMarker (1))
                ++deleted;
            check (deleted == (int) before.size() - 2 && markers() == std::vector<std::int64_t> { before.front(), before.back() },
                   "deletes down to one slice leave its start and end (" + juce::String (deleted) + ")");
            check (! q.deleteMarker (1) && ! q.deleteMarker (0) && markers().size() == 2, "with no marker left a delete does nothing");
            check (q.addMarker ((before.front() + before.back()) / 2) && markers().size() == 3 && q.deleteMarker (1) && markers().size() == 2,
                   "a marker added and deleted again after them");
            m.edit ("Clear the sound", [] (engine::Instrument& i) { i.groups.front().zones.clear(); build::dropUnusedSamples (i); });
            check (! q.deleteMarker (1) && ! q.addMarker (1000) && markers().empty(), "with no slice left neither edit does anything");
            for (const auto slice : { 0, -1 })
            {
                q.getWave().onAudition (slice, true);
                q.getWave().onAudition (slice, false);
            }
            q.getWave().onSelect (0);
            check (q.getSpeed().getIndex() == 1 && q.keyboardKeys().isEmpty(), "nor does a press, a selection or a look at Speed");
        }
        {
            auto& q = fresh();
            auto expected = markers();
            const auto at = (expected[1] + expected[2]) / 2;
            expected.erase (expected.begin() + 8);
            expected.insert (expected.begin() + 2, at);
            check (q.deleteMarker (8) && q.addMarker (at) && markers() == expected, "a marker added straight after a delete keeps both edits");
            const auto count = markers().size();
            q.getKeyMode().setIndex (1);
            check (markers().size() == count && m.instrument().quick->slice.keyMode == (engine::SliceKeyMode) 1, "Keys set straight after keeps the markers");
        }
        {
            auto& q = fresh();
            const auto before = markers();
            q.deleteMarker (4);
            rig.frames (1);
            rig.editor().getController().undo();
            auto expected = before;
            expected.erase (expected.begin() + 9);
            check (q.deleteMarker (9) && markers() == expected, "a delete straight after an undo starts from what the undo brought back");
        }
        waitFor (rig, [&] { return idle (rig); });
        history.clearUndoHistory();
    }

    const CheckRegistration checks { "quick", [] (Rig& rig)
    {
        std::printf ("Quick (src/ui/DESIGN.md, Quick)\n");
        checkModes (rig);
        checkSliceEdits (rig);
        checkDragMidi (rig);
        checkViewParts (rig);
        checkRecord (rig);
        checkClassic (rig);
        checkFailedDrop (rig);
        checkCost (rig);
        checkPointers (rig);
        checkHeldSound (rig);
        checkEditsBetweenFrames (rig);
        checkFlexRate (rig);
    } };
}

} // namespace agate::snapshot
