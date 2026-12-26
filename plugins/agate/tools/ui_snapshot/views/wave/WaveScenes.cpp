// The Wave view's scenes and self-test checks (src/ui/DESIGN.md, Wave; Snapshot tool).

#include "Capture.h"
#include "OnePointer.h"
#include "Programme.h"
#include "Registry.h"

#include "common/testing/UiTestKit.h"
#include "dsp/build/Samples.h"
#include "dsp/build/ZoneAnalysis.h"
#include "plugin/InstrumentBuilder.h"
#include "support/ProcessorRig.h"
#include "ui/UiState.h"
#include "ui/views/wave/WaveInspector.h"
#include "ui/views/wave/WaveMarkers.h"
#include "ui/views/wave/WavePanes.h"
#include "ui/views/wave/WavePlot.h"
#include "ui/views/wave/WaveView.h"

#include <cstdlib>
#include <typeinfo>
#include <ctime>

namespace agate::snapshot
{

namespace
{
    namespace uistate = ui::uistate;
    using ui::WaveView;
    using ui::wave::Marker;
    using T = wb::ThemeChoice;

    constexpr const char* trumpetSoft = "z00000004";
    constexpr const char* upright = "z00000006";

    WaveView& waveOf (AgateEditor& e) { return dynamic_cast<WaveView&> (e.getView (ui::ViewKind::wave)); }

    void showZone (juce::ValueTree& ui, const juce::String& zone, const juce::String& group)
    {
        ui.setProperty (uistate::displayView, "wave", nullptr);
        ui.setProperty (uistate::scope, "zone", nullptr);
        ui.setProperty (uistate::selectedGroups, group, nullptr);
        ui.setProperty (uistate::selectedZones, zone, nullptr);
    }

    /** The instrument with one zone changed, applied before the editor opens. */
    void changeZone (AgateProcessor& p, const juce::String& id, const std::function<void (engine::Zone&)>& fn)
    {
        auto instrument = testInstrument();
        for (auto& g : instrument.groups)
            for (auto& z : g.zones)
                if (z.id == id)
                    fn (z);
        p.setInstrumentData (instrument, {});
        testing::waitUntilSettled (p);
    }

    /** The test instrument with the soft trumpet's zone on a file whose header says 400 Hz, Flex on. */
    engine::Instrument slowInstrument()
    {
        auto instrument = testInstrument();
        juce::Random random (0x51756963);
        const auto id = build::addSample (instrument, build::probeFile (slowFile()), {}, random);
        for (auto& g : instrument.groups)
            for (auto& z : g.zones)
                if (z.id == trumpetSoft)
                {
                    g.rules.channel = engine::IntRange { 1, 16 };      // the editor's notes too
                    z.sampleId = id;
                    z.loop = {};
                    z.flex = engine::FlexSettings {};
                    z.flex->enabled = true;
                }
        build::dropUnusedSamples (instrument);
        return instrument;
    }

    void settle (AgateEditor& e)
    {
        if (! waveOf (e).waitForDataForTest (20000))
            std::printf ("warning: the Wave view's audio or candidates did not land in time\n");
    }

    double cpuMs()
    {
       #if JUCE_LINUX
        timespec ts {};
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts);
        return (double) ts.tv_sec * 1000.0 + (double) ts.tv_nsec * 1.0e-6;
       #else
        return juce::Time::getMillisecondCounterHiRes();
       #endif
    }

    /** A point on the plot where the marker is under the pointer (its chip, handle or line). */
    std::optional<juce::Point<float>> pointOf (ui::WavePlot& plot, Marker m)
    {
        const auto wa = plot.waveArea().toFloat();
        for (const auto y : { wa.getCentreY(), 13.0f, wa.getY() + 6.0f, wa.getBottom() - 6.0f, wa.getBottom() - 4.0f })
            for (float x = 1.0f; x < (float) plot.getWidth(); x += 1.0f)
                if (plot.markerAt ({ x, y }) == m)
                    return juce::Point<float> { x + 1.0f, y };
        return std::nullopt;
    }

    std::int64_t frameOf (WaveView& v, Marker m)
    {
        const auto* z = v.zone();
        return z != nullptr ? ui::wave::markerFrame (*z, m, v.fileFrames()) : -1;
    }

    void drag (ui::WavePlot& plot, juce::Point<float> from, float dx, juce::ModifierKeys mods = {})
    {
        using myzel::testing::makeEvent;
        const auto left = juce::ModifierKeys::leftButtonModifier;
        plot.mouseDown (makeEvent (plot, from, left));
        for (int i = 1; i <= 6; ++i)
            plot.mouseDrag (makeEvent (plot, from.translated (dx * (float) i / 6.0f, 0.0f), mods.withFlags (left), 1, true));
        plot.mouseUp (makeEvent (plot, from.translated (dx, 0.0f), mods, 1, true));
    }

    double loadAverage()
    {
       #if defined (__unix__) || defined (__APPLE__)
        double load[3] {};
        return getloadavg (load, 3) > 0 ? load[0] : -1.0;
       #else
        return -1.0;
       #endif
    }

    //==============================================================================
    std::vector<Scene> waveScenes()
    {
        std::vector<Scene> s;
        const auto trumpet = [] (AgateProcessor&, juce::ValueTree& ui) { showZone (ui, trumpetSoft, "g00000002"); };

        for (const auto theme : { T::dark, T::light })
        {
            auto d = scene (juce::String ("wave-01-loop-") + (theme == T::dark ? "dark" : "light"), theme, trumpet, settle);
            d.seconds = 7.2;        // the snapshot at 10.2 s, in the line's C#4 on the soft zone (9.6 s): a playhead at 0.6 s
            if (theme == T::dark)
            {
                d.scales = { 1.0f, 2.0f };
                d.named = "Ensemble";
            }
            s.push_back (d);
        }

        s.push_back (scene ("wave-02-loop-zoom", T::dark, trumpet, [] (AgateEditor& e)
                            {
                                settle (e);
                                waveOf (e).zoomChosen (3);
                            }));

        s.push_back (scene ("wave-03-close-zoom", T::light, trumpet, [] (AgateEditor& e)
                            {
                                auto& v = waveOf (e);
                                settle (e);
                                const auto le = frameOf (v, Marker::loopEnd);
                                v.setVisibleRange ({ le - 300, le + 300 });
                                e.animateFrame (100.0);
                                v.peaks().waitUntilIdle (5000);
                            }));

        s.push_back (scene ("wave-04-candidate", T::dark, trumpet, [] (AgateEditor& e)
                            {
                                auto& v = waveOf (e);
                                settle (e);
                                v.chooseCandidate (0);
                                v.setPreviewCandidate (2);
                            }));

        s.push_back (scene ("wave-05-one-shot", T::dark, [] (AgateProcessor&, juce::ValueTree& ui) { showZone (ui, upright, "g00000003"); },
                            settle));

        auto minimum = scene ("wave-06-minimum", T::dark, trumpet, settle);
        minimum.width = AgateEditor::minWidth;
        minimum.height = AgateEditor::minHeight;
        s.push_back (minimum);

        s.push_back (scene ("wave-07-no-zone", T::dark, [] (AgateProcessor&, juce::ValueTree& ui)
                            {
                                showZone (ui, "", "g00000002");
                                ui.setProperty (uistate::waveZone, "", nullptr);
                            }));

        s.push_back (scene ("wave-08-missing", T::light, [] (AgateProcessor& p, juce::ValueTree& ui)
                            {
                                auto instrument = testInstrument();
                                for (auto& ref : instrument.samples)
                                    if (ref.id == "s00000004")
                                    {
                                        ref.path = "gone/vsco-Sum_SHTrumpet_sus_C3_v1_rr1.flac";
                                        ref.absolutePath = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                               .getChildFile ("agate-wave-missing/none.flac").getFullPathName();
                                        ref.fingerprint = { 123456, 0x1234 };
                                    }
                                p.setInstrumentData (instrument, {});
                                testing::waitUntilSettled (p);
                                showZone (ui, trumpetSoft, "g00000002");
                            }, settle));

        s.push_back (scene ("wave-09-fades-flex", T::light, [] (AgateProcessor& p, juce::ValueTree& ui)
                            {
                                changeZone (p, trumpetSoft, [] (engine::Zone& z)
                                {
                                    z.start = 2205;
                                    z.fadeIn = 6615;
                                    z.end = 125000;
                                    z.fadeOut = 22050;
                                    z.anchor = 4410;
                                    z.loop.crossfadeShape = engine::LoopCrossfadeShape::equalGain;
                                    z.loop.playToEndOnRelease = true;
                                    z.flex = engine::FlexSettings {};
                                    z.flex->enabled = true;
                                    z.flex->mode = engine::FlexMode::followTempo;
                                    z.flex->type = engine::FlexType::tonal;
                                });
                                showZone (ui, trumpetSoft, "g00000002");
                            }, settle));

        s.push_back (scene ("wave-13-flex-rate", T::dark, [] (AgateProcessor& p, juce::ValueTree& ui)
                            {
                                p.setInstrumentData (slowInstrument(), {});
                                testing::waitUntilSettled (p);
                                showZone (ui, trumpetSoft, "g00000002");
                            }, settle));

        s.push_back (scene ("wave-10-focus", T::dark, trumpet, [] (AgateEditor& e)
                            {
                                auto& v = waveOf (e);
                                settle (e);
                                auto& plot = v.getPlot();
                                plot.grabKeyboardFocus();
                                plot.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
                                plot.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
                            }));

        auto crop = scene ("wave-11-menu-crop", T::dark, trumpet, settle);
        crop.menu = [] (AgateEditor& e)
        {
            auto& inspector = waveOf (e).getInspector();
            return std::pair<juce::Component*, juce::PopupMenu> { &inspector.getCrop(), inspector.cropMenu() };
        };
        s.push_back (crop);

        auto help = scene ("wave-12-help-loop-end", T::light, trumpet, [] (AgateEditor& e)
                           {
                               auto& v = waveOf (e);
                               settle (e);
                               if (const auto p = pointOf (v.getPlot(), Marker::loopEnd))
                                   v.getPlot().mouseMove (myzel::testing::makeEvent (v.getPlot(), *p, {}));
                           });
        s.push_back (help);
        // The integration's sizes (src/ui/DESIGN.md, Snapshot tool): XL in both themes, the minimum in the other theme.
        for (const auto theme : { T::dark, T::light })
        {
            auto x = scene (juce::String ("wave-20-xl-") + (theme == T::dark ? "dark" : "light"), theme, trumpet, settle);
            x.seconds = 7.2;
            x.width = AgateEditor::windowSizes[3].width;
            x.height = AgateEditor::windowSizes[3].height;
            s.push_back (x);
        }
        auto minimumLight = scene ("wave-21-minimum-light", T::light, trumpet, settle);
        minimumLight.width = AgateEditor::minWidth;
        minimumLight.height = AgateEditor::minHeight;
        s.push_back (minimumLight);

        return s;
    }

    //==============================================================================
    void checkPeaks (Rig& rig)
    {
        std::printf ("Wave: peaks (read off the message thread, kept in memory and in a peak file)\n");
        auto& m = rig.model();
        m.selectZones ({ trumpetSoft });
        m.setView (engine::UiView::wave);
        rig.frames (2);
        auto& v = waveOf (rig.editor());
        const auto landed = v.waitForDataForTest (20000);
        rig.frames (2);

        const auto* data = v.peakData();
        check (landed && data != nullptr && data->frames == 132300 && juce::approximatelyEqual (data->rate, 44100.0),
               "the trumpet's levels land: " + juce::String (data != nullptr ? data->frames : 0) + " frames at 44.1 kHz");

        auto& peaks = v.peaks();
        const auto before = peaks.counters();
        check (before.audioReads >= 1 && before.peakFileWrites >= 1, "the first read decodes the file and writes its peak file ("
                                                                            + juce::String (before.peakFileWrites) + " written)");

        const auto src = v.source();
        peaks.forgetMemoryForTest();
        const auto queuedNone = src.has_value() && peaks.peaks (*src) == nullptr;
        peaks.waitUntilIdle (5000);
        const auto again = src.has_value() ? peaks.peaks (*src) : nullptr;
        const auto after = peaks.counters();
        check (queuedNone && again != nullptr && after.peakFileReads == before.peakFileReads + 1 && after.audioReads == before.audioReads,
               "asked again with the memory dropped, the message thread gets nothing at once and the worker reads the peak file, not the audio");
        check (again != nullptr && again->levels.front().lo == data->levels.front().lo && again->crossing == data->crossing,
               "the peak file holds the same levels and crossings");

        // A zero crossing the data names is one: the mono mix changes sign there.
        auto crossings = 0, real = 0;
        if (data != nullptr && src.has_value())
        {
            const auto e = [&]
            {
                std::shared_ptr<const ui::WaveExcerpt> x;
                for (int i = 0; i < 200 && x == nullptr; ++i)
                {
                    x = peaks.excerpt (*src, 44100, 4096, 9);
                    if (x == nullptr)
                        peaks.waitUntilIdle (50);
                }
                return x;
            }();
            for (std::int64_t f = 44100 + 1; e != nullptr && f < 44100 + 4095; ++f)
                if (data->nearestCrossing (f, 0) == f)
                {
                    ++crossings;
                    const auto i = (size_t) (f - 44100);
                    const auto a = e->mono[i - 1], b = e->mono[i], c = e->mono[i + 1];
                    if ((a < 0.0f) != (b < 0.0f) || (b < 0.0f) != (c < 0.0f))
                        ++real;
                }
        }
        check (crossings > 4 && real == crossings, "every stored zero crossing sits at a sign change of the mono mix ("
                                                    + juce::String (real) + " of " + juce::String (crossings) + ")");
        check (peaks.counters().onMessageThread == 0, "no peak or excerpt read or write ran on the message thread");
    }

    void checkDrags (Rig& rig)
    {
        std::printf ("Wave: markers (each drag one undo step, snapped to zero crossings, Shift fine)\n");
        auto& m = rig.model();
        auto& undo = rig.processor().getUndoManager();
        m.selectZones ({ trumpetSoft });
        m.setView (engine::UiView::wave);
        rig.frames (2);
        auto& v = waveOf (rig.editor());
        v.waitForDataForTest (20000);
        rig.frames (2);
        auto& plot = v.getPlot();

        // Fades and the anchor start at the region's start: give them room first.
        v.editZone ("Prepare", [] (engine::Zone& z)
        {
            z.fadeIn = 2205;
            z.fadeOut = 2205;
            z.anchor = 22050;
        });
        rig.frames (2);

        struct Case
        {
            Marker marker;
            float dx;
        };
        const Case cases[] { { Marker::start, 30.0f }, { Marker::end, -30.0f }, { Marker::loopStart, 30.0f }, { Marker::loopEnd, -30.0f },
                             { Marker::crossfade, -20.0f }, { Marker::fadeIn, 20.0f }, { Marker::fadeOut, -20.0f },
                             { Marker::anchor, 30.0f }, { Marker::loop, 25.0f } };

        for (const auto& c : cases)
        {
            const auto name = ui::wave::editName (c.marker);
            const auto at = pointOf (plot, c.marker);
            if (! at.has_value())
            {
                check (false, name + ": the marker is under the pointer somewhere");
                continue;
            }
            const auto before = frameOf (v, c.marker);
            const auto steps = undo.getUndoDescriptions().size();
            drag (plot, *at, c.dx);
            rig.frames (2);
            const auto after = frameOf (v, c.marker);
            const auto oneStep = undo.getUndoDescriptions().size() == steps + 1 && undo.getUndoDescription() == name;
            const auto rightWay = c.dx > 0.0f ? after > before : after < before;
            auto snappedOk = true;
            if (ui::wave::snaps (c.marker) && c.marker != Marker::loop && v.peakData() != nullptr)
                snappedOk = v.peakData()->nearestCrossing (after, 0) == after;
            check (oneStep && rightWay && snappedOk, name + ": " + juce::String (before) + " -> " + juce::String (after)
                                                        + (oneStep ? ", one step" : ", NOT one step") + (snappedOk ? "" : ", not on a crossing"));

            undo.undo();
            rig.frames (2);
            check (frameOf (v, c.marker) == before, name + ": undo puts it back");
        }

        // Shift: a fifth of the travel (snap off, so the pointer alone decides).
        m.setUiValue (uistate::snap, false);
        rig.frames (1);
        const auto at = pointOf (plot, Marker::loopStart);
        const auto base = frameOf (v, Marker::loopStart);
        drag (plot, *at, 40.0f);
        rig.frames (2);
        const auto coarse = frameOf (v, Marker::loopStart) - base;
        undo.undo();
        rig.frames (2);
        drag (plot, *at, 40.0f, juce::ModifierKeys::shiftModifier);
        rig.frames (2);
        const auto fine = frameOf (v, Marker::loopStart) - base;
        undo.undo();
        rig.frames (2);
        const auto ratio = coarse != 0 ? (double) fine / (double) coarse : 0.0;
        check (std::abs (ratio - 0.2) < 0.03, "Shift moves a fifth as far: " + juce::String (fine) + " against " + juce::String (coarse) + " frames");
        m.setUiValue (uistate::snap, true);
        rig.frames (1);

        // The keys: Down chooses the next marker, Right moves it to the next crossing, a burst one step.
        plot.grabKeyboardFocus();
        while (plot.keyMarker() != Marker::loopEnd)
            plot.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        const auto steps = undo.getUndoDescriptions().size();
        const auto keyBefore = frameOf (v, Marker::loopEnd);
        for (int i = 0; i < 3; ++i)
            plot.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        Rig::pump (600);
        rig.frames (2);
        const auto keyAfter = frameOf (v, Marker::loopEnd);
        check (keyAfter > keyBefore && v.peakData()->nearestCrossing (keyAfter, 0) == keyAfter
                   && undo.getUndoDescriptions().size() == steps + 1,
               "three Right presses step the loop end over three crossings as one undo step (" + juce::String (keyBefore) + " -> "
                   + juce::String (keyAfter) + ")");
        undo.undo();
        rig.frames (2);

        // The marker rules: no drag can leave the zone unplayable.
        auto z = *v.zone();
        for (const auto mk : { Marker::start, Marker::end, Marker::loopStart, Marker::loopEnd, Marker::crossfade, Marker::loop })
            for (const auto target : { (std::int64_t) -100000, (std::int64_t) 0, (std::int64_t) 66000, (std::int64_t) 10000000 })
                ui::wave::moveMarker (z, mk, target, v.fileFrames());
        const auto end = ui::wave::regionEnd (z, v.fileFrames());
        const auto le = ui::wave::loopEndOf (z, v.fileFrames());
        check (z.start >= 0 && end - z.start >= ui::wave::minimumSpan && z.loop.start >= z.start && le <= end
                   && le - z.loop.start >= ui::wave::minimumSpan && z.loop.crossfade <= std::min (le - z.loop.start, z.loop.start - z.start),
               "markers driven past every bound leave the region, the loop and the crossfade inside the engine's limits");
    }

    void checkPlayheads (Rig& rig)
    {
        std::printf ("Wave: playheads (every voice on the zone, at the frame clock)\n");
        auto& m = rig.model();
        m.selectZones ({ trumpetSoft });
        m.setView (engine::UiView::wave);
        rig.frames (2);
        auto& v = waveOf (rig.editor());
        v.waitForDataForTest (20000);

        auto seen = 0, inside = 0;
        const auto renders = v.waveformRendersForTest();
        const auto repaints = v.getPlot().playheadRepaintsForTest();
        for (int i = 0; i < 90; ++i)
        {
            rig.play (1.0 / 30.0);
            for (const auto f : v.playheads())
            {
                ++seen;
                if (const auto* z = v.zone(); f >= z->start && f < ui::wave::regionEnd (*z, v.fileFrames()))
                    ++inside;
            }
        }
        check (seen > 0 && inside == seen, "the soft trumpet's voices show as playheads inside its region (" + juce::String (seen) + " seen)");
        check (v.getPlot().playheadRepaintsForTest() > repaints && v.waveformRendersForTest() == renders,
               "moving playheads repaint their strips and never render the waveform again ("
                   + juce::String (v.getPlot().playheadRepaintsForTest() - repaints) + " strip repaints)");

        rig.processor().playEditorNote (0, 0.0f, false);
        const auto idleRenders = v.waveformRendersForTest();
        rig.frames (60);
        check (v.waveformRendersForTest() == idleRenders, "frames with nothing new leave the waveform's image alone");
    }

    void checkCandidates (Rig& rig)
    {
        std::printf ("Wave: Auto-loop candidates (the M2 job's ranking; a row and the operation take them)\n");
        auto& m = rig.model();
        auto& undo = rig.processor().getUndoManager();
        m.selectZones ({ trumpetSoft });
        m.setView (engine::UiView::wave);
        rig.frames (2);
        auto& v = waveOf (rig.editor());
        v.waitForDataForTest (30000);
        rig.frames (2);

        const auto* result = v.candidates();
        check (result != nullptr && result->candidates.size() >= 3,
               "the zone's candidates land (" + juce::String (result != nullptr ? (int) result->candidates.size() : 0) + ")");
        if (result == nullptr || result->candidates.size() < 3)
            return;

        v.chooseCandidate (1);
        rig.frames (2);
        check (v.chosenCandidate() == 1 && undo.getUndoDescription() == "Choose loop candidate"
                   && v.zone()->loop.crossfadeShape == engine::LoopCrossfadeShape::correlated,
               "a row loops the zone on its candidate, correlated, as one undo step");

        v.runZoneJob ((int) build::ZoneJob::autoLoop);
        for (int i = 0; i < 600 && v.runningOperation() != nullptr && ! v.runningOperation()->finished(); ++i)
        {
            m.builder().deliverPending();
            Rig::pump (20);
            rig.frames (1);
        }
        rig.frames (2);
        check (v.chosenCandidate() == 2, "Auto-loop on a zone looping on candidate 2 takes candidate 3, the next (chosen now: "
                                             + juce::String (v.chosenCandidate() + 1) + ")");

        auto& list = v.getCandidateList();
        const auto row = list.rowArea (0).getCentre();
        list.mouseDown (myzel::testing::makeEvent (list, row, juce::ModifierKeys::leftButtonModifier));
        rig.frames (2);
        check (v.chosenCandidate() == 0, "a click on the first row loops on it");

        const auto seamDb = v.getSeam().seamErrorDb();
        rig.frames (2);
        v.waitForDataForTest (5000);
        rig.frames (2);
        const auto shownDb = v.getSeam().seamErrorDb();
        check (shownDb.has_value() && *shownDb < -10.0f, "the seam close-up measures the chosen loop's seam: "
                                                           + (shownDb.has_value() ? juce::String (*shownDb, 1) + " dB" : juce::String ("none")));
        juce::ignoreUnused (seamDb);
    }

    void checkInspector (Rig& rig)
    {
        std::printf ("Wave: the zone inspector (each field the shown zone's, one undo step)\n");
        auto& m = rig.model();
        auto& undo = rig.processor().getUndoManager();
        m.selectZones ({ trumpetSoft });
        m.setView (engine::UiView::wave);
        rig.frames (2);
        auto& v = waveOf (rig.editor());
        auto& inspector = v.getInspector();
        check (rig.editor().rightColumnContent() == &inspector && inspector.isShowing(), "the inspector fills the right column");

        auto& root = inspector.field ("waveRoot");
        root.openTextEntry();
        root.commitEntryForTest ("E3");
        rig.frames (2);
        check (v.zone()->rootKey == 64 && undo.getUndoDescription() == "Set zone root", "typing E3 into Root sets key 64, one step");
        check (root.getBinding().text() == "E3", "Root reads E3");

        inspector.getLoopMode().setIndex (2);
        rig.frames (2);
        check (v.zone()->loop.mode == engine::LoopMode::alternate && undo.getUndoDescription() == "Set loop mode", "Loop Alternate sets the mode");

        inspector.getFlex().triggerClick();
        Rig::pump (50);
        rig.frames (2);
        check (v.zone()->flex.has_value() && v.zone()->flex->enabled && undo.getUndoDescription() == "Set Flex", "the Flex switch turns Flex on");

        // Another zone shown: the inspector edits it, not the one before.
        m.selectZones ({ "z00000005" });
        rig.frames (2);
        auto& tune = inspector.field ("waveTune");
        tune.openTextEntry();
        tune.commitEntryForTest ("-12.5");
        rig.frames (2);
        const auto* loud = m.findZone ("z00000005").second;
        const auto* soft = m.findZone (trumpetSoft).second;
        check (loud != nullptr && soft != nullptr && juce::approximatelyEqual (loud->fineTune, -12.5f) && juce::approximatelyEqual (soft->fineTune, 0.0f),
               "the inspector follows the focus zone and edits it alone");
        check (inspector.hiddenRows() == 0, "every row fits at the default size");

        // Tab from the plot walks the view, then the inspector, each stop named.
        {
            auto& e = rig.editor();
            std::unique_ptr<juce::ComponentTraverser> traverser (e.createKeyboardFocusTraverser());
            juce::StringArray mine, unnamed;
            juce::Component* c = &v.getPlot();
            for (int i = 0; i < 120 && c != nullptr; ++i)
            {
                const auto inWave = v.isParentOf (c) || c == &v.getPlot() || inspector.isParentOf (c);
                if (inWave)
                {
                    mine.add (c->getTitle());
                    if (c->getTitle().isEmpty())
                        unnamed.add (typeid (*c).name());
                }
                c = traverser->getNextComponent (c);
                if (c == &v.getPlot())
                    break;
            }
            check (mine.size() >= 25 && unnamed.isEmpty(), juce::String (mine.size()) + " stops in the Wave view and its inspector, all named: "
                                                               + mine.joinIntoString (", ").substring (0, 260)
                                                               + (unnamed.isEmpty() ? juce::String() : " UNNAMED " + unnamed.joinIntoString (" ")));
        }

        std::printf ("Wave: both themes\n");
        for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
        {
            const auto& t = wb::theme::tokens (name);
            const auto label = juce::String (name == wb::ThemeName::dark ? "Dark" : "Light");
            const auto head = t.canvas.interpolatedWith (t.text, 0.6f);
            check (wb::theme::contrast (head, t.canvas) >= 3.0, label + ": a playhead on the canvas " + juce::String (wb::theme::contrast (head, t.canvas), 2) + ":1");
            check (wb::theme::contrast (t.signalCore, t.panel) >= 3.0, label + ": the seam's end on its card " + juce::String (wb::theme::contrast (t.signalCore, t.panel), 2) + ":1");
            check (wb::theme::contrast (t.caution, t.panel) >= 4.5, label + ": a missing sample's note on the inspector " + juce::String (wb::theme::contrast (t.caution, t.panel), 2) + ":1");
            const auto dim = t.canvas.interpolatedWith (t.background, 0.62f);
            const auto markOnDim = t.accentText;
            check (wb::theme::contrast (markOnDim, dim) >= 3.0, label + ": a marker over the region's outside " + juce::String (wb::theme::contrast (markOnDim, dim), 2) + ":1");
        }

        const auto renders = v.waveformRendersForTest();
        wb::theme::apply (wb::ThemeName::light);
        rig.editor().repaint();
        rig.frames (2);
        auto image = rig.editor().createComponentSnapshot (rig.editor().getLocalBounds(), true, 1.0f);
        wb::theme::apply (wb::ThemeName::dark);
        rig.frames (2);
        check (v.waveformRendersForTest() > renders && image.isValid(), "a theme change renders the waveform again");
    }

    void checkFlexRate (Rig& rig)
    {
        std::printf ("Wave: Flex on a file whose rate it does not work at\n");
        auto& m = rig.model();
        rig.processor().setInstrumentData (slowInstrument(), {});
        testing::waitUntilSettled (rig.processor());
        m.selectZones ({ trumpetSoft });
        m.setView (engine::UiView::wave);
        rig.frames (3);
        auto& v = waveOf (rig.editor());
        settle (rig.editor());
        check (v.flexStatus().contains ("400 Hz") && v.audioStatus().isEmpty(), "the inspector says why Flex is not playing: " + v.flexStatus());
        const auto key = v.zone()->rootKey;
        m.playKey (key, (float) (v.zone()->velLo + v.zone()->velHi) * 0.5f / 127.0f, true);
        rig.play (0.1);
        check (m.telemetry().voicesOn (v.zone()->handle) > 0, "and the zone plays without it");
        m.playKey (key, 0.0f, false);
        v.getInspector().getFlex().triggerClick();
        for (int tries = 0; tries < 40 && ! v.flexStatus().isEmpty(); ++tries)      // the click is a message; a busy machine brings it late
        {
            Rig::pump (50);
            rig.frames (2);
        }
        check (v.flexStatus().isEmpty(), "with Flex off the note goes");
    }

    void checkCost (Rig&)
    {
        std::printf ("Wave: cost (the phrase playing, 600 frames; full repaints)\n");
        Rig rig (AgateEditor::defaultWidth, AgateEditor::defaultHeight, true);
        rig.model().selectZones ({ trumpetSoft });
        rig.model().setView (engine::UiView::wave);
        rig.frames (2);
        auto& v = waveOf (rig.editor());
        v.waitForDataForTest (20000);
        rig.play (2.2);

        double frameMs = 0.0;
        for (int i = 0; i < 600; ++i)
        {
            rig.audio (1.0 / 60.0);
            const auto t0 = cpuMs();
            rig.frames (1);
            frameMs += cpuMs() - t0;
        }

        auto& e = rig.editor();
        const auto paint = [&e] (float scale)
        {
            const auto t0 = cpuMs();
            auto img = e.createComponentSnapshot (e.getLocalBounds(), true, scale);
            juce::ignoreUnused (img);
            return cpuMs() - t0;
        };
        const auto warm1 = (paint (1.0f), paint (1.0f));
        const auto warm2 = (paint (2.0f), paint (2.0f));
        const auto plotPaint = [&v] (float scale)
        {
            const auto t0 = cpuMs();
            auto img = v.getPlot().createComponentSnapshot (v.getPlot().getLocalBounds(), true, scale);
            juce::ignoreUnused (img);
            return cpuMs() - t0;
        };
        const auto plot1 = (plotPaint (1.0f), plotPaint (1.0f));
        std::printf ("  frame clock with the Wave view: %.4f ms a frame (%.2f %% of a core at 60 fps); playhead strip repaints %d;"
                     " warm full repaint %.2f ms (1x), %.2f ms (2x); the plot alone %.2f ms (1x); load average %.2f\n",
                     frameMs / 600.0, frameMs / 600.0 * 60.0 / 10.0, v.getPlot().playheadRepaintsForTest(), warm1, warm2, plot1, loadAverage());
        check (frameMs / 600.0 < 0.5, "a frame of the Wave view costs under half a millisecond");
    }

    void checkPointers (Rig& rig)
    {
        std::printf ("One pointer at a time on the wave\n");
        auto& m = rig.model();
        m.selectZones ({ trumpetSoft });
        m.setView (engine::UiView::wave);
        m.setUiValue (uistate::snap, false);
        rig.frames (2);
        auto& v = waveOf (rig.editor());
        settle (rig.editor());
        rig.frames (2);
        auto& plot = v.getPlot();
        if (const auto at = pointOf (plot, Marker::loopEnd))
            checkOnePointer (rig, { plot, *at, { -8.0f, 0.0f }, [&] { return (double) frameOf (v, Marker::loopEnd); }, nullptr }, "The wave's loop end");
        else
            check (false, "the loop end is under the pointer somewhere");

        // Shift pressed with the start dragged past the file's: it moves as the pointer turns back.
        if (const auto at = pointOf (plot, Marker::start))
        {
            const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
            const auto to = [&] (float dx, juce::ModifierKeys mods)
            {
                plot.mouseDrag (myzel::testing::makeEvent (plot, at->translated (dx, 0.0f), mods, 1, true));
                return frameOf (v, Marker::start);
            };
            plot.mouseDown (myzel::testing::makeEvent (plot, *at, {}));
            const auto moved = to (40.0f, {}), pressed = to (40.0f, shift), let = to (40.0f, {});
            check (moved > 0 && pressed == moved && let == moved, "pressing Shift in mid-drag and letting go move nothing");
            const auto end = to (-600.0f, {}), there = to (-600.0f, shift), back = to (-560.0f, shift);
            check (end == 0 && there == 0 && back > 0, "Shift pressed past the file's start, the marker moves as the pointer turns back ("
                                                           + juce::String (end) + " to " + juce::String (back) + ")");
            plot.mouseUp (myzel::testing::makeEvent (plot, *at, {}, 1, true));
            Rig::pump (10);
            rig.editor().getController().undo();
            rig.frames (2);
        }

        // Panning, and a second finger's double tap (which fits the region).
        using myzel::testing::pointerAt;
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource(), finger = myzel::testing::secondPointer();
        const auto frames = v.fileFrames();
        v.setVisibleRange ({ frames / 4, frames / 2 });
        rig.frames (1);
        const auto wa = plot.waveArea().toFloat();
        auto from = wa.getCentre();
        while (from.x < wa.getRight() && plot.markerAt (from) != Marker::none)
            from.x += 1.0f;
        plot.mouseDown (pointerAt (mouse, plot, from, from, false));
        plot.mouseDrag (pointerAt (mouse, plot, from, from.translated (-20.0f, 0.0f), true));
        const auto held = v.visibleRange();
        myzel::testing::pointerDrag (finger, plot, from, from.translated (60.0f, 0.0f));
        plot.mouseDoubleClick (pointerAt (finger, plot, from, from, false, 2));
        check (held.getStart() > frames / 4 && v.visibleRange() == held, "a second finger neither pans nor fits a held view");
        plot.mouseDrag (pointerAt (mouse, plot, from, from.translated (-40.0f, 0.0f), true));
        check (v.visibleRange().getStart() > held.getStart(), "and the first pans on");
        plot.mouseUp (pointerAt (mouse, plot, from, from.translated (-40.0f, 0.0f), true));
        rig.processor().getUndoManager().clearUndoHistory();
        m.setUiValue (uistate::snap, true);
    }

    const SceneRegistration scenes { "wave", [] { return waveScenes(); } };

    const CheckRegistration checks { "wave", [] (Rig&)
    {
        {
            Rig rig;
            checkPeaks (rig);
        }
        {
            Rig rig;
            checkDrags (rig);
        }
        {
            Rig rig (AgateEditor::defaultWidth, AgateEditor::defaultHeight, true);
            checkPlayheads (rig);
        }
        {
            Rig rig;
            checkCandidates (rig);
        }
        {
            Rig rig;
            checkInspector (rig);
        }
        {
            Rig rig;
            checkFlexRate (rig);
        }
        {
            Rig rig;
            checkCost (rig);
        }
        juce::SharedResourcePointer<ui::WavePeaks> peaks;
        check (peaks->counters().onMessageThread == 0, "Wave: after every check, no disk work of the peaks ran on the message thread");
        {
            Rig rig;
            checkPointers (rig);
        }
    } };
}

} // namespace agate::snapshot
